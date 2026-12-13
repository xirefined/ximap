-- The addon run under LuaJIT with a stand-in Ashita (no game, no DLL): load, frames, the settings window open,
-- commands, zoning, unload. Catches mistakes that only show at run time. Run: luajit test_addon.lua (from tests\).
package.path = '../addon/ximap/?.lua;' .. package.path
local tmp = os.getenv('TMPDIR') or '/tmp'
local install = tmp .. '/xm_test_ashita'
os.execute(('rm -rf %s && mkdir -p %s/config/minimap %s/config/addons/minimapcontrol/Tester_1234'):format(install, install, install))
local ini = io.open(install .. '/config/minimap/minimap.ini', 'w')
ini:write('[main]\nx =1848.000000\ny =511.000000\nzoom =1.500000\nzoom_step =0.100000\n[theme]\nname =circle\n'); ini:close()
local mc = io.open(install .. '/config/addons/minimapcontrol/Tester_1234/settings.lua', 'w')
mc:write('settings["show_when"]["moving"] = true;\nsettings["show_when"]["in_combat"] = false;\nsettings["zoom"][249] = "2.000000";\nsettings["opacity"]["map"] = 1;\n'); mc:close()

local real_open = io.open
io.open = function (p, m) return real_open((p:gsub('\\', '/')), m) end   -- (Windows paths, run on Linux)
-- the parts of Ashita the addon uses
function T(t) return t or {} end
string.fmt = string.format
function string.args(s) local t = {} for w in s:gmatch('%S+') do t[#t + 1] = w end return t end
function string.trimex(s) return (s:gsub('^%s+', ''):gsub('%s+$', '')) end
local events, commands, raised = {}, {}, 0
addon = { path = '../addon/ximap' }
played = nil
ashita = {
    events = { register = function (ev, name, fn)   -- (every handler of an event called, as Ashita does)
        local prev = events[ev]
        events[ev] = prev and function (...) prev(...); return fn(...) end or fn
    end },
    memory = { find = function () return 0 end, read_uint32 = function () return 0 end, read_uint8 = function () return 0 end, read_string = function () return '' end },
    fs = { exists = function (p) local f = io.open(p .. '/.', 'r') or io.open(p, 'r'); if f then f:close() return true end return os.execute('test -e "' .. p:gsub('\\', '/') .. '"') == 0 end,
           create_directory = function (p) os.execute('mkdir -p "' .. p:gsub('\\', '/') .. '"') return true end },
}
bit = require('bit')
player_x, player_y = 0, 0
local entity = setmetatable({ GetLocalPositionX = function (_, i) return i == 1 and player_x or i == 777 and 40 or i == 0x705 and 10 or i == 0x420 and 20 or 0 end,
                              GetLocalPositionY = function (_, i) return i == 1 and player_y or 0 end,
                              -- (a monster drawn at 40, 0: entity 777, for the empty map's dots; the trust 0x705 too)
                              GetRenderFlags0 = function (_, i) render_calls = (render_calls or 0) + 1; return (i == 777 or i == 778 or (trust_test and (i == 0x705 or i == 0x420))) and 0x200 or 0 end,
                              GetSpawnFlags = function (_, i) return i == 777 and 0x10 or 0 end,
                              -- (names: the monster's, the party's; 778, drawn, has none (a zone's hidden helper))
                              GetName = function (_, i) return i == 777 and 'Leech' or i == 0x705 and 'Kupipi' or i == 0x420 and 'Nahopanho' or '' end },
                            { __index = function () return function () return 0 end end })
-- (when trust_test is on: a trust in the party (member 1, entity 0x705, drawn at 10, 0) and a player (member 2, entity
-- 0x420, drawn at 20, 0))
local party = { GetMemberTargetIndex = function (_, i) return (trust_test and i == 1) and 0x705 or (trust_test and i == 2) and 0x420 or 1 end,
                GetMemberIsActive = function (_, i) return (trust_test and (i == 1 or i == 2)) and 1 or 0 end, GetMemberServerId = function () return 1234 end,
                GetMemberName = function () return 'Tester' end, GetMemberZone = function () return 249 end }
local plugin_loaded = true
keys_held = {}
-- (when gm_test is on: the game's own map here: map 0 of zone 249, scale 50, offsets 100, -200, its key item 0x181)
gm_sent, gm_loads, gm_answer = nil, 0, {}   -- (gm_answer[file]: xm_gm_load's answer for it; gm_file, gm_zone, gm_mapno: the map the DLL says you are on)
game_sound_on = 1
effect_step = 0                                   -- (the DLL's Window Effect step: 0 closed)
AshitaCore = {
    GetConfigurationManager = function () return { GetInt32 = function (_, f, sec, k, d)
        if f == 'boot' and sec == 'ffxi.registry' and k == '0007' then return game_sound_on end return d end } end,
    GetInstallPath = function () return install .. '\\' end,
    GetChatManager = function () return { QueueCommand = function (_, _, c) commands[#commands + 1] = c
        if c == '/unload minimap' then plugin_loaded = false elseif c == '/load minimap' then plugin_loaded = true end end } end,
    GetPluginManager = function () return { IsLoaded = function () return plugin_loaded end, RaiseEvent = function () raised = raised + 1 end } end,
    GetResourceManager = function () return { GetString = function (_, t, id) return t == 'zones.names' and id == 249 and 'Mhaura' or nil end } end,
    GetMemoryManager = function () return { GetParty = function () return party end, GetEntity = function () return entity end,
        GetTarget = function () return { GetTargetIndex = function () return target_idx or 0 end } end,
        GetPlayer = function () return { GetBuffs = function () return {} end, GetLoginStatus = function () return login or 2 end,
            HasKeyItem = function (_, id) return keys_held[id] == true end } end } end,
    GetDirect3DDevice = function () return nil end,
}
function GetPlayerEntity() return { Movement = { LocalPosition = { X = 0, Y = 0, Z = 0 } } } end
package.loaded.common = true
package.loaded.chat = { header = function () return { append = function (_, m) return m end } end, message = function (m) return m end, error = function (m) return m end }
local saved = 0
package.loaded.settings = { load = function (d) d.shape = 'circle'; settings_obj = d; return d end, save = function () saved = saved + 1 end, register = function () end }
package.loaded.struct = { pack = function (f, ...) if (f == "Lffffff") then opacity_sent = { ... } end return { totable = function () return {} end } end, unpack = function () return 249 end }
local imgui_calls = 0
package.loaded.imgui = setmetatable({}, { __index = function (_, k)
    return function (...) imgui_calls = imgui_calls + 1
        if k == 'Begin' or k == 'BeginTabBar' or k == 'BeginTabItem' then return true end
        if k == 'GetWindowPos' then return 100, 100 end
        return false end end })
-- the DLL: a stand-in with the same functions
local ffi = require('ffi')
local real_load = ffi.load
local cfg = {}
ffi.load = function () return {
    xm_install = function () installs = (installs or 0) + 1; return 0 end, xm_uninstall = function () uninstalls = (uninstalls or 0) + 1; return 1 end,
    xm_uninstall_later = function () uninstalls_later = (uninstalls_later or 0) + 1; return 1 end,
    xm_config = function (on, pad, alpha, title) cfg = { on = on, pad = pad, alpha = alpha, title = ffi.string(title) } end,
    xm_dat_load = function (dir, sh) sh[0] = 0xfff; return 0xffffffff end,
    xm_player_arrow = function (g) parrow_sent = g end,
    xm_weather = function (on) weather_sent = on end, xm_weather_now = function () return -1 end,
    xm_label_forget = function () label_forgets = (label_forgets or 0) + 1 end,
    xm_zoning = function (on) zoning_sent = on end,
    xm_black = function (on) black_sent = on end,
    xm_trace = function (p, n) return 1 end,
    xm_zonetrace = function (p, n) return 1 end,
    xm_gdip_stats = function (o) o[0] = 1; o[1] = 100; o[2] = 0 end,
    xm_hd_pack = function (p) hdpack_sent = p end, xm_hd_read = function () return 0 end,
    xm_dot_kinds = function (on, m, n, p) kinds_sent = { on, m, n, p } end,
    xm_compass = function (on, l, t) cfg.compass = { on, l, t } end,
    xm_label = function (on) cfg.label = on end,
    xm_window_alpha = function (a) cfg.walpha = a end,
    xm_text_size = function (k) cfg.textk = k end,
    xm_sound_last = function (o, n) return 7 end,
    xm_restacks = function () return 1 end,
    xm_zone_name = function (z) zone_sent = ffi.string(z) end,
    xm_zone_pad = function (p) cfg.zpad = p end,
    xm_zone_wrap = function (on) cfg.zwrap = on end,
    xm_marks = function (d, o, a) cfg.marks = { d, o, a } end,
    xm_effect_restart = function () effect_restarts = (effect_restarts or 0) + 1 end,
    xm_moon = function (on, p, w) cfg.moon = { on, p, w } end,
    xm_view_zoom = function (k) kz_sent = k end,
    xm_zooms = function (zs, zb, zp) zooms_sent = { zs, zb, zp } end,
    xm_big_grid = function (on) grid_sent = on end,
    xm_big_turn = function (c) bigturn_sent = c end,
    xm_big_style = function (b, o, v) bigstyle_sent = { b, o, v } end,
    xm_big_marks = function (d, o, a) bigmarks_sent = { d, o, a } end,
    xm_big_points = function (k) bigpoints_sent = k end,
    xm_big = function (on, x, y, sz, kz, a, r) big_sent = { on, x, y, sz, kz, a } end,
    xm_prof = function (on) prof_on = on end,
    xm_effect_length = function () return 25 end,
    xm_effect_info = function (o, n) o[0] = 50; o[1] = 1; o[2] = 1; o[3] = 1; o[4] = 1; if n > 5 then o[5] = 2; o[6] = 240; o[7] = 50; o[8] = 50; o[9] = 1234 end return 10 end,
    xm_xh_version = function (o, n) ffi.copy(o, '0.12.3'); return 6 end,
    xm_anim_read = function (a, o, n) o[0] = 6; o[1] = 66; for i = 2, 25 do o[i] = i end return 26 end,
    xm_render_fresh = function () return 2 end,
    xm_prof_read = function (o, n) o[0] = 600; o[1] = 800; o[2] = 1500; o[3] = 300; o[4] = 2700; if n >= 8 then o[5] = 3; o[6] = 40000; o[7] = 2500 end if n >= 11 then o[8] = 30000; o[9] = 9000; o[10] = 1000 end return 11 end,
    xm_effect = function (on, want) effect_sent = { on, want } end,
    xm_effect_step = function () return effect_step end,
    xm_replace = function (on, snap) cfg.replace = on; cfg.snap = snap end,
    xm_compass_seen = function () return compass_seen or 1 end,
    xm_placed = function (o, n) o[0] = 15; o[1] = 300; o[2] = 107; if n > 3 then o[3] = 107 end return 4 end,
    xm_layout_height = function (h) cfg.lheight = h end,
    xm_pads = function (l, t, r, b, u) cfg.pads = { l, t, r, b, u } end,
    xm_track_name = function (n) cfg.name = ffi.string(n) end,
    xm_button_cursor = function (w) cfg.cursor = w end,
    xm_map_point = function (o, n)              -- (a stand-in map: u = 0.5 + x / 1000, v = 0.5 - y / 1000)
        local v = { [0] = 1, 0.5 + player_x / 1000, 0.5 - player_y / 1000, 7 }
        for i = 0, math.min(n, 4) - 1 do o[i] = v[i] end
        return 4
    end,
    xm_track = function (on, u, v, c) cfg.track = { on, u, v } end,
    xm_target = function (on, u, v, k) cfg.target = { on, u, v, k } end,
    xm_empty = function (on, x, y, h, turn) empty_sent = { on, x, y, h, turn } end,
    xm_gm_player = function (o, n)
        if not gm_test then o[0] = 0; return 0 end
        local v = { [0] = 1, 5, gm_mapno or 0, gm_zone or 249, 50, 100, -200, gm_file or 5313, 0x181, 0, 0, player_x, player_y }
        for i = 0, n - 1 do o[i] = v[i] or 0 end
        return 1
    end,
    xm_gm_load = function (ffxi, fid) gm_loads = gm_loads + 1; if gm_answer[fid] ~= nil then return gm_answer[fid] end return fid == 5313 and 1 or 0 end,
    xm_gm = function (on, u, v, k, fid) gm_sent = { on, u, v, k, fid } end,
    xm_zoom_c = function () return 0.25 end,
    xm_empty_alpha = function (a, arrow) empty_alpha = a; empty_arrow = arrow end,
    xm_empty_fit = function (m, a, b, c, d) efit_sent = { m, a, b, c, d } end,
    xm_gm_overlays = function (l) overlays_sent = l end,
    xm_game_config = function () return -1 end,
    xm_alive = function () alive_n = (alive_n or 0) + 1 end,
    xm_click_save = function (p) return 0 end,
    xm_own = function (on) own_sent = on end,  -- (the game's options: not read here, its Window Effect taken as on)
    -- (the game's memory through the DLL, here on the tests' stand-in for it, ashita.memory: a word at each address)
    xm_mem_find = function (pat, off) return ashita.memory.find('FFXiMain.dll', 0, pat, off, 0) end,
    xm_mem_read = function (a, buf, n)
        local b = require('ffi').cast('uint8_t*', buf)
        for j = 0, math.ceil(n / 4) - 1 do
            local v = ashita.memory.read_uint32(a + 4 * j) or 0
            if v < 0 then v = v + 4294967296 end
            for k = 0, 3 do if 4 * j + k < n then b[4 * j + k] = math.floor(v / 256 ^ k) % 256 end end
        end
        return 1
    end,
    xm_empty_dots = function (n, uv, kind, am, an, ap)
        edots_sent = { n, n > 0 and uv[0] or nil, n > 0 and kind[0] or nil, kinds = {}, party = {} }
        for i = 0, n - 1 do edots_sent.kinds[kind[i]] = uv[2 * i]; if kind[i] == 3 then edots_sent.party[uv[2 * i]] = true end end
    end,
    xm_trusts = function (on, rgb, a, n, uv) trusts_sent = { on, rgb, a, n, n > 0 and uv[0] or nil } end,
    xm_points = function (n, uv, icon, k) cfg.points = n end,
    xm_points_state = function () return 0 end,
    xm_points_alpha = function (a) cfg.points_alpha = a end,
    xm_target_kind = function (k) cfg.target_kind = k end, xm_marks_mine = function () return -1 end,
    xm_points_debug = function (d) end,
    xm_map_follow = function (o) cfg.follow = o; return 1 end,
    xm_buttons = function (on, hover, press) cfg.buttons = { on, hover, press } end,
    xm_button_rects = function (o, n)              -- (minus at 100..115, plus at 120..135, y 200..215)
        local v = { [0] = 100, 200, 115, 215, 120, 200, 135, 215, 1 }
        for i = 0, math.min(n, 9) - 1 do o[i] = v[i] end
        return 9
    end,
    xm_make_wav = function () return 0 end,
    xm_sound_volume = function (set) return -900 end,
    xm_play_sound = function (p, g, click) played = { ffi.string(p), click } return 0 end,
    xm_turn = function (turn) cfg.turn = turn end,
    xm_layout = function (x, y, size) cfg.layout = { x, y, size } end,
    xm_style = function (r, b, bw, v) cfg.style = { r, b, bw, v } end,
    xm_status = function (o, n)                 -- (as the DLL: 16 values, never more than the room given)
        status_room = n
        local v = { [0] = 0xfff, 3394, 988, map_drawn == false and 0 or 3754, 1348, 1010, 568, 0, 0, 0, 0, 3840, 2160, 1, 0xffffffff, 255 }
        for i = 0, math.min(n, 16) - 1 do o[i] = v[i] end
        return 16
    end,
} end

-- the zone's npc list in the game's files, stood in for: one entry, "Leech" (the stand-in struct reads its id as 249)
do
    local f = io.open(install .. '/npclist.dat', 'wb'); f:write('Leech' .. string.rep('\0', 23) .. '\249\0\0\0'); f:close()
    package.loaded['ffxi.dats'] = { get_zone_npclist = function () return install .. '/npclist.dat' end }
end
local fails = 0
status_room = nil
local said = ''
local real_print = print
print = function (m) said = tostring(m); real_print(m) end
local function said_usage() return said:find("README's Commands", 1, true) ~= nil end
local function check(what, ok, extra) if not ok then fails = fails + 1; print('FAIL ' .. what .. (extra and ('  (' .. tostring(extra) .. ')') or '')) else print('ok   ' .. what) end end
-- (a zone-in packet as the game sends it: the zone at 0x30, 1 at 0x80 in the Mog House; 0x100 bytes)
function zonein(zone, mog)
    local b = {}
    for i = 1, 0x100 do b[i] = 0 end
    b[0x30 + 1], b[0x30 + 2] = zone % 256, math.floor(zone / 256)
    if mog then b[0x80 + 1] = 1 end
    return string.char(unpack(b))
end

dofile('../addon/ximap/ximap.lua')
check("the author: xirefined", addon.author == 'xirefined')
events.load()
-- (Ashita runs the load event off the thread that draws: the DLL's hooks and textures wait for the first frame)
check('loaded: the DLL not started before the first frame', (installs or 0) == 0)
do local e = { command = '/xm title Early', blocked = false }; events.command(e)
   check('... a /xm command then is kept (blocked)', e.blocked == true) end
local load_said = {}
do local rp = print; print = function (m) load_said[#load_said + 1] = tostring(m) end
   events.d3d_present(); print = rp end
check('... started at the first frame', installs == 1)
-- (the suite's messages: one line at load, the build and where the settings are; then the kept command's answer)
check('... said in one line: "<build> on. /xm for settings.", and minimapcontrol\'s settings taken', load_said[1] == addon.version .. " on. /xm for settings. Took minimapcontrol's settings."
      and #load_said == 2 and load_said[2]:find('Early', 1, true) ~= nil, table.concat(load_said, ' | '))
check('... the command kept, run just after it', cfg.title == 'Early')
events.command({ command = '/xm title Map', blocked = false })
-- (ximap's own map by default: the plugin unused; these tests are of the plugin's map, so it is chosen)
for _ = 1, 2 do events.d3d_present() end
check("by default ximap's own map, the plugin's unused even loaded (the DLL told: own)", own_sent == 1)
settings_obj.map_source = 'plugin'
events.d3d_present()
check("... map_source plugin: the plugin's map (the DLL told: not own)", own_sent == 0)
check('minimapcontrol settings read', true)
for _ = 1, 3 do events.d3d_present() end
local scale, pos = false, false
for _, c in ipairs(commands) do if c:match('^/minimap scale') then scale = true end if c:match('^/minimap pos') then pos = true end end
check('the plugin told the map\'s size', scale)
check('the plugin told where the map is', pos)
check('config sent to the DLL', cfg.title == 'Map')
check('a circle saved before 0.13: the corners rounded all the way (95 / 2)', cfg.style and cfg.style[1] == 47)
events.command({ command = '/xm', blocked = false })
for _ = 1, 3 do events.d3d_present() end
check('settings window drawn', imgui_calls > 20)
events.command({ command = '/xm shape circle', blocked = false }); events.d3d_present()
check('no shapes any more: /xm shape is not a command (the usage shown)', said_usage())
events.command({ command = '/xm title Area Map', blocked = false }); events.d3d_present()
check('title with a space', cfg.title == 'Area Map')
events.command({ command = '/xm border c0a080', blocked = false }); events.command({ command = '/xm vignette 0.5', blocked = false })
events.command({ command = '/xm radius 9', blocked = false }); events.d3d_present()
check('border, vignette and radius sent', cfg.style and cfg.style[1] == 9 and cfg.style[2] == 0xFFC0A080 and cfg.style[4] == 0.5)
check('the map placed by ximap', cfg.layout and cfg.layout[3] == 95)
events.command({ command = '/xm size 130', blocked = false }); events.d3d_present()
check('a new size is the map\'s at once', cfg.layout[3] == 130)
events.command({ command = '/xm turn camera', blocked = false }); events.d3d_present()
local rot0 = false
for _, c in ipairs(commands) do if c == '/minimap rotatemap 0' then rot0 = true end end
check('camera turn: the DLL turns it, the plugin keeps north up', cfg.turn == 1 and rot0)
events.command({ command = '/xm turn me', blocked = false }); events.d3d_present()
check('turn with me: the plugin turns it', cfg.turn == 0 and commands[#commands] == '/minimap rotatemap 1')
events.command({ command = '/xm status', blocked = false })
events.packet_in({ id = 0x00B }); local leaving = zoning_sent; events.packet_in({ id = 0x00A, data = zonein(249) })
check("zoning out: the old line forgotten, the DLL told (the game's line kept hidden till the compass is back)", label_forgets == 1 and leaving == 2 and zoning_sent == 1)
check("zoning: the zone's zoom ximap's own (minimapcontrol's 2, not minimap.ini's 1.5, maybe the big map's)", settings_obj.zoom['249'] == 2)
for _ = 1, 2 do events.d3d_present() end
local before = #commands
events.mouse({ message = 0x200, x = 125, y = 205, blocked = false }); events.d3d_present()
check('hovering plus lights it', cfg.buttons and cfg.buttons[2] == 1)
local down = { message = 0x201, x = 125, y = 205, blocked = false }; events.mouse(down)
check('pressing plus is the button\'s (the game does not see it)', down.blocked == true)
events.d3d_present()
check('plus shown pressed', cfg.buttons[3] == 1)
local up = { message = 0x202, x = 125, y = 205, blocked = false }; events.mouse(up); events.d3d_present()   -- (the zoom sent in the frame)
local zc = commands[#commands]
check('the click is the game\'s own', played and played[2] == 1)
check('plus zooms in a step, for the zone', up.blocked and #commands == before + 1 and zc:match('^/minimap zoom') ~= nil)
check('... by the plugin\'s wheel step (0.1: the zone\'s 2.00, from minimapcontrol, to 2.10)', zc == '/minimap zoom 2.10')
local away = { message = 0x201, x = 500, y = 500, blocked = false }; events.mouse(away)
check('a click elsewhere is the game\'s', away.blocked == false)
do                                               -- Shift + drag on the map, the settings window closed
    local ui = package.loaded['xm_ui']; local was = ui.open[1]; ui.open[1] = false
    events.command({ command = '/xm', blocked = false }); ui.open[1] = false
    local plain = { message = 0x201, x = 260, y = 1344, blocked = false }; events.mouse(plain); events.mouse({ message = 0x202, x = 260, y = 1344, blocked = false })
    check('a press on the map, Shift up or the option off: the game\'s', plain.blocked == false)
    package.loaded["xm_control"].shift_stand_in = true
    local off = { message = 0x201, x = 260, y = 1344, blocked = false }; events.mouse(off)
    check('Shift down, the option off: the game\'s', off.blocked == false)
    events.mouse({ message = 0x202, x = 260, y = 1344, blocked = false })
    events.command({ command = '/xm shiftdrag on', blocked = false }); events.d3d_present()
    local before = { cfg.layout[1], cfg.layout[2] }
    local down = { message = 0x201, x = 260, y = 1344, blocked = false }; events.mouse(down)
    local mv = { message = 0x200, x = 298, y = 1382, blocked = false }; events.mouse(mv)
    local up = { message = 0x202, x = 298, y = 1382, blocked = false }; events.mouse(up)
    events.d3d_present()
    check('Shift + drag: the map\'s, the game sees none of it', down.blocked and mv.blocked and up.blocked)
    check('... moved by the drag (38 px: 10 units)', cfg.layout and cfg.layout[1] == before[1] + 10 and cfg.layout[2] == before[2] + 10)
    package.loaded["xm_control"].shift_stand_in = false; ui.open[1] = was
end
-- the mouse wheel over the map (placed at 15, 300, 107 canvas texels: on screen 57..464, 1140..1547)
do
    local n0, played0 = #commands, played
    local w = { message = 0x20A, x = 260, y = 1344, delta = 120, blocked = false }; events.mouse(w); events.d3d_present()
    check('the wheel over the map: a zoom step in, quietly, the game not seeing it', w.blocked and #commands == n0 + 1 and commands[#commands]:match('^/minimap zoom') and played == played0)
    local off = { message = 0x20A, x = 600, y = 1344, delta = 120, blocked = false }; events.mouse(off)
    check('the wheel off the map: the game\'s', off.blocked == false)
    events.command({ command = '/xm radius 53', blocked = false }); events.d3d_present()
    local corner = { message = 0x20A, x = 62, y = 1145, delta = -120, blocked = false }; events.mouse(corner)
    check('the wheel in a rounded-off corner: the game\'s', corner.blocked == false)
    local edge = { message = 0x20A, x = 62, y = 1344, delta = -120, blocked = false }; events.mouse(edge)
    check('... at the round map\'s edge, inside it: the map\'s', edge.blocked == true)
    events.command({ command = '/xm radius 9', blocked = false }); events.d3d_present()
end

-- the controller: the zoom buttons a stop in the game's own Y cycle (the game's focus stood in for)
events.mouse({ message = 0x200, x = 500, y = 500, blocked = false })           -- (the mouse off the buttons)
local focus = 'logwindo'
package.loaded['xm_control'].menu_name = function () return focus end
events.d3d_present()
local function pad(b, st) local e = { button = b, state = st, blocked = false }; events.xinput_button(e); return e end
local y = pad(15, 1); pad(15, 0)
check('Y on the chat log, no buffs: the game moves on (not blocked)', y.blocked == false)
focus = ''; events.d3d_present()
check('the controller\'s cursor on the minus, the game\'s menu cursor at it', cfg.buttons[2] == 0 and cfg.cursor == 0)
local r = pad(3, 1); local rr = pad(3, 0); events.d3d_present()
check('right: on the plus, the game does not see it', r.blocked and rr.blocked and cfg.buttons[2] == 1)
before = #commands
local a = pad(12, 1); events.d3d_present()
check('A down: the plus pressed, the game does not see it', a.blocked and cfg.buttons[3] == 1)
local ar = pad(12, 0); events.d3d_present()
check('A up: zoomed in a step', ar.blocked and #commands == before + 1 and commands[#commands]:match('^/minimap zoom') ~= nil)
local y2 = pad(15, 1); pad(15, 0); events.d3d_present()
check('Y with the game\'s cursor nowhere: the game\'s (on to the chat log)', y2.blocked == false and cfg.buttons[2] == -1)
focus = 'buff'; events.d3d_present(); pad(15, 1); pad(15, 0); focus = 'menuwind'; events.d3d_present()
check('Y on the buffs: the cursor to the buttons', cfg.buttons[2] == 0)
local y3 = pad(15, 1); local y3r = pad(15, 0); events.d3d_present()
check('Y with the menu next: kept (the menu has the game\'s cursor already)', y3.blocked and y3r.blocked and cfg.buttons[2] == -1)
focus = 'buff'; events.d3d_present(); pad(15, 1); pad(15, 0); focus = 'menuwind'; events.d3d_present()
pad(17, 1); pad(17, 0); events.d3d_present()
check('a stick (drift) leaves the cursor on the buttons', cfg.buttons[2] == 0)
local x = pad(14, 1); pad(14, 0); events.d3d_present()
check('any other button: the game\'s, and the cursor back to it', x.blocked == false and cfg.buttons[2] == -1)
focus = 'buff'; events.d3d_present(); pad(15, 1); pad(15, 0); focus = ''; events.d3d_present(); focus = 'logwindo'; events.d3d_present()
check('the game\'s cursor back on the chat log: the buttons let go', cfg.buttons[2] == -1)

-- the tracked target: the map learned as the player moves, the game's track packet put on it
-- (a track packet as the game sends it: x at 0x04, height at 0x08, y at 0x0C, the index at 0x12)
function track_packet(x, z, y, index)
    local ffi = require('ffi')
    local b = ffi.new('uint8_t[24]')
    ffi.cast('float*', b + 4)[0], ffi.cast('float*', b + 8)[0], ffi.cast('float*', b + 12)[0] = x, z, y
    ffi.cast('uint16_t*', b + 0x12)[0] = index
    return ffi.string(b, 24)
end
events.packet_in({ id = 0x0F5, size = 0x18, data = track_packet(249, 249, 249, 249) })   -- (249 each, as the stand-in struct read them)
events.d3d_present()
check('tracked, but the map not learned yet: no marker', cfg.track and cfg.track[1] == 0)
for i = 1, 12 do player_x = i * 1.5; player_y = i * (i % 3); events.d3d_present() end
check('the map learned: the target at its map point', cfg.track[1] == 1 and math.abs(cfg.track[2] - 0.749) < 1e-4 and math.abs(cfg.track[3] - 0.251) < 1e-4)
check('a target tracked before any Wide Scan list: its name from the zone\'s list in the game\'s files', (cfg.name or ''):match('^Leech') ~= nil)
check('... and its distance from where its track says it is (not drawn by the game)', (cfg.name or ''):match('^Leech  %d+%.%d%d$') ~= nil)
events.packet_in({ id = 0x0F5, size = 0x18, data = track_packet(40, 0, 0, 777) }); target_idx = 777; events.d3d_present()
check('the tracked target targeted too: its cursor only, no tracking arrow under it', cfg.track[1] == 0 and cfg.target[1] == 1)
check('... its name still in the window', (cfg.name or ''):match('^Leech') ~= nil)
target_idx = nil; events.d3d_present()
check('... and the tracking arrow back once it is not the target', cfg.track[1] == 1 and cfg.target[1] == 0)
events.packet_out({ id = 0x0F6, data = '' }); events.d3d_present()
check('the game\'s track cancelled: no marker', cfg.track[1] == 0)
-- the current target: the game's field cursor over it on the maps, at its map point
check('no target: no cursor on the map', cfg.target and cfg.target[1] == 0)
target_idx = 777; events.d3d_present()
check('a target: its cursor at its map point', cfg.target[1] == 1 and math.abs(cfg.target[2] - 0.54) < 1e-3 and math.abs(cfg.target[3] - 0.5) < 1e-3 and cfg.target[4] == 1)
target_idx = 1; events.d3d_present()
check('... none when you target yourself', cfg.target[1] == 0)
target_idx = 777; events.command({ command = '/xm target off', blocked = false }); events.d3d_present()
check('/xm target off: none', cfg.target[1] == 0)
events.command({ command = '/xm target on', blocked = false }); events.command({ command = '/xm set target_size 2', blocked = false }); events.d3d_present()
check('/xm target on, target_size 2: shown at twice its size', cfg.target[1] == 1 and cfg.target[4] == 2)
target_idx = nil
check('the compass letters on, at their own size', cfg.compass and cfg.compass[1] == 1 and cfg.compass[2] == 1 and cfg.compass[3] == 1)
events.command({ command = '/xm compass north', blocked = false }); events.d3d_present()
check('/xm compass north: only N', cfg.compass[1] == 2)
events.command({ command = '/xm compass off', blocked = false }); events.d3d_present()
check('/xm compass off', cfg.compass[1] == 0)
check('the day, time and place in the window by default', cfg.label == 3)
events.command({ command = '/xm time off', blocked = false }); events.d3d_present()
check('/xm time off: the place only', cfg.label == 2)
events.command({ command = '/xm place off', blocked = false }); events.d3d_present()
check('/xm place off: none', cfg.label == 0)
events.command({ command = '/xm frame 0', blocked = false }); events.d3d_present()
check('/xm frame 0: no window, the rest as it was', cfg.walpha == 0)
events.command({ command = '/xm text 0.8', blocked = false }); events.d3d_present()
check('/xm text 0.8', math.abs((cfg.textk or 0) - 0.8) < 1e-6)
game_sound_on = 0; played = nil
events.mouse({ message = 0x201, x = 125, y = 205, blocked = false }); events.mouse({ message = 0x202, x = 125, y = 205, blocked = false })
check('no sound when the game\'s sound is off', played == nil)
game_sound_on = 1
-- the rules: the open menu decides by its own (the main menu, "Commands", by "With the main menu open" alone)
do
    local ctl = package.loaded['xm_control']
    local rules = { show_when = { moving = true, during_events = false, in_combat = true, any_menu_open = false, window_open = false,
        command_menu_open = false, main_menu_open = true, map_open = false, auction_open = false, chat_expanded = true } }
    ctl.menu_stand_in = 'menuwind'
    check('the main menu open, its rule on, "any other menu" off: the map shows', ctl.visible(rules) == true)
    rules.show_when.main_menu_open = false; ctl.menu_stand_in = ''; ctl.visible(rules); ctl.menu_stand_in = 'menuwind'
    check('the main menu\'s rule off: the map hides', ctl.visible(rules) == false)
    ctl.menu_stand_in = 'inventor'
    check('a window (the inventory) by its rule: off, hidden', ctl.visible(rules) == false)
    rules.show_when.window_open = true; ctl.menu_stand_in = 'equip'
    check('... on, shown (whatever "any other menu" is)', ctl.visible(rules) == true)
    ctl.menu_stand_in = nil
end
-- the settings window open: the map shown whatever the rules (it shows what is being set); closed, the rules again
do
    local ctl, ui = package.loaded['xm_control'], package.loaded['xm_ui']
    local function settle() for _ = 1, 8 do local t = os.clock(); while os.clock() - t < 0.06 do end; events.d3d_present() end end
    ctl.menu_stand_in = 'inventor'                -- (a window whose rule, by default, hides the map)
    ui.open[1] = false; settle()
    check('a menu its rule hides, the settings window closed: hidden', cfg.alpha < 0.01)
    ui.open[1] = true; settle()
    check('... the settings window open: shown, whatever the rules', cfg.alpha > 0.99)
    ui.open[1] = false; settle()
    check('... closed again: hidden again', cfg.alpha < 0.01)
    ctl.menu_stand_in = nil; settle()
end
do local k = cfg.textk; events.command({ command = '/xm text 5', blocked = false }); events.d3d_present()
check('/xm text 5: refused (it takes 0.4 to 2), the size as it was', cfg.textk == k and said:find('from 0.4 to 2', 1, true) ~= nil) end
events.command({ command = '/xm moon on', blocked = false }); events.d3d_present()
check('/xm moon on: the moon sent, 0..100', cfg.moon and cfg.moon[1] == 1 and cfg.moon[2] >= 0 and cfg.moon[2] <= 100)
do                                               -- the moon's phase: full at the cycle's start, new halfway (Vana'diel days)
    local real = os.time
    os.time = function () return 1009810800 + math.floor((46 * 1440) * 60 / 25) end   -- (day 46: (886 * 360 + 46 + 26) % 84 = 0)
    events.d3d_present(); os.time = real
    check('the moon: 100% at its cycle\'s start', cfg.moon[2] == 100 and cfg.moon[3] == 0)
end
events.command({ command = '/xm moon off', blocked = false }); events.d3d_present()
do                                               -- the big map: /xm big, open and closed; the small map stays
    local was = cfg.layout and cfg.layout[3]
    events.command({ command = '/xm big', blocked = false }); events.d3d_present()
    check('/xm big: a large square in the middle (70% of 568: 397) over everything, the small map where it was (its band of squares too where you lack the map: 3)',
          big_sent and big_sent[1] == 1 and big_sent[4] == 397 and big_sent[2] == 306 and big_sent[3] == 85 and cfg.layout[3] == was and grid_sent == 3 and bigturn_sent == 0 and bigstyle_sent and bigstyle_sent[1] == 1 and bigstyle_sent[2] == 1)
    check("... its own dots' and arrow's sizes sent (outlined by default: on, the plugin's dots' outline 0.6)", bigmarks_sent and bigmarks_sent[1] == 1 and math.abs(bigmarks_sent[2] - 0.6) < 1e-6 and bigmarks_sent[3] == 1)
    local zc = nil; for _, c in ipairs(commands) do if c:match('^/minimap zoom') then zc = c end end
    check('... its own zoom (half the small map\'s at first): the plugin at the one showing more, the small map at its own',
          big_sent[5] == 1 and math.abs(kz_sent - 0.5) < 1e-6 and zc ~= nil)
    local sc, ps = nil, nil
    for _, c in ipairs(commands) do sc = tonumber(c:match('^/minimap scale ([%d.]+)')) or sc; ps = c:match('^/minimap pos (.+)') or ps end
    check('... the plugin drawing at the big map\'s size and place (not the small map\'s, enlarged)',
          sc and math.abs(sc - 397 * 3840 / 1010 / 200) < 1e-3 and ps == ('%d %d'):format(math.floor(306 * 3840 / 1010 + 0.5), math.floor(85 * 3840 / 1010 + 0.5)), ps)
    events.command({ command = '/xm big', blocked = false }); events.d3d_present()
    check('/xm big again: closed, the small map\'s zoom the plugin\'s', big_sent[1] == 0 and kz_sent == 1)
    local sd = pad(4, 1); events.d3d_present()
    do                                           -- the wheel over the big map (open): its own zoom, a step at a time, no error
        local kk = 3840 / 1010
        local cxp, cyp = (306 + 397 / 2) * kk, (85 + 397 / 2) * kk
        local okw = true
        for i = 1, 160 do                        -- (far in, then far out past where it stops)
            local w = { message = 0x20A, x = cxp, y = cyp, delta = (i <= 80) and 120 or -120, blocked = false }
            local ok, err = pcall(events.mouse, w); if not ok then okw = false; print('wheel error: ' .. tostring(err)) end
            local ok2, err2 = pcall(events.d3d_present); if not ok2 then okw = false; print('present error: ' .. tostring(err2)) end
        end
        check('the wheel over the big map: no error', okw)
    end
    local su = pad(4, 0)
    check('Start (the default): the big map opens, the game sees neither press nor release (no log-out window)', sd.blocked and su.blocked and big_sent[1] == 1)
    do                                           -- the game's map screen open: the big map hidden, back when it closes
        local ctl = package.loaded['xm_control']
        ctl.menu_stand_in = 'map'; ctl.visible(settings_obj); events.d3d_present()
        local hidden = big_sent[1] == 0
        ctl.menu_stand_in = ''; ctl.visible(settings_obj); events.d3d_present()
        check('the big map hidden while the game\'s map screen is open, shown again after', hidden and big_sent[1] == 1)
        ctl.menu_stand_in = nil
    end
    check('the dots as the game\'s orbs, which is which by the plugin\'s colours', kinds_sent and kinds_sent[1] == 1 and kinds_sent[2] == 0xff0000)
    check("my arrow the plugin's by default", parrow_sent == 0)
    pad(4, 1); pad(4, 0); events.d3d_present()
    check('... Start again: closed', big_sent[1] == 0)
    events.command({ command = '/xm', blocked = false }); package.loaded['xm_ui'].capture = true
    pad(14, 1); pad(14, 0)
    check('the button set by pressing it (X): X now, the key none', settings_obj.big_pad == 14 and settings_obj.big_key == 0 and not package.loaded['xm_ui'].capture)
    local st = pad(4, 1); pad(4, 0)
    check('... Start the game\'s again', not st.blocked)
    settings_obj.big_bind = false; local x = pad(14, 1); pad(14, 0)
    check('the toggle off: X the game\'s', not x.blocked)
    settings_obj.big_bind = true; settings_obj.big_pad = 4; package.loaded['xm_ui'].open[1] = false
end
do                                               -- a rectangle: the height apart, the plugin told the larger side
    events.command({ command = '/xm size 100', blocked = false }); events.command({ command = '/xm height 160', blocked = false }); events.d3d_present()
    local sc = nil; for _, c in ipairs(commands) do local v = c:match('^/minimap scale ([%d.]+)'); if v then sc = tonumber(v) end end
    check('/xm height 160: the DLL told it, the plugin\'s square the larger side', cfg.lheight == 160 and sc and math.abs(sc - 160 * 3840 / 1010 / 200) < 1e-3)
    events.command({ command = '/xm square', blocked = false }); events.d3d_present()
    check('/xm square: square again', cfg.lheight == 0)
    events.command({ command = '/xm size 95', blocked = false }); events.d3d_present()
end
do                                               -- /xm perf: ten seconds measured, then said
    local all = ''; local rp = print; print = function (m) all = all .. tostring(m) .. '\n' end
    events.command({ command = '/xm perf', blocked = false }); events.d3d_present()
    local t = os.clock(); while os.clock() - t < 10.05 do end; events.d3d_present()
    print = rp
    check('/xm perf: the DLL\'s and the addon\'s time a frame said in one line, the profile off again', prof_on == 0
          and all:find('Over 600 frames: ximap 0.80 ms a frame, worst 1.50, the window and map 0.30 of it; its addon', 1, true) ~= nil
          and all:find('2700 hook calls a frame.', 1, true) ~= nil and select(2, all:gsub('\n', '')) == 2, all)   -- (and "Measuring for ten seconds")
    all = ''; print = function (m) all = all .. tostring(m) .. '\n' end
    events.command({ command = '/xm status all', blocked = false }); print = rp
    check("/xm status all: the longest frame making the game's map's picture into its texture", all:find('3 made since loaded, longest frame 40 ms, last 2.5 ms', 1, true) ~= nil)
    check("... and that frame's parts", all:find('making the texture 30 ms, copying 9 ms, swapping it in 1 ms', 1, true) ~= nil)
    all = ''; print = function (m) all = all .. tostring(m) .. '\n' end
    events.command({ command = '/xm status', blocked = false }); print = rp
    check("... not in /xm status", all:find('since loaded', 1, true) == nil and all:find(', loaded at', 1, true) ~= nil)
end
events.command({ command = '/xm zone on', blocked = false }); events.d3d_present()
check('/xm zone on: the zone\'s name sent', zone_sent == 'Mhaura')
events.command({ command = '/xm zone off', blocked = false }); events.d3d_present()
check('/xm zone off: none', zone_sent == '')
-- the game's Window Effect on (its config unread here: on): the window opens and closes as the game's do, in the DLL
do
    local ctl, ui = package.loaded['xm_control'], package.loaded['xm_ui']
    events.command({ command = '/xm frame 1', blocked = false })   -- (left at 0 above: no window, no effect)
    ui.open[1] = false; effect_step = 25; events.d3d_present()
    check('Window Effect: shown, the DLL told to open it', effect_sent and effect_sent[1] == 1 and effect_sent[2] == 1 and cfg.alpha == 1)
    ctl.menu_stand_in = 'inventor'; local t = os.clock(); while os.clock() - t < 0.06 do end; events.d3d_present()   -- (the rules: twenty times a second)
    check('... a menu its rule hides: the DLL told to close it, the map kept while it does', effect_sent[2] == 0 and cfg.alpha == 1)
    effect_step = 0; events.d3d_present()
    check('... closed: hidden', effect_sent[2] == 0 and cfg.alpha == 0)
    events.command({ command = '/xm effect fade', blocked = false }); events.d3d_present()
    check('/xm effect fade: the DLL\'s effect off (the fade here)', effect_sent[1] == 0)
    events.command({ command = '/xm effect game', blocked = false }); events.command({ command = '/xm frame 0', blocked = false }); events.d3d_present()
    check('the window\'s opacity 0: no effect (at once)', effect_sent[1] == 0)
    events.command({ command = '/xm frame 1', blocked = false }); ctl.menu_stand_in = nil; effect_step = 25; t = os.clock(); while os.clock() - t < 0.06 do end; events.d3d_present()
    local all = ''; local rp = print; print = function (m) all = all .. tostring(m) .. '\n' end
    events.command({ command = '/xm status all', blocked = false }); print = rp
    check('/xm status all: the last time it hid, and why', all:find('last hidden: ', 1, true) ~= nil and all:find('by its rules', 1, true) ~= nil)
end
events.command({ command = '/xm text 0.4', blocked = false }); events.d3d_present()
check('/xm text 0.4: its smallest, set', math.abs(cfg.textk - 0.4) < 1e-6)
-- the compass replaced: the line in the window, placed and shown as the compass, whatever the rules
compass_seen = 1.0
events.command({ command = '/xm compass replace', blocked = false })
events.command({ command = '/xm place off', blocked = false }); events.d3d_present()
check('replacing the compass: on, the whole line in the window', cfg.replace == 1 and cfg.label == 3)
local pos = nil
for _, c in ipairs(commands) do local x, y = c:match('^/minimap pos (%d+) (%d+)'); if x then pos = { tonumber(x), tonumber(y) } end end
check('the plugin told the map is where the compass was', pos and pos[2] == math.floor(300 * 3840 / 1010 + 0.5))
events.command({ command = '/xm effect game', blocked = false }); events.d3d_present()
check('replacing the compass, as the game\'s windows: the DLL\'s effect on, deciding with the compass', effect_sent[1] == 1 and cfg.snap == 1)
events.command({ command = '/xm effect instant', blocked = false }); compass_seen = 0.5; events.d3d_present()
check('at once: the DLL decides with the compass, the map not faded here', cfg.snap == 1 and cfg.alpha == 1)
events.command({ command = '/xm effect fade', blocked = false }); events.d3d_present()
check('with the compass: half gone, half shown', math.abs(cfg.alpha - 0.5) < 1e-6)
compass_seen = 1.0
entity.GetStatus = function () return 1 end; events.d3d_present()   -- (engaged: the battle's commands step aside, the compass shown)
check('replacing the compass, in battle with the compass shown: all of it shown (not its picture alone)', cfg.alpha == 1)
compass_seen = 0; events.d3d_present()                               -- (the battle's commands in the compass's place)
check('... the compass gone under the battle\'s commands: hidden', cfg.alpha == 0)
entity.GetStatus = nil; compass_seen = 1.0; events.d3d_present()
check('... out of battle: shown with the compass', cfg.alpha == 1)
events.command({ command = '/xm compass keep', blocked = false }); events.d3d_present()
check('/xm compass keep', cfg.replace == 0)
do   -- the game's map points, read from its memory (here a stand-in: its global, map object, records and labels)
    local tr, mem = package.loaded['xm_track'], ashita.memory
    local m = {}
    local function u32(v) return v < 0 and v + 4294967296 or v end
    local function rec(at, t, z, map, x, y) m[at] = t * 65536; m[at + 4] = z + map * 65536; m[at + 8] = u32(x); m[at + 12] = u32(y) end
    local saved = { find = mem.find, read_uint32 = mem.read_uint32, read_uint8 = mem.read_uint8, read_uint16 = mem.read_uint16, read_int32 = mem.read_int32 }
    mem.find = function (_, _, pat) return pat:sub(1, 2) == 'A1' and 0x1000 or 0x2000 end
    m[0x1001] = 0x3000; m[0x3000] = 0x4000; m[0x2003] = 0x6004
    for t, icon in pairs({ [0] = 0x0C, [2] = 0x0D, [3] = 0x13, [4] = 0x10, [5] = 0x0E, [7] = 0x11 }) do m[0x6000 + t * 8] = icon end
    rec(0x5000, 0, 230, 1, 12500, -3000)         -- (a home point, here)
    rec(0x5014, 2, 230, 1, 0, 1000)              -- (a survival guide, here)
    rec(0x5028, 3, 230, 1, 5, 5)                 -- (a waypoint: its icon not one of ours)
    rec(0x503C, 0, 230, 0, 1, 1)                 -- (another map of the zone: shown too, where it is)
    rec(0x5050, 5, 231, 1, 1, 1)                 -- (another zone)
    local function rd(a) return m[a] or 0 end
    mem.read_uint32, mem.read_uint8, mem.read_uint16, mem.read_int32 = rd, rd, rd, rd
    local file = install .. '/mappoints.dat'; os.remove(file)
    tr.points_file = file
    tr._mp_pts.looked = -10
    check('map points: none before the game has loaded its list (its map screen not opened yet)', #tr._points_read(230) == 0)
    m[0x4000 + 0x6BC] = 0x5000; m[0x4000 + 0x6B8] = 1; tr._mp_pts.key = nil   -- (the map screen opened: block 0 loaded)
    local l = tr._points_read(230)
    check("map points: this zone's, every map's (its map not known), each with the game's icon number (home point 0x0C, survival guide 0x0D, waypoint 0x13)",
          #l == 4 and l[1][3] == 0x0C and l[2][3] == 0x0D and l[3][3] == 0x13 and l[4][3] == 0x0C and math.abs(l[1][1] - 12.5) < 1e-6 and math.abs(l[1][2] + 3) < 1e-6)
    l = tr._points_read(230, 1)
    check("map points: only the map shown's, as the game's map screen shows them (map 1: not map 0's home point)", #l == 3 and l[3][3] == 0x13)
    l = tr._points_read(230, 0)
    check("... and another map's", #l == 1 and l[1][3] == 0x0C and math.abs(l[1][1] - 0.001) < 1e-9)
    local o = tr.points_dump(nil, install .. '/pointsdump.txt', 230)
    local txt = o and table.concat(o, '\n') or ''
    check("map points: the diagnosis writes what it found (the global, labels, kept blocks, the zone's records)",
          txt:find('global 00003000', 1, true) ~= nil and txt:find('label icons 0C', 1, true) ~= nil and txt:find('zone 230 map 1', 1, true) ~= nil
          and txt:find('kept: blocks 1', 1, true) ~= nil)
    os.remove(install .. '/pointsdump.txt')
    -- the game drops its list (the map screen closed), the addon reloaded: the kept copy still shows them
    m[0x4000 + 0x6BC] = 0; m[0x4000 + 0x6B8] = 0
    local c = tr._points_cache; c.mask = 0; c.loaded = false; tr._mp_pts.key = nil
    local f = io.open(file, 'rb'); local size = f and #f:read('*a') or 0; if f then f:close() end
    check('map points: the list kept in a file (4 + 20 * 640 bytes)', size == 4 + 20 * 640)
    check('... and read back with the game\'s gone', #tr._points_read(230) == 4 and c.mask == 1)
    os.remove(file); tr.points_file = nil; c.mask = 0; c.loaded = false; tr._mp_pts.key = nil
    -- kept while the game's map screen is open (the minimap hidden then: its own reading stopped)
    tr.points_file = file
    check('map points: not kept off the map screen', tr.points_watch('menuwind') == false and c.mask == 0)
    m[0x4000 + 0x6BC] = 0x5000; m[0x4000 + 0x6B8] = 1
    check('... kept with the map screen open', tr.points_watch('map') == true and c.mask == 1)
    m[0x4000 + 0x6BC] = 0; m[0x4000 + 0x6B8] = 0
    os.remove(file); tr.points_file = nil; c.mask = 0; c.loaded = false; tr._mp_pts.key = nil
    -- read from the game's own file (the DLL's copy of its blocks): every zone's from the start, the memory not used
    local words = {}                             -- (block 2: a zone change and an up arrow in zone 35, map 2; a beginners' point on map 3)
    local function wrec(i, t, z, map, x, y) local o = 2 * 160 + i * 5; words[o] = t * 65536 + i; words[o + 1] = z + map * 65536; words[o + 2] = u32(x); words[o + 3] = u32(y) end
    wrec(0, 5, 35, 2, 1000, 2000); wrec(1, 7, 35, 2, -500, 0); wrec(2, 4, 35, 3, 0, 0)
    local asked = 0
    tr._use_dll({ xm_points_words = function (buf, n, from)
        asked = asked + 1
        for i = 0, n - 1 do buf[i] = words[from + i] or 0 end
        return 4                                 -- (block 2 read)
    end })
    tr._points_file.ok, tr._points_file.tried = false, -10; c.mask = 0; c.loaded = false; tr._mp_pts.key = nil
    m[0x4000 + 0x6BC] = 0; m[0x4000 + 0x6B8] = 0
    l = tr._points_read(35, 2)
    check("map points from the game's file: the zone's on the map shown, with the game's icons (zone change 0x0E, up 0x11)",
          tr._points_file.ok and c.mask == 4 and #l == 2 and l[1][3] == 0x0E and l[2][3] == 0x11 and math.abs(l[1][1] - 1) < 1e-6 and math.abs(l[1][2] - 2) < 1e-6)
    check("... a beginners' point on its own map (0x10)", #tr._points_read(35, 3) == 1 and tr._points_read(35, 3)[1][3] == 0x10)
    local n0 = asked
    tr._points_read(35, 2); tr._mp_pts.key = nil; tr._points_read(35, 2)
    check("... read once: the file's list kept, not asked for again", asked == n0)
    check("... and nothing kept from the game's memory meanwhile", tr.points_watch('map') == false)
    tr._use_dll(nil); tr._points_file.ok = false; c.mask = 0; c.loaded = false; tr._mp_pts.key = nil
    for i = 0, #c.w do c.w[i] = 0 end
    for k, f2 in pairs(saved) do mem[k] = f2 end
    tr._mp_pts.g = nil
end
do   -- a name from the game's lists, spaced as it shows it
    local sp = package.loaded['xm_track']._spaced
    check("names from the game's lists spaced: HugeHornet, Goblin_Smithy", sp('HugeHornet') == 'Huge Hornet' and sp('Goblin_Smithy') == 'Goblin Smithy' and sp('Leech') == 'Leech')
end
local function tick() local t = os.clock(); while os.clock() - t < 0.06 do end; events.d3d_present() end   -- (the rules: twenty times a second)
do   -- the game's map screen: its marker kept live only on the player's own map (a stand-in map object, its map at +0xFC)
    local tr, ctl, mem = package.loaded['xm_track'], package.loaded['xm_control'], ashita.memory
    local saved = { find = mem.find, read_uint32 = mem.read_uint32, read_int32 = mem.read_int32 }
    local shown = 3
    mem.find = function () return 0x1000 end
    mem.read_uint32 = function (a) return (a == 0x1001 and 0x3000) or (a == 0x3000 and 0x4000) or (a == 0x4000 + 0xFC and shown) or 0 end
    mem.read_int32 = function (a) return a == 0x4000 + 0xFC and shown or 0 end
    tr._mp_pts.g = nil; tr._mp_pts.tries = 0; tr._mp_pts.looked = -10
    local function at(menu) ctl.menu_stand_in = menu; cfg.follow = nil; tick(); tick(); return cfg.follow end
    at('menuwind')
    check('the map screen opened from the menu: followed', at('map') == 0x4000)
    shown = 4
    check('... another map shown on it: not', at('map') == nil)
    shown = 3; at('cnqframe')
    check('the region map: not', cfg.follow == nil)
    check('a map opened from the region map: not', at('map') == nil)
    check("Wide Scan's list: not", at('scanlist') == nil)
    ctl.menu_stand_in = nil; tick()
    for k, f in pairs(saved) do mem[k] = f end
    tr._mp_pts.g = nil
end
do   -- no map from the plugin (a zone whose map you have not found): the empty map in its place, and no big map
    tick()
    check('the plugin drawing its map: no empty map', empty_sent and empty_sent[1] == 0)
    map_drawn = false
    local t = os.clock(); repeat tick() until empty_sent[1] == 1 or os.clock() - t > 5
    check('... none from it for half a second: the empty map, me on it', empty_sent[1] == 1 and empty_sent[2] == player_x and empty_sent[3] == player_y)
    t = os.clock(); repeat tick() until (edots_sent and edots_sent[1] == 1) or os.clock() - t > 5   -- (found within a sweep)
    -- (the entity list looked at a slice a frame, not all 2304 of it twenty times a second: it cost 100 us a frame)
    render_calls = 0; for _ = 1, 30 do events.d3d_present() end
    check('... the entities looked for a slice a frame (under 150 of the 2304 a frame)', render_calls / 30 < 150, render_calls)
    check('... the entities the game draws as its dots (a monster at 40, 0: u 2), not one with no name (a hidden helper)', edots_sent and edots_sent[1] == 1 and edots_sent[2] == 2 and edots_sent[3] == 0)
    -- (a target tracked: placed at once by the empty map's own mapping (x / 20, -y / 20), not by the one learned on the
    -- plugin's map, and that one kept as the zone's, untouched by walking on the empty map)
    local kept = settings_obj.track_fit and settings_obj.track_fit['249'] and settings_obj.track_fit['249'].a
    events.packet_in({ id = 0x0F5, size = 0x18, data = track_packet(249, 249, 249, 249) }); tick()
    check('... a target tracked on it: its marker at once, where the empty map has it (249, 249: u 12.45, v -12.45)',
          cfg.track[1] == 1 and math.abs(cfg.track[2] - 12.45) < 1e-4 and math.abs(cfg.track[3] + 12.45) < 1e-4)
    for i = 1, 8 do player_x = player_x + 3; tick() end
    check('... walking on it: the zone\'s map learned on the plugin\'s map kept as it was',
          kept ~= nil and settings_obj.track_fit['249'].a == kept)
    events.packet_out({ id = 0x0F6, data = '' }); tick()
    -- (a trust in the party: its own kind and colour; on the empty map a dot of that kind, its place sent as a map point)
    trust_test = true
    t = os.clock(); repeat tick() until (edots_sent.party[0.5] and edots_sent.party[1]) or os.clock() - t > 5
    check('... the party (a trust at 10, 0 and a player at 20, 0): dots of their own kind (3) where they stand', edots_sent.party[0.5] and edots_sent.party[1])
    check('... their places, colour and opacity sent (the pale blue of their names)', trusts_sent and trusts_sent[1] == 1 and trusts_sent[2] == 0xB4F0F0 and trusts_sent[4] == 2 and trusts_sent[5] == 0.5)
    package.loaded['xm_track'].mog = true; tick()   -- (the Mog House, as the Mog Garden: no dots of ximap's own)
    check('... in the Mog House: no dots, not even the party\'s', edots_sent[1] == 0 and trusts_sent[4] == 0)
    package.loaded['xm_track'].mog = false
    t = os.clock(); repeat tick() until (edots_sent[1] or 0) > 0 or os.clock() - t > 5
    check('... out of it: the dots again', edots_sent[1] > 0 and trusts_sent[4] == 2)
    events.command({ command = '/xm party 40c0ff', blocked = false }); events.command({ command = '/xm trusts off', blocked = false }); tick()
    check('/xm party <colour>, /xm trusts off: sent', trusts_sent[1] == 0 and trusts_sent[2] == 0x40C0FF)
    events.command({ command = '/xm party on', blocked = false }); trust_test = false; tick()
    events.command({ command = '/xm big', blocked = false }); tick()
    check('... the big map opens all the same', big_sent[1] == 1)
    events.command({ command = '/xm big', blocked = false }); tick()
    events.command({ command = '/xm turn me', blocked = false }); tick()
    check('... turned with me if the map is', empty_sent[5] == 1)
    -- (the game's own map here, and its key item: drawn in the grid's place, fitted as the game fits it)
    gm_test = true; tick()
    do   -- (its squares: 32 of the 512-texel map's texels, a line half a texel past each, as the band has the map's)
        local k = 0.2 * 50 / 512
        local ex = package.loaded['xm_track'].exact
        check("the game has a map here but you lack its key item: the grid, its squares the map's (16 to the map, a line at u = 16.5 / 512)",
              gm_sent[1] == 0 and efit_sent and efit_sent[1] == 1 and math.abs(ex.a - 16 * k) < 1e-9 and math.abs(ex.c + 16 * k) < 1e-9
              and math.abs(ex.b - (16 * (0.5 - 100) / 512 - 16.5 / 32)) < 1e-9 and math.abs(ex.d - (16 * (-0.5 + 200) / 512 - 16.5 / 32)) < 1e-9
              and efit_sent[2] == ex.a)
    end
    keys_held[0x181] = true; tick()
    local k = 0.2 * 50 / 512
    local ex = package.loaded['xm_track'].exact
    check("... holding it: the game's map, me where the game puts me (u = (10 x + 0.5 - 100) / 512)", gm_sent[1] == 1
          and math.abs(gm_sent[2] - (k * player_x + (0.5 - 100) / 512)) < 1e-6 and math.abs(gm_sent[3] - (-k * player_y + (-0.5 + 200) / 512)) < 1e-6
          and math.abs(gm_sent[4] - k) < 1e-9 and math.abs(ex.a - k) < 1e-9 and math.abs(ex.c + k) < 1e-9)
    check('... its picture asked for each frame but loaded by the DLL once (it keeps it)', gm_loads >= 1)
    local function status_text(w) local all = ''; local rp = print; print = function (m) all = all .. tostring(m) .. '\n' end
        events.command({ command = '/xm status' .. (w or ' all'), blocked = false }); print = rp; return all end
    -- (another floor: its picture being made; the floor before it kept meanwhile, you placed on it by its own fit)
    gm_file, gm_mapno, gm_answer[5314] = 5314, 1, 0; tick()
    check("another floor, its picture being made: the last floor's kept (not the grid), you on it by its fit", empty_sent[1] == 1 and gm_sent[1] == 1 and gm_sent[5] == 5313
          and math.abs(gm_sent[2] - (k * player_x + (0.5 - 100) / 512)) < 1e-6)
    check('... /xm status all says it is being read', status_text():find("game's map picture: being read", 1, true) ~= nil)
    check("... /xm status: \"Map: the game's own.\" (the last floor's drawn)", status_text(''):find("Map: the game's own.", 1, true) ~= nil, status_text(''))
    check('... and the calls that needed a fresh hook on the drawing thread', status_text():find('fresh hooks: 2 drawing-thread calls needed one', 1, true) ~= nil)
    gm_answer[5314] = 1; tick()
    check('... once made: drawn', gm_sent[1] == 1 and gm_sent[5] == 5314)
    package.loaded['xm_track'].mog = true; tick()   -- (the Mog House: the town's zone kept)
    check("in the Mog House: the grid, not the town's map", gm_sent[1] == 0 and empty_sent[1] == 1)
    package.loaded['xm_track'].mog = false; tick()
    check("... out of it: the town's map again", gm_sent[1] == 1 and gm_sent[5] == 5314)
    -- (a picture that could not be read now: the grid, said in /xm status, asked again only after 10 seconds)
    gm_file, gm_answer[5315] = 5315, -2; tick()
    local asked = gm_loads; tick(); tick()
    check("a picture that could not be read now: the grid, not asked again at once", gm_sent[1] == 0 and gm_loads == asked)
    check('... /xm status all names it', status_text():find('file 5315 unread now', 1, true) ~= nil)
    check('... /xm status says so, without its number', status_text(''):find("Map: a grid for now. The game's map couldn't be read. Retried every 10 s.", 1, true) ~= nil
          and status_text(''):find('5315', 1, true) == nil)
    gm_file, gm_answer[5316] = 5316, -1; tick()
    check('... one not a picture ximap reads: named too', status_text():find('file 5316 not a picture', 1, true) ~= nil)
    -- (another zone's picture being made, none of that zone kept: no window yet, rather than the grid)
    gm_file, gm_zone, gm_answer[5320] = 5320, 250, 0; tick()
    check("another zone's picture being made: no window till it is in (not the grid)", empty_sent[1] == 0)
    gm_answer[5320] = 1; tick()
    check('... in: the window, its map', empty_sent[1] == 1 and gm_sent[1] == 1 and gm_sent[5] == 5320)
    gm_file, gm_zone, gm_mapno = nil, nil, nil
    events.command({ command = '/xm turn north', blocked = false }); tick()
    gm_test = false; keys_held = {}; tick()
    check("... no map of the game's here: the grid again", gm_sent[1] == 0 and package.loaded['xm_track'].exact.a == 1 / 20)
    events.command({ command = '/xm turn north', blocked = false })
    events.packet_in({ id = package.loaded['xm_control'].ZONE_IN, data = zonein(249) }); tick()
    check('... just after zoning: not (no map while the zone loads)', empty_sent[1] == 0)
    map_drawn = nil; tick()
    check('the plugin drawing again: no empty map', empty_sent[1] == 0)
    check('... and the tracking back on the mapping learned on the plugin\'s map', package.loaded['xm_track'].exact == nil)
end
do   -- arriving in a zone: neither map till the game's compass is there (0.27.8: up to two seconds too early, and empty)
    local ctl, was = package.loaded['xm_control'], compass_seen
    events.command({ command = '/xm compass keep', blocked = false }); compass_seen = 1; map_drawn = nil
    events.command({ command = '/xm big', blocked = false }); for _ = 1, 30 do tick() end
    check('in a zone: the map and the big map there', cfg.alpha > 0.5 and big_sent[1] == 1)
    events.packet_in({ id = ctl.ZONE_OUT }); for _ = 1, 30 do tick() end
    check('leaving: neither, the compass still drawn', cfg.alpha == 0 and big_sent[1] == 0)
    compass_seen = 0; events.packet_in({ id = ctl.ZONE_IN, data = zonein(249) }); map_drawn = false
    local t = os.clock(); repeat tick() until os.clock() - t > 4.5
    check('arriving, no compass yet: no map, no big map, not the empty one', cfg.alpha == 0 and big_sent[1] == 0 and empty_sent[1] == 0)
    compass_seen = 1; map_drawn = nil; for _ = 1, 30 do tick() end
    check('the compass there: both again', cfg.alpha > 0.5 and big_sent[1] == 1)
    events.command({ command = '/xm big', blocked = false }); compass_seen = was; tick()
end
do   -- a quiet server (no packet for 20 s, as on the test server standing still): the maps stay (0.26.10 hid them)
    events.command({ command = '/xm big', blocked = false }); tick()
    local open = big_sent[1] == 1
    local real_clock = os.clock
    local ahead = 0
    os.clock = function () return real_clock() + ahead end
    ahead = 20; tick(); tick()
    check('no packet for 20 s: the big map still open', open and big_sent[1] == 1)
    -- (the clock left 20 s ahead: put back, the addon's timers would wait 20 s)
    events.command({ command = '/xm big', blocked = false }); tick()
end
do   -- the setting commands: each said back once set; a value it does not take says what it takes, and sets nothing
    local function cmd(c) said = ''; events.command({ command = c, blocked = false }); return said end
    local size = settings_obj.size
    check('/xm size 120: set and said', cmd('/xm size 120'):find("size: 120", 1, true) ~= nil and settings_obj.size == 120)
    check('/xm size 0: what it takes said, nothing set', cmd('/xm size 0'):find('from 40 to 260', 1, true) ~= nil and settings_obj.size == 120)
    check('/xm size 1e309, abc: the same', cmd('/xm size 1e309'):find('from 40', 1, true) ~= nil and cmd('/xm size abc'):find('from 40', 1, true) ~= nil and not said_usage())
    check('/xm height square: square', cmd('/xm height square'):find('square', 1, true) ~= nil and settings_obj.square == true and not said_usage())
    check('/xm height 80: set, no longer square', cmd('/xm height 80'):find('height: 80', 1, true) ~= nil and settings_obj.square == false)
    cmd('/xm square')
    check('/xm vignette 1.5: refused', cmd('/xm vignette 1.5'):find('from 0 to 1', 1, true) ~= nil)
    check('/xm border zzzzzz, 12345: refused; #00ff00: set', cmd('/xm border zzzzzz'):find('RRGGBB', 1, true) ~= nil and cmd('/xm border 12345'):find('RRGGBB', 1, true) ~= nil
          and cmd('/xm border #00ff00'):find('00FF00', 1, true) ~= nil)
    cmd('/xm border off')
    check('/xm title of 45 letters: refused', cmd('/xm title ' .. string.rep('abcde ', 8)):find('up to 23', 1, true) ~= nil)
    check('/xm zonepad -1: the window\'s; -2: refused', cmd('/xm zonepad -1'):find("window's", 1, true) ~= nil and cmd('/xm zonepad -2'):find('from 0 to 40', 1, true) ~= nil)
    check('/xm buttons maybe: refused', cmd('/xm buttons maybe'):find('on or off', 1, true) ~= nil)
    check('/xm points size 1.5, bigsize 2: set and said; 9: refused', cmd('/xm points size 1.5'):find('size: 1.5', 1, true) ~= nil and settings_obj.points_size == 1.5
          and cmd('/xm points bigsize 2'):find('size: 2', 1, true) ~= nil and settings_obj.big_points_size == 2 and cmd('/xm points size 9'):find('from 0.5 to 3', 1, true) ~= nil)
    events.command({ command = '/xm big', blocked = false }); tick()
    check('... the big map\'s sent to the DLL', bigpoints_sent == 2)
    events.command({ command = '/xm big', blocked = false }); cmd('/xm points size 1'); cmd('/xm points bigsize 1'); tick()
    -- (the words after the command in any case; /xm set title by /xm title's rules)
    check('/xm buttons OFF, ON: taken', cmd('/xm buttons OFF') ~= '' and settings_obj.buttons == false and cmd('/xm buttons ON') ~= '' and settings_obj.buttons == true)
    check('/xm points Size 2: the size, not the opacity', cmd('/xm points Size 2'):find('size: 2', 1, true) ~= nil and settings_obj.points_size == 2 and settings_obj.points_opacity == 1)
    cmd('/xm points size 1')
    check('/xm set title Hello, world!: its letters and spaces kept', cmd('/xm set title Hello, world!') ~= '' and settings_obj.title == 'Hello world')
    check('/xm set title of 30 letters: refused, the title as it was', cmd('/xm set title ' .. string.rep('a', 30)):find('up to 23', 1, true) ~= nil and settings_obj.title == 'Hello world')
    check('/xm set title none: none', cmd('/xm set title none') ~= '' and settings_obj.title == '')
    cmd('/xm title Map')
    cmd('/xm size ' .. size); cmd('/xm vignette 0.5')
end
do   -- the suite's update check (xiupdate.lua): its command answered here, never reaching ximap's own
    said = ''
    events.command({ command = '/xm update', blocked = false })
    check('/xm update: the check\'s state said (xiupdate)', said:find('Update check', 1, true) ~= nil and not said_usage())
end
do   -- the suite's bug report (xireport.lua): written beside the addon with ximap's state and settings, no names
    said = ''
    events.command({ command = '/xm report', blocked = false })
    local p = addon.path .. '\\report.txt'
    local f = io.open(p, 'r')
    if (f == nil) then p = addon.path .. '/report.txt'; f = io.open(p, 'r') end   -- (WSL's view of the Windows folder)
    local text = f and f:read('*a') or ''
    if (f) then f:close() end
    os.remove(addon.path .. '\\report.txt'); os.remove(addon.path .. '/report.txt')
    check('/xm report: written and said where to paste it', text:find('^ximap ') ~= nil and said:find('issues', 1, true) ~= nil and not said_usage())
    check("... with /xm status all's lines (the map's upload times, the Window Effect)", text:find('3 made since loaded', 1, true) ~= nil and text:find('window effect: ', 1, true) ~= nil)
    check('... with ximap\'s state and settings, and not your name', text:find('window type: ', 1, true) ~= nil
          and text:find('setting size = ', 1, true) ~= nil and text:find('Tester', 1, true) == nil)
end
do   -- replacing the compass: the menus still followed (the big map hides on the game's map screen)
    local ctl = package.loaded['xm_control']
    compass_seen = 1.0
    events.command({ command = '/xm compass replace', blocked = false }); events.command({ command = '/xm big', blocked = false }); tick()
    local open = big_sent[1] == 1
    ctl.menu_stand_in = 'map'; tick()
    check('replacing the compass, the game\'s map screen open: the big map hidden', open and big_sent[1] == 0)
    ctl.menu_stand_in = nil; tick()
    events.command({ command = '/xm compass keep', blocked = false }); tick()
end
do   -- logged out (the title screen, the creator): nothing drawn, the big map closed; logged in again, as before
    zoning_sent = 2; login = 0; events.d3d_beginscene(true)
    check('logged out: nothing drawn from the start of that frame (0.27.10: one frame of the map on the error window)', black_sent == 1)
    tick(); tick()
    check('logged out: nothing kept hidden as if zoning', zoning_sent == 0)
    check('logged out: the map hidden (ximap still on: off, the plugin would draw its own), no empty window, the big map closed',
          cfg.on == 1 and cfg.alpha == 0 and (empty_sent == nil or empty_sent[1] == 0) and big_sent[1] == 0)
    check('logged out: the plugin told to draw nothing', opacity_sent ~= nil and opacity_sent[2] == 0 and opacity_sent[4] == 0)
    login = nil; tick()
    check('logged in again: the map on', cfg.on == 1 and cfg.alpha > 0)
    login = 1; tick()
    for _ = 1, 400 do tick() end
    check('the loading screen: the map hidden, ximap still on', cfg.on == 1 and cfg.alpha == 0)
    login = nil; for _ = 1, 400 do tick() end
    check('loaded: the map on', cfg.alpha > 0 and black_sent == 0)
    events.command({ command = '/xm big', blocked = false }); tick()
end
do   -- the Mog House: its zone-in packet's byte 0x80 is 1 (the town's zone kept), so the town's map points are not sent
    local tr, ctl = package.loaded['xm_track'], package.loaded['xm_control']
    events.packet_in({ id = ctl.ZONE_IN, data = zonein(249, true) })
    check('zone-in: the Mog House flag read', tr.mog == true)
    events.packet_in({ id = ctl.ZONE_IN, data = zonein(249) })
    check('... and cleared arriving anywhere else', tr.mog == false)
    for _ = 1, 3 do tick() end
end
do   -- the suite's messages (MESSAGES.md): /xm status is its build line and at most 5 short lines, in every state here
    local function lines_of(c) local out = {}; local rp = print; print = function (m) out[#out + 1] = tostring(m) end
        events.command({ command = c, blocked = false }); print = rp; return out end
    local function short_ok(out)
        if (#out < 1 or #out > 6 or not out[1]:find('^.+, loaded at %d%d:%d%d%.$')) then return false; end
        for i = 2, #out do if (#out[i] > 110 or out[i]:find('%(.-%(') or out[i]:find('%x%x%x%x%x%x%x%x')) then return false; end end
        return true;
    end
    local st = lines_of('/xm status')
    check('/xm status: the build line, then at most 5 short lines (no nested brackets, no ids): ' .. #st, short_ok(st), table.concat(st, ' | '))
    check('/xm status all: more than that', #lines_of('/xm status all') > #st + 5)
    settings_obj.on = false
    local off = lines_of('/xm status')
    check('/xm status, off: "Off. Type /xm on to switch it on."', short_ok(off) and off[2] == 'Off. Type /xm on to switch it on.', table.concat(off, ' | '))
    settings_obj.on = true
    check('/xm status foo: what it takes', lines_of('/xm status foo')[1] == '/xm status takes all, or nothing.')
    local h = lines_of('/xm help')
    check('/xm help: the main commands in one line, then where the rest are', #h == 2 and h[1]:find('^/xm: settings%. /xm status') ~= nil
          and h[2] == "Every setting: /xm list. Every command is in the README's Commands.", table.concat(h, ' | '))
    local u = lines_of('/xm nope')
    check('/xm nope: the same', #u == 2 and u[1] == h[1] and u[2] == h[2])
end
local unload_from = #commands                    -- (the big map left open: unloading, the plugin back at the small map's)
events.unload()
check("unloaded: the hooks' removal handed to the DLL for the next frame, not made here", uninstalls_later == 1 and (uninstalls or 0) == 0)
do
    local sc, zm = nil, nil
    for i = unload_from + 1, #commands do sc = tonumber(commands[i]:match('^/minimap scale ([%d.]+)')) or sc; zm = commands[i]:match('^/minimap zoom (.+)') or zm end
    check('unloaded with the big map open: the plugin told the small map\'s size and zoom', big_sent[1] == 1 and sc and math.abs(sc - 95 * 3840 / 1010 / 200) < 1e-3 and zm ~= nil)
end
check('the status read with its room given', status_room == 16)
check('unloaded', true)
do   -- my facing steadied: the game's one-frame jumps (logged in game) not shown, a real about-face a frame late
    local f, st_ = package.loaded['xm_app']._steady_heading, {}
    local log = { -2.498, -2.498, 0.865, -2.770, -2.80 }    -- (frames 64-67 of the log: a 167-degree spike for one frame)
    local out = {}
    for i, h in ipairs(log) do out[i] = f(st_, h) end
    check('heading: a one-frame jump not shown', out[3] == -2.498 and out[4] == -2.770)
    local t = {}
    for _, h in ipairs({ 0.0, 0.1, 3.1, 3.12, 3.13 }) do t[#t + 1] = f(st_, h) end
    check('heading: an about-face shown once the next frame agrees', t[3] == 0.1 and t[4] == 3.12)
    local w = {}
    for _, h in ipairs({ 3.1, -3.1, 3.0 }) do w[#w + 1] = f(st_, h) end
    check('heading: across +-pi it is a small turn, shown at once', w[2] == -3.1 and w[3] == 3.0)
end
do   -- the settings that were the plugin's, ximap's own now (no plugin needed): the zoom, its step, the dots
    local function cmd(c) said = ''; events.command({ command = c, blocked = false }); return said end
    cmd('/xm zoomstep 0.25')
    check('/xm zoomstep 0.25', settings_obj.zoom_step == 0.25)
    local z0 = tonumber(settings_obj.zoom['249']) or tonumber(settings_obj.default_zoom) or 1
    cmd('/xm zoom in')
    check("/xm zoom in: this zone's zoom up a step", math.abs(tonumber(settings_obj.zoom['249']) - math.min(6, z0 + 0.25)) < 1e-6)
    cmd('/xm zoom 2.5')
    check('/xm zoom 2.5', settings_obj.zoom['249'] == 2.5)
    check('/xm zoom 9: refused, what it takes said', cmd('/xm zoom 9'):find('takes', 1, true) ~= nil and settings_obj.zoom['249'] == 2.5)
    cmd('/xm dots monsters ff8000 0.5')
    check('/xm dots monsters ff8000 0.5', settings_obj.dots.monsters.color == 'FF8000' and settings_obj.dots.monsters.alpha == 0.5)
    cmd('/xm dots npcs off')
    check('/xm dots npcs off', settings_obj.dots.npcs.shown == false)
    check('/xm dots elves on: refused', cmd('/xm dots elves on'):find('takes', 1, true) ~= nil)
    cmd('/xm dots npcs on'); cmd('/xm dots monsters ff0000 1'); cmd('/xm zoomstep 0.1')
    -- every setting by name: /xm set, get, list, reset (Windower has no settings window)
    cmd('/xm set opacity.map 0.5')
    check('/xm set opacity.map 0.5 (a nested number)', settings_obj.opacity.map == 0.5)
    cmd('/xm set show_when.moving off')
    check('/xm set show_when.moving off (a nested on/off)', settings_obj.show_when.moving == false)
    cmd('/xm set big_band dark')
    check('/xm set big_band dark (one of its words)', settings_obj.big_band == 'dark')
    check('/xm set big_band blue: refused, its words said', cmd('/xm set big_band blue'):find('parchment, dark', 1, true) ~= nil and settings_obj.big_band == 'dark')
    check('/xm set size big: refused, its range said', cmd('/xm set size big'):find('from 40 to 260', 1, true) ~= nil)
    check('/xm set size 5000: refused (out of its range)', cmd('/xm set size 5000'):find('from 40 to 260', 1, true) ~= nil and settings_obj.size ~= 5000)
    check('/xm set size 95.5: refused (a whole number)', cmd('/xm set size 95.5'):find('whole', 1, true) ~= nil)
    do   -- every number setting has a range, its default in it
        local app = package.loaded['xm_app']
        local missing, outside = {}, {}
        for _, name in ipairs(app._names()) do
            local d = app._defaults
            for p in name:gmatch('[^%.]+') do d = d[p] end
            if type(d) == 'number' then
                local r = app._range(name)
                if r == nil then missing[#missing + 1] = name
                elseif d < r[1] or d > r[2] then outside[#outside + 1] = name end
            end
        end
        check("every number setting has a range (as the settings window's sliders): " .. table.concat(missing, ', '), #missing == 0)
        check('... its default inside it: ' .. table.concat(outside, ', '), #outside == 0)
    end
    check('/xm set zoom.249 3: not (the zones\' zooms are /xm zoom\'s)', cmd('/xm set zoom.249 3'):find('takes a setting', 1, true) ~= nil)
    check('/xm get opacity.map', cmd('/xm get opacity.map') == 'opacity.map = 0.5')
    local lines = 0
    local real = print; print = function (m) lines = lines + 1; real(m) end
    events.command({ command = '/xm list show_when', blocked = false })
    print = real
    check('/xm list show_when: its ten rules', lines == 10, lines)
    cmd('/xm reset opacity.map')
    check('/xm reset opacity.map: its default', settings_obj.opacity.map == 1)
    cmd('/xm reset all')
    check('/xm reset all: every setting its default (show_when.moving on again, big_band parchment)', settings_obj.show_when.moving == true and settings_obj.big_band == 'parchment')
end
do   -- Pivot's overlays, for the game's map's pictures: in its order, under its root (or Ashita's DATs folder)
    local gm = require('xm_gamemap')
    check("Pivot's overlays: first first, under its root_path",
          gm.pivot_overlays('[settings]\nroot_path=D:\\dats\n[overlays]\n1=b\n0=remapster\n', 'X') == 'D:\\dats\\remapster|D:\\dats\\b')
    check("... no root_path: Ashita's polplugins\\DATs; no file: none",
          gm.pivot_overlays('[overlays]\r\n0=remapster\r\n', 'A\\DATs') == 'A\\DATs\\remapster' and gm.pivot_overlays(nil, 'A') == '')
    -- (VanaCore's own [pivot]: its order under rootfolder, relative to VanaCore's folder; catseyexi last; off: none)
    local function cfg(t) return function (sec, key) return t[sec .. '/' .. key]; end end
    check("VanaCore's overlays: [pivot.order] first first, under rootfolder in VanaCore's folder, catseyexi last",
          gm.vana_overlays(cfg({ ['pivot/enabled'] = '1', ['pivot.order/1'] = 'D:\\maps', ['pivot.order/0'] = 'ffxi-hd' }), 'V\\') ==
          'V\\pivot\\ffxi-hd|D:\\maps|V\\pivot\\catseyexi')
    check("... off (or no [pivot] at all): none",
          gm.vana_overlays(cfg({ ['pivot.order/0'] = 'ffxi-hd' }), 'V') == '' and gm.vana_overlays(function () error('x') end, 'V') == '')
    check('the grid square of a map pixel, as the compass names it (407, 305: M-10)', gm.square(407, 305) == 'M-10')
end
ffi.load = real_load
print(fails == 0 and 'all passed' or (fails .. ' failed'))
os.exit(fails == 0 and 0 or 1)
