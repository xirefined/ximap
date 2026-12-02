--[[
* ximap - Windower 4's side of what the shared code asks (xm_game, xm_mem, the DLL), and the loader's pieces for
* xm_app.lua (host.make). Windower's Lua is plain Lua 5.1 with no ffi: the DLL is its Lua module (ximap-<version>-
* windower.dll, dll/windower/lua_module.c), every export bound from its declaration (xm_cdef.lua). Windower has no
* Minimap plugin, no settings window (imgui) and no update check here: the stand-ins below say so; every setting is a
* command (//xm), kept in data\<character>.lua.
--]]

local bit = require 'bit';
local game = require 'xm_game';
local mem = require 'xm_mem';
local cdef = require 'xm_cdef';

local host = {};
local N = nil;                                   -- (the DLL's module: bind, buf, str, device)

-- A line with every path in it cut to its last part, a file's name ('xm_app.lua:51: ...'): a caught Lua error starts
-- with its file's path, and a status line can name the game's folder, either of which can hold the Windows user's name.
-- Lua 5.1 cuts a long one from the front ('...me\addons\ximap\xm_app.lua'). Windower's report goes through this
-- (plain Lua 5.1: xireport.lua, Ashita's, needs ffi); as xikeys' xk_app.scrub.
local HEADS = { '%a:[\\/]', '\\\\', '%.%.%.' };   -- (a drive, a share, Lua's cut-down path)
function host.scrub(s)
    s = tostring(s);
    local out, at = {}, 1;
    while true do
        local i, j;
        for _, h in ipairs(HEADS) do
            local a, b = s:find(h, at);
            if (a ~= nil and (i == nil or a < i)) then i, j = a, b; end
        end
        if (i == nil) then break; end
        -- (its folders, spaces allowed, up to what a path cannot hold; then its last part)
        local e, dirs = j, 0;
        while true do
            local _, n = s:find('^[^\\/:*?"<>|\'\n;,]*[\\/]', e + 1);
            if (n == nil) then break; end
            e, dirs = n, dirs + 1;
        end
        local _, n = s:find('^[^\\/:*?"<>|\'\n;,%s]*', e + 1);
        if (dirs == 0 and s:sub(i, j) == '...') then      -- (three dots, not a path)
            out[#out + 1] = s:sub(at, j); at = j + 1;
        else
            local last = s:sub(e + 1, n);
            out[#out + 1] = s:sub(at, i - 1) .. (last ~= '' and last or '<path>'); at = n + 1;
        end
    end
    out[#out + 1] = s:sub(at);
    return table.concat(out);
end


-- --- the game, from Windower's API. Each call builds a table of Lua (get_party: 18 slots and their mobs), and the shared
-- logic asks the same things many times a frame (the party 35 times, the player 5, the monsters' list 4 times a second):
-- each answer kept for the frame (host.frame(), at each prerender), so the API is asked once a frame
local frame = 0;
local kept_v, kept_f = {}, {};                   -- (by name: the answer, the frame it is of)
local function kept(name, get)
    if (kept_f[name] ~= frame) then kept_v[name] = get(); kept_f[name] = frame; end
    return kept_v[name];
end
local function player() return kept('player', windower.ffxi.get_player); end
local function party() return kept('party', windower.ffxi.get_party); end
local function info() return kept('info', windower.ffxi.get_info); end
local mob_v, mob_f = {}, {};                     -- (the mobs by index: the same, false for none)
local function mob(i)
    if (i == nil) then return nil; end
    if (mob_f[i] ~= frame) then mob_v[i] = windower.ffxi.get_mob_by_index(i) or false; mob_f[i] = frame; end
    return mob_v[i] or nil;
end
function host.frame() frame = frame + 1; end
game.me = function () local p = player(); return p and p.index or nil; end
game.target = function () local t = windower.ffxi.get_mob_by_target('t'); return t and t.index or nil; end
game.pos = function (i) local m = mob(i); if (m == nil) then return nil; end return m.x, m.y, m.z; end
game.heading = function (i) local m = mob(i); return m and m.heading or nil; end
game.drawn = function (i) local m = mob(i); return m ~= nil and m.valid_target == true; end
game.kind = function (i)
    local m = mob(i);
    if (m == nil or m.spawn_type == nil) then return nil; end
    return bit.band(m.spawn_type, 0x10) ~= 0 and 'monster' or bit.band(m.spawn_type, 0x01) ~= 0 and 'player' or 'npc';
end
game.name = function (i) local m = mob(i); return m and m.name or ''; end
game.status = function (i) local m = mob(i); return m and m.status or 0; end
game.hpp = function (i) local m = mob(i); return m and m.hpp or 0; end
game.claim = function (i) local m = mob(i); return m and m.claim_id or 0; end
game.mob = function (i)
    local m = mob(i);
    if (m == nil) then return nil, 0, 0; end
    local t = m.spawn_type;
    return t ~= nil and (bit.band(t, 0x10) ~= 0 and 'monster' or bit.band(t, 0x01) ~= 0 and 'player' or 'npc') or nil, m.hpp or 0, m.claim_id or 0;
end
-- (the party: p0..p5, the alliance a10..a15, a20..a25, as slots 0..17)
local SLOTS = { 'p0', 'p1', 'p2', 'p3', 'p4', 'p5', 'a10', 'a11', 'a12', 'a13', 'a14', 'a15', 'a20', 'a21', 'a22', 'a23', 'a24', 'a25' };
game.party = function (k)
    local p = party();
    local m = p and p[SLOTS[k + 1]];
    if (m == nil) then return nil; end
    return { active = true, zone = m.zone, index = m.mob and m.mob.index or 0, id = m.mob and m.mob.id or 0, name = m.name };
end
game.zone = function () local i = info(); return i and i.zone or 0; end
game.buffs = function () local p = player(); return p and p.buffs or {}; end
local keys, keys_at = {}, -10;                   -- (the key items held, looked at every two seconds)
game.key_item = function (id)
    if (os.clock() - keys_at > 2) then
        keys_at = os.clock(); keys = {};
        for _, k in ipairs(windower.ffxi.get_key_items() or {}) do keys[k] = true; end
    end
    return keys[id] == true;
end
game.login = function ()
    local i = info();
    if (i == nil or not i.logged_in) then return 0; end
    return (i.zone or 0) == 0 and 1 or 2;
end
game.typing = function () local i = info(); return i ~= nil and i.chat_open == true; end
local res = nil;
game.zone_name = function (id)
    if (res == nil) then local ok, r = pcall(require, 'resources'); res = ok and r or false; end
    local z = res and res.zones and res.zones[id];
    return z and (z.en or z.name) or '';
end

-- --- the DLL: its module, every declared export bound (nil where this build has none)
local function load_module(dir, version)
    local path = ('%s\\ximap-%s-windower.dll'):format(dir, version);
    local open, why = package.loadlib(path, 'luaopen_ximap');
    if (open == nil) then return nil, path, why; end
    N = open();
    local sigs = cdef.signatures();
    local lib = setmetatable({}, { __index = function (t, name)
        local sig = sigs[name];
        local f = sig and N.bind(name, sig) or nil;
        if (f ~= nil) then rawset(t, name, f); end
        return f;
    end });
    return lib;
end
function host.buf(kind, n) return N.buf(kind, n); end
function host.str(b) return N.str(b); end

-- --- settings: a Lua table per character, data\<name>.lua, the defaults filled in where it has none
local function serialize(v, ind)
    if (type(v) == 'string') then return ('%q'):format(v); end
    if (type(v) ~= 'table') then return tostring(v); end
    local keys = {};
    for k in pairs(v) do keys[#keys + 1] = k; end
    table.sort(keys, function (a, b) return tostring(a) < tostring(b); end);
    local out, pad = {}, ind .. '    ';
    for _, k in ipairs(keys) do
        local kk = type(k) == 'string' and k:match('^[%a_][%w_]*$') and k or ('[%s]'):format(serialize(k, ''));
        out[#out + 1] = ('%s%s = %s,'):format(pad, kk, serialize(v[k], pad));
    end
    return '{\n' .. table.concat(out, '\n') .. '\n' .. ind .. '}';
end
local function merge(into, defaults)              -- (what the file has kept; the defaults where it has nothing)
    for k, d in pairs(defaults) do
        if (into[k] == nil) then into[k] = type(d) == 'table' and merge({}, d) or d;
        elseif (type(d) == 'table' and type(into[k]) == 'table') then merge(into[k], d); end
    end
    return into;
end

-- what xm_app.lua asks of the loader (see xm_host_ashita.lua's host.make for Ashita's)
function host.make(addon)
    local dir = windower.addon_path:gsub('[\\/]$', '');
    local H = { version = addon.version, cmd = '//xm', reload = '//lua reload ximap', dir = dir, config_dir = dir .. '\\data', buf = host.buf, str = host.str };
    windower.create_dir(H.config_dir);
    -- (Windower has no Minimap plugin: ximap draws the game's own maps, those you hold)
    H.plugin = { MASK = 200, loaded = function () return false; end, read_ini = function () return nil; end, command = function () end };
    -- (no settings window: every setting is a command; no update check)
    H.no_window, H.no_update = true, true;
    H.ui = { open = { false }, capture = false, draw = function () end, flush = function () end };
    H.update = { start = function () end, step = function () end, command = function () return false; end };
    -- (the report: what an issue needs, in report.txt beside the addon; no names in it, and every path cut to its last
    -- part (host.scrub): a line can hold the game's folder, or a caught error's file, and with it the Windows user's name)
    H.report = {
        settings = function (s)
            local out = {};
            for k, v in pairs(s) do if (type(v) ~= 'table') then out[#out + 1] = ('%s = %s'):format(k, tostring(v)); end end
            table.sort(out);
            return out;
        end,
        run = function (t)
            local f = io.open(dir .. '\\report.txt', 'w');
            if (f == nil) then return "Couldn't write report.txt in the ximap folder."; end
            f:write(('%s %s (Windower)\n'):format(t.name, t.version));
            for _, l in ipairs(t.lines or {}) do f:write(host.scrub(l), '\n'); end
            f:close();
            return 'Report written to report.txt in the ximap folder. Attach it to your issue.';
        end,
    };
    -- (the suite's prefix: [name] and a space, in the suite's colour; a problem in Windower's error colour)
    function H.say(m) windower.add_to_chat(207, '[ximap] ' .. m); end
    function H.warn(m) windower.add_to_chat(167, '[ximap] ' .. m); end
    local defaults, s, file = nil, nil, nil;
    local function character() local p = windower.ffxi.get_player(); return p and p.name or 'default'; end
    function H.settings_load(d)
        defaults = d;
        file = ('%s\\%s.lua'):format(H.config_dir, character());
        local kept = {};
        local f = loadfile(file);
        if (f ~= nil) then
            setfenv(f, {});                      -- (only a table: nothing in it can call anything)
            local ok, t = pcall(f);
            if (ok and type(t) == 'table') then kept = t; end
        end
        s = merge(kept, defaults);
        return s;
    end
    function H.save()
        if (s == nil or file == nil) then return; end
        local f = io.open(file, 'w');
        if (f ~= nil) then f:write('-- ximap\'s settings for this character (//xm changes them)\nreturn ', serialize(s, ''), '\n'); f:close(); end
    end
    -- (logged in as another character: its settings)
    function H.character_changed() if (defaults ~= nil and H.on_settings) then H.on_settings(H.settings_load(defaults)); end end
    function H.command(c) windower.send_command('input ' .. c); end
    function H.dlls()
        local out = {};
        for _, f in ipairs(windower.get_dir(dir) or {}) do if (f:lower():match('%.dll$')) then out[#out + 1] = f; end end
        return out;
    end
    function H.load_dll()
        local lib, path, why = load_module(dir, addon.version);
        if (lib ~= nil) then return lib; end
        local f = io.open(path, 'rb');
        if (f ~= nil) then f:close(); end
        local name = path:match('[^\\]+$');
        return nil, f == nil
            and ("Couldn't start: %s is missing. Extract the whole Windower release zip into the Windower folder, then type //lua reload ximap."):format(name)
            or ("Couldn't start: Windows won't load %s. If your antivirus blocked it, allow it, then type //lua reload ximap."):format(name),
            ('%s: %s'):format(name, tostring(why));
    end
    function H.device() return N.device(); end
    -- (the call the start waits on: false while it is not made; then true and its result)
    function H.collect() return N.collect(); end
    -- the DLL's hooks out at the game's next frame, on the thread that draws, no one waiting (Windower may hold the game
    -- while it unloads an addon): 1 asked, 2 could not be (ximap then stays hooked)
    function H.uninstall(l) return l.xm_uninstall_later(); end

    local L = nil;                               -- (the DLL, once started)
    function H.start(lib) L = lib; mem.init(lib, host.buf); end
    function H.game_dir() return (windower.ffxi_path:gsub('[\\/]$', '')); end
    -- xihdui's pack, in its folder beside ours under Windower's addons
    function H.hd_packs() return { (dir:gsub('[\\/]addons[\\/][^\\/]+$', '')) .. '\\addons\\xihdui\\xh_textures.bin' }; end
    -- the folders laid over the game's files: XIPivot's overlays (Windower's Pivot: Remapster's maps, say), as its
    -- settings have them, the character's own list over the global one, under its data\DATs; '|' between, for the DLL
    function H.overlays()
        local root = dir:gsub('[\\/]addons[\\/][^\\/]+$', '') .. '\\addons\\XIPivot\\data';
        local f = io.open(root .. '\\settings.xml', 'r');
        if (f == nil) then return ''; end
        local x = f:read('*a'); f:close();
        local function list_of(sec)
            local body = x:match('<' .. sec .. '>(.-)</' .. sec .. '>');
            return body and body:match('<overlays>(.-)</overlays>') or nil;
        end
        local p = windower.ffxi.get_player();
        local list = (p and p.name and (list_of(p.name) or list_of(p.name:lower()))) or list_of('global') or '';
        local out = {};
        for name in list:gmatch('[^,]+') do
            name = name:gsub('^%s+', ''):gsub('%s+$', '');
            if (name ~= '') then out[#out + 1] = root .. '\\DATs\\' .. name; end
        end
        return table.concat(out, '|');
    end
    function H.minimapcontrol() return nil; end
    function H.minimapcontrol_loaded() return false; end
    -- the game's sound on: its config's 0007 in the registry, as the game read it starting (Windower gives its addons no
    -- config; Ashita's is its boot config's copy of the same): on unless it says 0
    local sound_on = nil;
    function H.game_sound()
        if (sound_on == nil and L ~= nil and L.xm_game_registry ~= nil) then sound_on = L.xm_game_registry('0007') ~= 0; end
        return sound_on ~= false;
    end
    -- (the module's clock: QueryPerformanceCounter's, in seconds; os.clock is a millisecond's grain, too coarse for /xm perf)
    function H.clock() return (N and N.clock) and N.clock() or os.clock(); end
    local shift = false;                          -- (kept from the keyboard event: DirectInput's left and right Shift)
    function H.key_seen(dik, down) if (dik == 0x2A or dik == 0x36) then shift = down; end end
    function H.shift_down() return shift; end
    return H;
end

return host;
