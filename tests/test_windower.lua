-- ximap's Windower entry (windower/ximap/ximap.lua) on stand-ins for Windower's API and for the DLL's Lua module: it
-- loads, runs its frames, takes its commands, keeps its settings in data\<character>.lua, and maps the mouse. The game
-- itself is not here (tests/test_wmodule.c runs the real module in Windower's Lua; the game: by hand).
--   luajit test_windower.lua   (from tests\)
package.path = '../windower/ximap/?.lua;../addon/ximap/?.lua;' .. package.path
local fails = 0
local function check(what, ok, extra)
    if ok then print('ok   ' .. what) else fails = fails + 1; print('FAIL ' .. what .. (extra and ('  (' .. tostring(extra) .. ')') or '')) end
end
package.loaded.ffi = nil   -- (as in Windower: none; the shared files must not need it)
local real_require = require
require = function (n) if n == 'ffi' then error('no ffi on Windower') end return real_require(n) end

local dir = os.getenv('TEMP') and (os.getenv('TEMP') .. '\\ximap_wtest') or '/tmp/ximap_wtest'
os.execute((package.config:sub(1, 1) == '\\' and 'mkdir "%s" 2>nul' or 'mkdir -p "%s"'):format(dir))
local sep = package.config:sub(1, 1)
local function path(p) return (p:gsub('\\', sep)) end

-- --- Windower's API, stood in
local events, chat, sent = {}, {}, {}
local me = { index = 1, name = 'Tester', buffs = {} }
local mobs = { [1] = { index = 1, x = 10, y = 20, z = 0, heading = 0, name = 'Tester', spawn_type = 13, valid_target = true, status = 0, hpp = 100, claim_id = 0 },
               [777] = { index = 777, x = 40, y = 0, z = 0, name = 'Leech', spawn_type = 16, valid_target = true, status = 0, hpp = 100, claim_id = 0 } }
windower = {
    addon_path = dir .. '\\',
    ffxi_path = [[C:\Users\John Smith\PlayOnline\SquareEnix\FINAL FANTASY XI\]],   -- (a name in it: the report cuts it out)
    register_event = function (name, f) events[name] = f end,
    add_to_chat = function (_, m) chat[#chat + 1] = m end,
    send_command = function (c) sent[#sent + 1] = c end,
    get_windower_settings = function () return { x_res = 2560, y_res = 1440, ui_x_res = 1280, ui_y_res = 720 } end,   -- (UI scale 2)
    create_dir = function (p) os.execute((sep == '\\' and 'mkdir "%s" 2>nul' or 'mkdir -p "%s"'):format(path(p))) end,
    get_dir = function () return { 'ximap-0.0.1-windower.dll', 'ximap-0.30.14-windower.dll', 'ximap-0.0.1.5-windower.dll', 'ximap-' .. _addon.version .. '-windower.dll', 'other.dll' } end,
    ffxi = {
        get_player = function () return me end,
        get_mob_by_index = function (i) return mobs[i] end,
        get_mob_by_target = function () return nil end,
        get_party = function () return { p0 = { name = 'Tester', zone = 231, mob = mobs[1] } } end,
        get_info = function () return { zone = 231, logged_in = true, chat_open = false } end,
        get_key_items = function () return { 0x181 } end,
    },
}
-- (Windower's files are kept with backslashes: the stand-in's io takes them where it runs)
local real_open = io.open
io.open = function (p, m) return real_open(path(p), m) end
local real_loadfile = loadfile
loadfile = function (p) return real_loadfile(path(p)) end
local removed = {}   -- (the DLLs' names removed: the old ones and other builds, never the one loaded)
os.remove = (function (r) return function (p) local n = p:match('(ximap%-[^\\/]+%.dll)$'); if n then removed[n] = true; return true end return r(path(p)) end end)(os.remove)

-- --- the DLL's module, stood in: bind gives a function for any export (0 unless set below), buffers as tables from 0
local calls, installed = {}, nil
local answers = {
    xm_install = function (dev) installed = dev; return 0 end,
    xm_status = function (o) o[1], o[3], o[5], o[6], o[11], o[12] = 0, 0, 1010, 568, 2560, 1440; return 16 end,   -- (no plugin's map: 0)
    xm_gm_player = function (o) local v = { [0] = 1, 5, 0, 231, 4, -304, -304, 5477, 0x181, 408, 305, 10, 20 }; for i = 0, 12 do o[i] = v[i] end return 1 end,
    xm_gm_load = function () return 1 end,
    xm_compass_seen = function () return 1 end,
    xm_game_config = function () return 0 end,
    xm_effect_step = function () return 0 end,
    xm_sound_volume = function () return 1 end,
    xm_game_registry = function (name) return name == '0007' and 0 or -1 end,   -- (the game's sound off in its config)
    xm_mem_find = function () return 0 end,
    xm_mem_read = function () return 0 end,
    xm_placed = function (o) o[0], o[1], o[2], o[3] = 10, 10, 95, 95; return 4 end,   -- (the map's place: canvas units)
    xm_map_point = function (o) o[0], o[1], o[2], o[3] = 1, 0.5, 0.5, 0; return 4 end,   -- (a map drawn: the tracking runs)
}
local waiting, frames_held = false, 2           -- (the install's frame: two frames from now)
local module = {
    bind = function (name, sig)
        assert(type(sig) == 'string' and sig:match('^[vifu][ifsbp]*$'), name .. ': ' .. tostring(sig))
        return function (...)
            -- (the install waits for its frame, as the module's does: the start suspended until collect answers)
            if name == 'xm_install' then waiting = true; coroutine.yield() end
            calls[name] = { ... }; local f = answers[name]; if f then return f(...) end if sig:sub(1, 1) ~= 'v' then return 0 end end
    end,
    collect = function () if not waiting or frames_held > 0 then frames_held = frames_held - 1; return false end waiting = false; return true end,
    buf = function (kind, n) local t = { kind = kind }; for i = 0, n - 1 do t[i] = 0 end return t end,
    str = function (b) local t = {} for i = 0, 255 do if b[i] == nil or b[i] == 0 then break end t[#t + 1] = string.char(b[i] % 256) end return table.concat(t) end,
    device = function () return 'device' end,
}
package.loadlib = function (p, f)
    if p:match('ximap%-' .. _addon.version:gsub('%.', '%%.') .. '%-windower%.dll$') and f == 'luaopen_ximap' then return function () return module end end
    return nil, 'not found'
end

-- (XIPivot's settings, stood in: XI-View for everyone, Remapster first for this character)
os.execute((sep == '\\' and 'mkdir "%s" 2>nul' or 'mkdir -p "%s"'):format(path(dir .. '\\addons\\XIPivot\\data')))
local px = io.open(dir .. '\\addons\\XIPivot\\data\\settings.xml', 'w')
px:write('<?xml version="1.1" ?>\n<settings>\n    <global>\n        <overlays>XI-View</overlays>\n    </global>\n    <Tester>\n        <overlays>remapster,XI-View</overlays>\n    </Tester>\n</settings>\n')
px:close()
_addon = {}
dofile("../windower/ximap/ximap.lua")
for _, e in ipairs({ 'load', 'unload', 'login', 'incoming chunk', 'outgoing chunk', 'prerender', 'mouse', 'keyboard', 'addon command' }) do
    check('Windower event registered: ' .. e, events[e] ~= nil)
end
events.load()
check('nothing made in the load event (Windower may hold the game then)', installed == nil)
events.prerender()
events['addon command']('zoom', '2')            -- (a command while the start waits on its call)
events.prerender()
check('the start waits on its call: nothing waits here, the command kept', installed == nil and waiting)
events.prerender(); events.prerender()
check('loaded: the DLL installed on the game\'s device (from the module) once its frame came', installed == 'device')
check('... and said so with Windower\'s command, then the command kept made', (chat[#chat - 1] or ''):find('//xm', 1, true) ~= nil and (chat[#chat] or ''):find('zoom', 1, true) ~= nil, chat[#chat - 1])
-- (the suite's messages: "[ximap] " first; one line at load: the build and where the commands are)
check('... in one line: "[ximap] <build> on. //xm help for commands."', #chat == 2 and chat[1] == '[ximap] ' .. _addon.version .. ' on. //xm help for commands.', table.concat(chat, ' | '))
check('the author: xirefined', _addon.author == 'xirefined')
local ov = calls.xm_gm_overlays and calls.xm_gm_overlays[1] or ''
check("XIPivot's overlays for the DLL: the character's own list (Remapster first, then XI-View), under its data\\DATs",
      ov:find('XIPivot\\data\\DATs\\remapster|', 1, true) ~= nil and ov:find('DATs\\XI-View', 1, true) ~= nil, ov)
local t0 = os.clock(); while os.clock() - t0 < 0.8 do events.prerender() end   -- (the empty map: after half a second of no plugin's map)
check('frames run: the game\'s own map drawn (no plugin), its picture asked for', calls.xm_gm ~= nil and calls.xm_gm[1] == 1 and calls.xm_gm_load ~= nil)
check("... the game's map's fit the empty map's (u = k x + b)", calls.xm_gm and math.abs(calls.xm_gm[4] - 0.2 * 4 / 512) < 1e-9)
check('... the dots: the monster nearby, as a monster (kind 0)', calls.xm_empty_dots ~= nil and calls.xm_empty_dots[1] >= 0)
-- (Windower's API asked once a frame: each answer builds Lua tables, and the shared logic asks many times a frame)
local api_n = {}
for _, k in ipairs({ 'get_party', 'get_player', 'get_info' }) do
    local f = windower.ffxi[k]; windower.ffxi[k] = function (...) api_n[k] = (api_n[k] or 0) + 1; return f(...) end
end
local t1 = os.clock(); while os.clock() - t1 < 0.3 do events.prerender() end   -- (the rules' and the claims' looks in it too)
api_n = {}; events.prerender(); events.prerender()
check("Windower's party, player and zone asked once a frame each, whatever the logic asks",
      (api_n.get_party or 0) <= 2 and (api_n.get_player or 0) <= 2 and (api_n.get_info or 0) <= 2,
      ('%d %d %d in two frames'):format(api_n.get_party or 0, api_n.get_player or 0, api_n.get_info or 0))

-- commands, as Windower gives them (the words after //xm)
local function cmd(...) chat = {}; events['addon command'](...); return chat[#chat] or '' end
check('//xm zoom 2', cmd('zoom', '2'):find('2.00', 1, true) ~= nil)
check("... what a command takes, said with Windower's //xm", cmd('zoom', 'x'):find('//xm zoom takes', 1, true) ~= nil, chat[#chat])
check('... an unknown one: the main commands with //xm in a line, then where the rest are; no update check offered', (function ()
    cmd('nope'); local m = table.concat(chat, '\n')
    return #chat == 2 and chat[1]:find('^%[ximap%] //xm status | report') ~= nil and chat[2] == "[ximap] Every setting: //xm list. Every command is in the README's Commands."
        and not m:find('update', 1, true) and not m:find('[^/]/xm ') end)(), table.concat(chat, ' | '))
check('//xm alone: no settings window on Windower, so the status', (function () cmd(); return #chat >= 2 and chat[1]:find('^%[ximap%] .+, loaded at %d%d:%d%d%.$') ~= nil end)(), table.concat(chat, ' | '))
check('//xm dots monsters ff8000 0.5', cmd('dots', 'monsters', 'ff8000', '0.5'):find('FF8000', 1, true) ~= nil)
check('//xm status: the build line and at most 5 more, each "[ximap] "', (function () cmd('status')
    for _, l in ipairs(chat) do if (l:sub(1, 8) ~= '[ximap] ') then return false end end
    return #chat >= 2 and #chat <= 6 and chat[1]:find('^%[ximap%] .+, loaded at %d%d:%d%d%.$') ~= nil end)(), table.concat(chat, ' | '))
check("... the game's sound off in its config (the registry's 0007): said, and the buttons make none", table.concat(chat, ' '):find("sound is off", 1, true) ~= nil)
check('//xm status all: every line too (the Window Effect, the map upload)', (function () cmd('status', 'all'); local m = table.concat(chat, ' ')
    return #chat > 8 and m:find('window effect: ', 1, true) ~= nil and m:find('map textures: none made yet', 1, true) ~= nil end)(), #chat)
-- the report holds no path: the game's folder in a status line (its window pieces unread here), a caught error's file
check('//xm report: report.txt written', cmd('report'):find('report.txt', 1, true) ~= nil)
local rf = io.open(dir .. '\\report.txt', 'r'); local rep = rf and rf:read('*a') or ''; if rf then rf:close() end
check("... with /xm status all's lines, and no path (the game's folder cut to its last part)", rep:find('window effect: ', 1, true) ~= nil
    and rep:find('John', 1, true) == nil and rep:find(', from ROM', 1, true) ~= nil, rep)
local scrub = require('xm_host_windower').scrub
for _, c in ipairs({
    { [[...ers\John Smith\Windower\addons\ximap\xm_app.lua:51: boom]], 'xm_app.lua:51: boom' },   -- (Lua 5.1's cut-down path)
    { [[\\server\share\bob\x.lua:3: y]], 'x.lua:3: y' },
    { [[no file 'D:/Win dower/addons/x.lua'; no file 'E:\a\b\']], [[no file 'x.lua'; no file '<path>']] },
    { [[read from its files in C:\Program Files (x86)\PlayOnline\SquareEnix\FINAL FANTASY XI\ROM (window pieces 0000ffff, sheets 1)]],
      [[read from its files in ROM (window pieces 0000ffff, sheets 1)]] },
    { [[Hidden now (1.5 s) by its rules...]], [[Hidden now (1.5 s) by its rules...]] },
}) do check('scrub: ' .. c[1], scrub(c[1]) == c[2], scrub(c[1])) end
-- the settings kept: data\Tester.lua, read back
local f = io.open(dir .. '\\data\\Tester.lua', 'r')
local txt = f and f:read('*a') or ''; if f then f:close() end
check('settings kept in data\\Tester.lua (the zoom, the dots)', txt:find('FF8000', 1, true) ~= nil and txt:find('["231"] = 2', 1, true) ~= nil, #txt)
local back = loadfile(dir .. '\\data\\Tester.lua')()
check('... and read back as a table', type(back) == 'table' and back.dots.monsters.color == 'FF8000' and back.zoom['231'] == 2)

-- the mouse: the wheel as the window's message (0x20A), over the map; nothing else blocked
-- (the map at 10, 10, 95 across in the canvas: 25 to 266 screen pixels, 13 to 133 in Windower's units at its UI scale 2)
local z0 = back.zoom['231']
-- ((20, 20) on the map only when taken as Windower's units, (140, 140) off it only so)
check("the wheel over the map (Windower's units): its zoom, the game not seeing it", events.mouse(10, 20, 20, 1) == true)
check("... beside it, though over it in screen pixels: the game's", events.mouse(10, 140, 140, 1) == false)
local f3 = io.open(dir .. '\\data\\Tester.lua', 'r'); local t3 = f3 and f3:read('*a') or ''; if f3 then f3:close() end
check('... zoomed in a step', t3:find('["231"] = ' .. tostring(z0 + 0.1), 1, true) ~= nil, z0)
local blocked = events.mouse(10, 5000, 5000, 1)
check('the wheel away from the map: the game\'s', blocked == false)
check('a mouse kind the map does not take: the game\'s', events.mouse(5, 0, 0, 0) == false)

-- the tracked target's distance: ximap's own (no other addon asked), live from where the game draws it while near
local function track_pkt(index)
    local b = {}
    for i = 1, 0x18 do b[i] = 0 end
    b[0x12 + 1], b[0x12 + 2] = index % 256, math.floor(index / 256)
    return string.char(unpack(b))
end
sent = {}
events['incoming chunk'](0x0F5, track_pkt(777))
for _ = 1, 3 do events.prerender() end
check("a target tracked: its distance beside its name, from where the game draws it (Tester at 10, 20; Leech at 40, 0)",
      calls.xm_track_name and calls.xm_track_name[1] == 'Leech  36.06', calls.xm_track_name and calls.xm_track_name[1])
mobs[777].x = 13; mobs[777].y = 24; events.prerender()
check('... and as it moves (live): 5.00', calls.xm_track_name and calls.xm_track_name[1] == 'Leech  5.00', calls.xm_track_name and calls.xm_track_name[1])
check('... no other addon asked (nothing sent)', #sent == 0, table.concat(sent, '; '))
-- another character: its own settings
me.name = 'Other'; events.login()
cmd('zoom', '3')
local f2 = io.open(dir .. '\\data\\Other.lua', 'r'); local t2 = f2 and f2:read('*a') or ''; if f2 then f2:close() end
check("logged in as another character: its own settings (data\\Other.lua)", t2:find('["231"] = 3', 1, true) ~= nil)

events.unload()
check('unloaded: the DLL asked to unhook at its next frame, nothing made here', calls.xm_uninstall_later ~= nil and calls.xm_uninstall == nil)
local af = io.open('../addon/ximap/ximap.lua', 'r'); local at = af:read('*a'); af:close()
check('old DLLs removed, builds too (ximap-0.0.1.5-windower.dll)', removed['ximap-0.0.1-windower.dll'] and removed['ximap-0.30.14-windower.dll'] and removed['ximap-0.0.1.5-windower.dll'])
check('the loaded DLL kept', not removed['ximap-' .. _addon.version .. '-windower.dll'])
check("Windower's entry the same version as Ashita's", at:match("addon%.version%s*=%s*'([^']+)'") == _addon.version, _addon.version)
os.remove(dir .. '\\data\\Tester.lua'); os.remove(dir .. '\\data\\Other.lua'); os.remove(dir .. '\\report.txt')
os.remove(dir .. '\\addons\\XIPivot\\data\\settings.xml')
print(fails == 0 and 'all passed' or (fails .. ' failed'))
os.exit(fails == 0 and 0 or 1)
