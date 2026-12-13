--[[
* ximap - Ashita's side of what the shared code asks (xm_game, xm_mem, the DLL's buffers), and the pieces only Ashita
* has: the Minimap plugin's opacities. host.start(lib) once the DLL is loaded.
--]]

local ffi = require 'ffi';
local struct = require 'struct';
local game = require 'xm_game';
local mem = require 'xm_mem';
local control = require 'xm_control';
local track = require 'xm_track';

local host = {};

local CT = { d = 'double', f = 'float', i = 'int32_t', u = 'uint32_t', c = 'char', q = 'int64_t' };
-- a buffer for the DLL: n of kind (d, f, i, u, c, q), indexed from 0
function host.buf(kind, n) return ffi.new(CT[kind] .. '[?]', n); end
-- a char buffer's text
function host.str(b) return ffi.string(b); end

local function mm() return AshitaCore:GetMemoryManager(); end
local function try(f, ...) local ok, a, b, c = pcall(f, ...); if (ok) then return a, b, c; end end

game.me = function ()
    local i = try(function () return mm():GetParty():GetMemberTargetIndex(0); end);
    return (i ~= nil and i > 0) and i or nil;
end
game.target = function ()
    local i = try(function () return mm():GetTarget():GetTargetIndex(0); end);
    return (i ~= nil and i > 0) and i or nil;
end
game.pos = function (i)
    return try(function () local e = mm():GetEntity(); return e:GetLocalPositionX(i), e:GetLocalPositionY(i), e:GetLocalPositionZ(i); end);
end
game.heading = function (i) return try(function () return mm():GetEntity():GetHeading(i); end); end
game.drawn = function (i) local r = try(function () return mm():GetEntity():GetRenderFlags0(i); end); return r ~= nil and bit.band(r, 0x200) ~= 0; end
game.kind = function (i)
    local f = try(function () return mm():GetEntity():GetSpawnFlags(i); end);
    if (f == nil) then return nil; end
    return bit.band(f, 0x10) ~= 0 and 'monster' or bit.band(f, 0x01) ~= 0 and 'player' or 'npc';
end
game.name = function (i) return try(function () return mm():GetEntity():GetName(i); end) or ''; end
game.status = function (i) return try(function () return mm():GetEntity():GetStatus(i); end) or 0; end
game.hpp = function (i) return try(function () return mm():GetEntity():GetHPPercent(i); end) or 0; end
game.claim = function (i)
    local c = try(function () return mm():GetEntity():GetClaimStatus(i); end) or 0;
    return c < 0 and c + 4294967296 or c;        -- (unsigned, as a server id)
end
game.party = function (k)
    return try(function ()
        local p = mm():GetParty();
        return { active = p:GetMemberIsActive(k) == 1, zone = p:GetMemberZone(k), index = p:GetMemberTargetIndex(k),
                 id = p:GetMemberServerId(k), name = p:GetMemberName(k) };
    end);
end
game.zone = function () return try(function () return mm():GetParty():GetMemberZone(0); end) or 0; end
game.buffs = function () return try(function () return mm():GetPlayer():GetBuffs(); end) or {}; end
game.key_item = function (id) return try(function () return mm():GetPlayer():HasKeyItem(id); end) == true; end
game.login = function () return try(function () return mm():GetPlayer():GetLoginStatus(); end) or 0; end
game.typing = function ()
    local v = try(function () return AshitaCore:GetChatManager():IsInputOpen(); end);
    return v ~= nil and v ~= 0 and v ~= false;
end
game.zone_name = function (id) return try(function () return AshitaCore:GetResourceManager():GetString('zones.names', id); end) or ''; end
-- (the zone's npc list, as Ashita's ffxi.dats finds it: 32-byte entries, a 28-byte name then the id, its index the id's
-- low 12 bits)
game.npc_names = function (zone)
    return try(function ()
        local file = require('ffxi.dats').get_zone_npclist(zone, 0);
        local f = file and file ~= '' and io.open(file, 'rb') or nil;
        if (f == nil) then return nil; end
        local data = f:read('*a'); f:close();
        local out = {};
        for o = 1, #data - 0x1F, 0x20 do
            local nm = data:sub(o, o + 27):gsub('%z.*', '');
            local id = struct.unpack('L', data, o + 28);
            if (nm ~= '') then out[bit.band(id, 0x0FFF)] = nm; end
        end
        return out;
    end);
end

-- the Minimap plugin's opacities, through its event (0x01: map, frame, arrow, monsters, npcs, players)
control.plugin_opacities = function (...)
    AshitaCore:GetPluginManager():RaiseEvent('minimap', struct.pack('Lffffff', 0x01, ...):totable());
end

function host.start(lib) mem.init(lib, host.buf); end

-- --- what the shared core (xm_app.lua) asks of Ashita: host.make(addon) gives it all, as app.init takes it
local chat = require 'chat';
local settings = require 'settings';
local function install() return AshitaCore:GetInstallPath():gsub('[\\/]$', ''); end
-- (Ashita's settings want its own tables, all the way down)
local function deep_T(t)
    if (type(t) ~= 'table') then return t; end
    local o = T{};
    for k, v in pairs(t) do o[k] = deep_T(v); end
    return o;
end
local qpc_t, qpf = nil, nil;
pcall(ffi.cdef, [[
    int QueryPerformanceCounter(int64_t* c);
    int QueryPerformanceFrequency(int64_t* f);
    short GetKeyState(int vk);
]]);
local has_qpc = pcall(function () return ffi.C.QueryPerformanceCounter; end);   -- (Windows; the tests: os.clock)
local has_keys = pcall(function () return ffi.C.GetKeyState; end);
function host.make(addon, cdef_text)
    local H = { version = addon.version, cmd = '/xm', reload = '/addon reload ximap', dir = addon.path:gsub('[\\/]$', ''),
                config_dir = install() .. '\\config\\addons\\ximap', buf = host.buf, str = host.str, start = host.start };
    H.plugin = require 'xm_plugin';
    H.ui = require 'xm_ui';
    H.update = require 'xiupdate';               -- (the suite's: a newer release on GitHub told in the chat, once)
    H.report = require 'xireport';               -- (the suite's /xm report: what an issue needs, on the clipboard)
    function H.say(m) print(chat.header(addon.name):append(chat.message(m))); end
    function H.warn(m) print(chat.header(addon.name):append(chat.error(m))); H.report.note(m); end
    function H.save() settings.save(); end
    function H.settings_load(defaults)
        local s = settings.load(deep_T(defaults));
        settings.register('settings', 'xm_settings_update', function (n) if (H.on_settings) then H.on_settings(n); end end);
        return s;
    end
    function H.command(c) AshitaCore:GetChatManager():QueueCommand(1, c); end
    -- the addon's DLLs (by name; get_dir lists files)
    function H.dlls()
        local ok, files = pcall(function () return ashita.fs.get_dir(H.dir .. '\\', '.*\\.dll$', true); end);
        local out = {};
        if (ok and type(files) == 'table') then for _, f in ipairs(files) do out[#out + 1] = (tostring(f):gsub('^.*[\\/]', '')); end end
        return out;
    end
    -- the DLL (ffi), or nil, what to do about it (the file missing, or there and refused) and Windows' own words
    function H.load_dll()
        local name = ('ximap-%s.dll'):fmt(addon.version);
        local ok, l = pcall(ffi.load, H.dir .. '\\' .. name);
        if (ok) then return l; end
        local f = io.open(H.dir .. '\\' .. name, 'rb');
        if (f ~= nil) then f:close(); end
        return nil, f == nil
            and ("Couldn't start: %s is missing. Extract the whole release zip into the Ashita folder, then type /addon reload ximap."):fmt(name)
            or ("Couldn't start: Windows won't load %s. If your antivirus blocked it, allow it, then type /addon reload ximap."):fmt(name),
            ('%s: %s'):fmt(name, tostring(l));
    end
    function H.device() return ffi.cast('void*', AshitaCore:GetDirect3DDevice()); end
    -- the DLL's hooks out, at the next frame (Ashita runs the unload on another thread than the one drawing, and waiting
    -- for the frame there would never end: the frame runs this addon's d3d_present first). Nothing said back: nil
    function H.uninstall(l) return l.xm_uninstall_later(); end   -- (1 asked; 2 could not be: ximap stays hooked)

    -- the game's folder: from Ashita, else the folder of the game's FFXiMain.dll (VanaCore's Ashita layer has no install
    -- folders: ximap looked beside VanaCore's folder, where there is no game), else beside Ashita's own folder
    function H.game_dir()
        for lang = 0, 4 do
            local ok, d = pcall(ashita.fs.get_install_directory, lang, 1);
            if (ok and d ~= nil and ashita.fs.exists(d .. 'sound')) then return (d:gsub('[\\/]$', '')); end
        end
        local ok, d = pcall(function ()
            pcall(ffi.cdef, 'void* GetModuleHandleA(const char* name); uint32_t GetModuleFileNameA(void* mod, char* out, uint32_t n);');
            local h = ffi.C.GetModuleHandleA('FFXiMain.dll');
            if (h == nil) then return nil; end
            local buf = ffi.new('char[520]');
            local n = ffi.C.GetModuleFileNameA(h, buf, 520);
            return n > 0 and (ffi.string(buf, n):gsub('[\\/][^\\/]+$', '')) or nil;
        end);
        if (ok and d ~= nil and d ~= '') then return d; end
        return install():gsub('[\\/][^\\/]+$', '') .. '\\SquareEnix\\FINAL FANTASY XI';
    end
    -- xihdui's pack: beside this addon's own folder (VanaCore keeps Ashita's addons in addons\ashita), else Ashita's addons
    function H.hd_packs()
        local list = { install() .. '\\addons\\xihdui\\xh_textures.bin' };
        local beside = H.dir:gsub('[\\/][^\\/]+$', '') .. '\\xihdui\\xh_textures.bin';
        if (beside:lower() ~= list[1]:lower()) then table.insert(list, 1, beside); end
        return list;
    end
    -- the folders laid over the game's files (Pivot's overlays: Remapster's maps), for the DLL ('|' between); under
    -- VanaCore its own [pivot] (Ashita's Pivot plugin doesn't load there)
    function H.overlays()
        local V = rawget(_G, 'vana');
        if (V ~= nil and type(V.config) == 'table' and V.config.get ~= nil) then
            return require('xm_gamemap').vana_overlays(V.config.get, install());
        end
        local f = io.open(install() .. '\\config\\pivot\\pivot.ini', 'r');
        local text = f and f:read('*a'); if (f) then f:close(); end
        return require('xm_gamemap').pivot_overlays(text, install() .. '\\polplugins\\DATs');
    end
    function H.minimapcontrol(name, id) return ('%s\\config\\addons\\minimapcontrol\\%s_%d\\settings.lua'):fmt(install(), tostring(name), id); end
    function H.minimapcontrol_loaded()
        local mc = false;
        pcall(function () mc = AddonManager ~= nil and AddonManager:IsLoaded('minimapcontrol'); end);
        return mc == true;
    end
    -- the game's sound on (its configuration's 0007, as the game started)
    function H.game_sound()
        local ok, v = pcall(function () return AshitaCore:GetConfigurationManager():GetInt32('boot', 'ffxi.registry', '0007', 1); end);
        return not ok or v ~= 0;
    end
    -- seconds, high-resolution (the tests: os.clock)
    function H.clock()
        if (not has_qpc) then return os.clock(); end
        qpc_t = qpc_t or ffi.new('int64_t[1]');
        if (qpf == nil) then local f = ffi.new('int64_t[1]'); ffi.C.QueryPerformanceFrequency(f); qpf = tonumber(f[0]); end
        ffi.C.QueryPerformanceCounter(qpc_t);
        return tonumber(qpc_t[0]) / qpf;
    end
    function H.shift_down() return has_keys and ffi.C.GetKeyState(0x10) < 0; end
    return H;
end

return host;
