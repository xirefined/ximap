--[[
* ximap - its logic, shared by both loaders (Ashita: ximap.lua; Windower: windower/ximap/ximap.lua): the settings,
* the map each frame (the plugin's, or the game's own), its window, the rules for showing it, the commands. What only a
* loader can do (its events, settings file, messages, the DLL, paths) comes from it through app.init(host); the game
* through xm_game, its memory through xm_mem. Plain Lua 5.1 (Windower's): no ffi, struct or Ashita's common here.
--]]

local bit      = require 'bit';
local game     = require 'xm_game';
local bytes    = require 'xm_bytes';
local control  = require 'xm_control';
local buttons  = require 'xm_buttons';
local track    = require 'xm_track';
local commands = require 'xm_commands';
local gamemap  = require 'xm_gamemap';

local app = {};

local defaults = {
    on = true,
    size = 95,                                -- the map, in the game's interface units (about 360 px at 4K): its width
    square = true,                            -- ... as tall as wide; else:
    height = 95,                              -- ... its height
    pad = 8,
    pads_own = false,                         -- the padding each side's own (else pad all round):
    pads = { left = 8, top = 8, right = 8, bottom = 8, under = 8 },   -- ... under: between the map and the rows under it
    title = 'Map',
    map_source = 'game',                      -- the map drawn: 'game' (ximap's own: the game's maps; no plugin needed), or 'plugin'
                                              -- (Ashita's Minimap plugin's, while it is loaded)
    game_map = true,                          -- where the plugin draws no map: the game's own (its map screen's) if you hold it, else the grid
    radius = 0,                               -- the map's corners (interface units; half its size: a circle, or a pill)
    border = false, border_color = 'E8DCC0', border_width = 1,
    vignette = 0,                             -- darker toward the map's edge (0..1)
    turn = '',                                -- 'north', 'me' (the plugin turns it), 'camera'; '': as the plugin is set
    buttons = true,                           -- the zoom buttons under the map
    window_opacity = 1,                       -- the window's own (background, frame, title): 0 none, apart from the rest
    show_motion = 'game',                     -- with the game's Window Effect on, how it opens and closes: 'game' (as the game's
                                              -- windows), 'fade' (in and out; replacing the compass, as much as it shows),
                                              -- 'instant'. With Window Effect off: at once
    replace_compass = false,                  -- the map's window in the game's compass's place, instead of it (overrides)
    label_time = true,                        -- the game's day and time (under its compass) in the window
    label_place = true,                       -- ... and where you are ("(K-7)")
    label_moon = false,                       -- ... and the moon's phase
    zone_name = false,                        -- the zone's name above the map, in the window
    zone_pad = -1,                            -- ... the room above it and below it (-1: the window's padding)
    zone_wrap = false,                        -- ... wrapped at its spaces (or after a dash) when too long, else cut
    label_weather = true,                     -- the weather's icon (as the game's compass shows it), left of the zone's name
    dot_size = 1,                             -- the map's dots (1: the plugin's size)
    dot_outline = 0,                          -- ... a dark outline round each (on: above 0; it was a width before 0.26.7)
    arrow_size = 1,                           -- my arrow (1: the plugin's size)
    game_dots = true,                         -- the dots as the game's map screen draws them: its red, green and blue orbs
    trust_dots = true,                        -- the party's dots shown (players and trusts, and the alliance's: ximap's own kind)
    trust_color = 'B4F0F0',                   -- ... their colour (RRGGBB): the pale blue of party members' names
    player_arrow = 'plugin',                  -- my arrow: the 'plugin''s, or the 'game''s map screen's (a red orb, an arrow)
    shift_drag = false,                       -- the map moved by Shift + drag, the settings window closed
    big_opacity = 0.85,                       -- the big map (/xm big, or its key): how see-through
    big_zoom = {},                           -- ... its zoom in each zone, apart from the small map's
    big_grid = true,                          -- ... the map's squares (A-O, 1-15) in a band round it
    big_grid_nomap = true,                    -- ... and round the grid where you lack the zone's map (its squares)
    big_turn = 'north',                       -- ... 'north' up, or turned with the 'camera'
    big_band = 'parchment',                   -- ... the squares band's look: 'parchment' (the map's) or 'dark' (the game's windows')
    big_band_border = true,                   -- ... a border round the band and at each square
    big_vignette = 0,                         -- ... its vignette (0..1)
    big_dot_size = 1,                         -- ... its dots, their outline, its arrow (as the small map's)
    big_dot_outline = 1,
    big_arrow_size = 1,
    big_bind = true,                          -- ... opened and closed by a key or a controller button
    big_key = 0,                              -- ... that key (a virtual-key code; 0: none)
    big_pad = 4,                              -- ... or that button (XInput's; 4: Start, the game's log-out; -1: none)
    text_size = 1,                            -- the window's text (time, place, zone, tracked name): 1 the game's own size
    compass = true,                           -- the compass's N E S W on the map's edge
    compass_north = false,                    -- ... only its N
    compass_size = 1,                         -- their size (1: the compass's own)
    track_size = 1,                           -- the tracked target's marker's size (1: the compass's own)
    track_distance = true,                    -- the distance to it beside its name (ximap's own: live while near, else its track's)
    target_mark = true,                       -- the current target marked on the maps with the game's field cursor
    target_size = 1,                          -- ... its size (1: half the cursor the game shows over it)
    map_points = true,                        -- the game's map points (home points, survival guides, ...) on the maps
    points_opacity = 1,                       -- their icons' opacity (0..1)
    points_size = 1,                          -- their icons' size (1: a little smaller than the map screen's)
    big_points_size = 1,                      -- ... on the big map
    map_follow = true,                        -- the game's map screen: its marker for you kept where you are
    track_color = 0xc02080f0,                 -- the tracked target's marker (ARGB; 0x80 a channel's own): the compass's
    track_fit = {},                          -- per zone: how the world maps onto its map (learned as you move)
    zoom_step = 0.1,                          -- how much one press of a zoom button, or one turn of the wheel, zooms
    -- the dots: their colour (RRGGBB), opacity (0..1) and whether they are shown; ximap's own, so they work without the
    -- Minimap plugin (Windower has none). Taken once from the plugin's settings (dots_imported), and while the plugin is
    -- loaded sent to it, so that its map and ximap's agree
    dots = { monsters = { color = 'FF0000', alpha = 1, shown = true }, npcs = { color = '00FF00', alpha = 1, shown = true },
              players = { color = '0000FF', alpha = 1, shown = true } },
    dots_imported = false,
    click = '',                               -- a press's sound until the game has played its own click (a WAV here)
    hover = '',                               -- the sound when the mouse comes onto one
    sound_gain = 1,                           -- the buttons' sounds, of the game's sound-effect volume (0..1)
    sound_vol = 1,                            -- the game's volume on its click, last seen (hundredths of a dB; 1: not seen)
    x = -1, y = -1,                           -- where the map is (interface units); -1: where the plugin has it
    opacity = { map = 1, arrow = 1, monsters = 1, npcs = 1, players = 1 },
    show_when = { moving = true, during_events = false, in_combat = false, any_menu_open = false, window_open = false,
        command_menu_open = false, main_menu_open = false, map_open = false, auction_open = false, chat_expanded = false },
    default_zoom = 1,
    zoom = {},
    imported = false,                         -- minimapcontrol's settings read once
};

-- every setting by its name (nested ones dotted: opacity.map, show_when.moving, dots.monsters.color), from the defaults:
-- what /xm set, get, list and reset take, the settings window or not (Windower has none). Not the ones kept for you
-- (the zones' zooms and fits: /xm zoom; what was imported, the sounds' files, the volume seen)
local KEEP = { zoom = true, big_zoom = true, track_fit = true, imported = true, dots_imported = true, click = true, hover = true, sound_vol = true };
-- those that take one of a few words
local CHOICES = { map_source = { 'game', 'plugin' }, turn = { 'north', 'me', 'camera' }, show_motion = { 'game', 'fade', 'instant' }, player_arrow = { 'plugin', 'game' },
                  big_turn = { 'north', 'camera' }, big_band = { 'parchment', 'dark' } };
-- each number's range (as the settings window's sliders and the commands take it), and whole numbers only (int);
-- 'opacity.*': any name under opacity. Every number setting has one (tests/test_addon.lua checks)
local RANGES = {
    size = { 40, 260, int = true }, height = { 40, 260, int = true }, pad = { 0, 40, int = true }, ['pads.*'] = { 0, 40, int = true },
    radius = { 0, 130, int = true }, border_width = { 0.25, 4 }, vignette = { 0, 1 }, window_opacity = { 0, 1 },
    dot_size = { 0.5, 3 }, dot_outline = { 0, 1 }, arrow_size = { 0.5, 3 }, text_size = { 0.4, 2 },
    compass_size = { 0.5, 3 }, track_size = { 0.5, 3 }, target_size = { 0.5, 3 }, points_opacity = { 0, 1 }, points_size = { 0.5, 3 },
    big_opacity = { 0.1, 1 }, big_vignette = { 0, 1 }, big_dot_size = { 0.25, 3 }, big_dot_outline = { 0, 1 },
    big_arrow_size = { 0.25, 3 }, big_points_size = { 0.5, 3 }, big_key = { 0, 255, int = true }, big_pad = { -1, 15, int = true },
    track_color = { 0, 4294967295, int = true }, zoom_step = { 0.01, 1 }, sound_gain = { 0, 1 }, default_zoom = { 0.1, 6 },
    zone_pad = { -1, 40, int = true }, x = { -1, 4000, int = true }, y = { -1, 4000, int = true }, ['opacity.*'] = { 0, 1 },
    ['dots.*'] = { 0, 1 },                       -- (the dots' opacities: dots.monsters.alpha, ...)
};
local function range_of(name) return RANGES[name] or RANGES[(name:match('^([^%.]+)%.') or '') .. '.*']; end
local function setting_names()
    local out = {};
    local function walk(t, pre)
        for k, v in pairs(t) do
            local name = pre .. k;
            if (pre == '' and KEEP[k]) then
            elseif (type(v) == 'table') then walk(v, name .. '.');
            else out[#out + 1] = name; end
        end
    end
    walk(defaults, '');
    table.sort(out);
    return out;
end
-- a setting's table and key by its name, and its default (nil: no such setting)
local function setting_at(name, t, d)
    local parts = {};
    for p in name:gmatch('[^%.]+') do parts[#parts + 1] = p; end
    if (#parts == 0 or KEEP[parts[1]]) then return nil; end
    for i = 1, #parts - 1 do
        d = type(d) == 'table' and d[parts[i]] or nil; t = type(t) == 'table' and t[parts[i]] or nil;
        if (type(d) ~= 'table' or type(t) ~= 'table') then return nil; end
    end
    local k = parts[#parts];
    if (type(d) ~= 'table' or d[k] == nil or type(d[k]) == 'table') then return nil; end
    return t, k, d[k];
end
local function shown(v) if (type(v) == 'boolean') then return v and 'on' or 'off'; end return tostring(v); end

local s = nil;
local lib = nil;
local H = nil;                                   -- (the loader: app.init)
local plugin, ui, update, report = nil, nil, nil, nil;   -- (its Minimap plugin, settings window, update check, report)
local dir = nil;                                 -- (the addon's folder)
local zone = nil;
local B = {};                                    -- (the DLL's buffers, made at load)
local overlays_sent, overlays_at = nil, nil;     -- (the overlays the DLL was told, and when they were looked at)
-- the Minimap plugin's map drawn: only when chosen (map_source plugin) and loaded; else ximap's own, the plugin unused
local function use_plugin() return s ~= nil and s.map_source == 'plugin' and plugin ~= nil and plugin.loaded(); end
-- the moon's phase from the time: how full (0..100) and waxing; Vana'diel time 25 times Earth's from 2002-01-01
-- 00:00 JST (Vana'diel year 886), the moon a cycle of 84 Vana'diel days, full at its start
local function moon_phase()
    local m = math.floor((os.time() - 1009810800) * 25 / 60) + 886 * 518400;   -- (Vana'diel minutes)
    local d = (math.floor(m / 1440) + 26) % 84;
    if (d >= 42) then return math.floor(100 * (d - 42) / 42 + 0.5), true; end
    return math.floor(100 * (1 - d / 42) + 0.5), false;
end
local zone_sent = nil;                           -- (the zone's name as last sent to the DLL)
-- the zone's name (Ashita's resources), or ''
local zone_text_of, zone_text_is = nil, '';      -- (the last one looked up)
local function zone_text(id)
    if (id == nil or id == 0) then return ''; end
    if (id == zone_text_of) then return zone_text_is; end
    local n = game.zone_name(id);
    zone_text_of, zone_text_is = id, type(n) == 'string' and n or '';
    return zone_text_is;
end
local st = { cw = 0, ch = 0, bw = 0, bh = 0, found = 0, map = false, frames = 0 };
local sent = { scale = nil, x = nil, y = nil };   -- what the plugin was last told

local points_told = false;                       -- (said once a session: the map points kept)
-- the current target's kind, as the dots' (0 monster, 1 NPC, 2 player; -1 none)
local KIND_NUM = { monster = 0, npc = 1, player = 2 };
local function target_kind()
    local idx = game.target();
    return idx ~= nil and KIND_NUM[game.kind(idx) or ''] or -1;
end
local function say(m) H.say(m); end
local function warn(m) H.warn(m); end
local function save() H.save(); end

-- older versions' and builds' DLLs in the addon's folder (ximap-0.30.14.dll, ximap-0.30.14.1-windower.dll), removed (those not loaded: a loaded one is pinned until the game closes)
local function remove_old_dlls()
    for _, name in ipairs(H.dlls()) do
        local v = name:match('^ximap%-(%d+%.%d+%.%d+[%.%d]*)%-?%a*%.dll$');
        if (v ~= nil and v ~= H.version) then os.remove(('%s\\%s'):format(dir, name)); end
    end
end
local function exists(p) local f = p and p ~= '' and io.open(p, 'rb'); if (f) then f:close(); return true; end return false; end

local function read_status()
    if (lib == nil) then return; end
    local o = B.status;
    lib.xm_status(o, 16);                       -- (it writes no more than the room it is given)
    st.map, st.cw, st.ch, st.bw, st.bh, st.type = use_plugin() and o[3] > o[1], o[5], o[6], o[11], o[12], o[13];
end
local function k() return (st.cw > 0 and st.bw > 0) and st.bw / st.cw or 3.8; end

-- 'RRGGBB' or 'AARRGGBB' as ARGB (opaque when no alpha is given), or nil
local function hex_color(h)
    h = tostring(h or ''):gsub('^#', '');
    if (not h:match('^%x+$') or (#h ~= 6 and #h ~= 8)) then return nil; end
    local v = tonumber(h, 16);
    return #h == 6 and v + 0xFF000000 or v;
end

local replace_snap;                              -- (below: the game's Window Effect is read there)
-- the dots' outline, on: the orbs' a ring round their edge (the DLL's); the plugin's own dots' (the orbs off) drawn
-- this much larger in black under them (canvas texels)
local OUTLINE = 0.6;
-- the big map (/xm big, or its key): a large square in the screen's middle over everything, see-through, no window,
-- its own zoom; the small map stays where it is. Open or not
local big = false;
-- where the small map goes (canvas texels): x, y, width, height (0: square)
local function layout_box()
    return s.x, s.y, s.size, s.square == false and (s.height or s.size) or 0;
end
-- the big map's square (canvas texels): x, y, size
local function big_box()
    local S = math.floor(math.min(st.cw, st.ch) * 0.7);
    return math.floor((st.cw - S) / 2), math.floor((st.ch - S) / 2), S;
end
-- the two maps' zooms in this zone, and the plugin's: the one of the two that shows the most while the big map is open
local sent_zoom = nil;
-- (shown: open, and not while the game's own map screen is)
local dot_kinds = nil;                         -- (the plugin's colours for monsters, NPCs, players: RGB)
local away = false;                              -- (between zones or logging in, the compass not there yet: neither map)
local function big_shown() return big and not away and not control.map_open(); end
-- no map from the plugin (its "hide unknown maps" on, it draws nothing in a zone whose map you have not found; or the
-- zone has none): after half a second of none, the DLL draws an empty map in its place, so that the window stays (and,
-- replacing the compass, the only compass there is). The dots the plugin would draw are found here (the entities the
-- game has drawn, of the kinds the plugin shows) and drawn on it; a target is tracked on it at once, its map known
-- exactly. Not for a while after zoning (no map while the zone loads)
local EMPTY_CELL = 20;                           -- (the empty map's square, yalms: the DLL's EMP_CELL; u = x / it, v = -y / it)
local nomap_since, zoned_at = nil, -10;
local ed_at = -1;                                -- (B.ed_uv, B.ed_kind: the dots for the DLL)
-- (the entities drawn, found a slice of the game's 2304 at a time, all of them every ED_SWEEP seconds whatever the frame
-- rate: looking at all of them twenty times a second cost the addon some 100 us a frame on the test server (1.3 ms at
-- worst), 96 a frame still 64 us at 120 frames a second; those found are looked at again each time the dots are sent,
-- and dropped once no longer drawn. Not those with no name (or "none"): the zone's hidden helpers (the Mog Garden's
-- list has 54 of 161, its map was thick with their dots))
local ed_known, ed_cursor, ed_t, ED_SWEEP = {}, 0, nil, 0.75;
local function named(i)
    local n = game.name(i);
    return type(n) == 'string' and n ~= '' and n ~= 'none';
end
local function empty_find(me)
    local now = os.clock();
    local n = math.max(1, math.min(2304, math.floor(2304 * math.min(now - (ed_t or now), 0.1) / ED_SWEEP + 0.5)));
    ed_t = now;
    for i = ed_cursor, math.min(ed_cursor + n, 2304) - 1 do
        if (i ~= me and game.drawn(i) and named(i)) then ed_known[i] = true; end
    end
    ed_cursor = ed_cursor + n; if (ed_cursor >= 2304) then ed_cursor = 0; end
end
-- (none in the Mog House or the Mog Garden: the game's compass there has no dots, and the garden's plants and furrows are
-- named entities, so its map was thick with green dots; the maintainer's capture 20261208_093144)
local MOG_GARDEN = 280;
local function no_dots() return track.mog or zone == MOG_GARDEN; end
-- the party: its members and the alliance's (trusts and players alike), here in my zone; the plugin draws them as NPCs
-- (trusts) or players, ximap in a colour of their own (the game's map screen draws none of them: only me). Their places
-- sent as map points (the tracking's mapping) each frame: a plugin's dot where one stands is theirs. (The settings and
-- the DLL call them trusts: the kind began as theirs)
local trust_set = {};                            -- (B.trust_uv: their places for the DLL)
local function trusts_update()
    trust_set = {};
    local n = 0;
    local here = game.zone();
    local trust_uv = B.trust_uv;
    for i = 1, 17 do
        local m = game.party(i);
        local idx = (m ~= nil and m.active and m.zone == here and not no_dots()) and m.index or 0;
        if (idx ~= nil and idx > 0 and idx < 2304) then
            trust_set[idx] = true;
            local x, y = game.pos(idx);
            local u, v = track.map_uv(x, y);
            if (u ~= nil) then trust_uv[2 * n], trust_uv[2 * n + 1] = u, v; n = n + 1; end
        end
    end
    local rgb = hex_color(s.trust_color) or 0xFFB4F0F0;
    lib.xm_trusts(s.trust_dots ~= false and 1 or 0, bit.band(rgb, 0xffffff), (s.opacity and s.opacity.trusts) or 1, n, trust_uv);
end
local function empty_dots()
    if (no_dots()) then
        if (ed_at ~= -2) then ed_known, ed_at = {}, -2; lib.xm_empty_dots(0, B.ed_uv, B.ed_kind, 0, 0, 0); end
        return;
    end
    if (ed_at == -2) then ed_at = -1; end
    empty_find(game.me());
    if (os.clock() - ed_at < 0.05) then return; end   -- (twenty times a second: the dots stay on the map between)
    ed_at = os.clock();
    local o = s.opacity or {};
    local function kind_a(sec, op)                -- (as the plugin: not shown, or its colour's alpha times the opacity set)
        local e = s.dots[sec];
        if (e == nil or e.shown == false) then return 0; end
        return (e.alpha or 1) * (op or 1);
    end
    local n = 0;
    local me, ed_uv, ed_kind, f = game.me(), B.ed_uv, B.ed_kind, track.exact;
    for i in pairs(ed_known) do
        local x, y = nil, nil;
        if (i ~= me and game.drawn(i)) then x, y = game.pos(i); end
        if (x == nil) then ed_known[i] = nil;
        elseif (n < 512) then
            ed_uv[2 * n], ed_uv[2 * n + 1] = f.a * x + f.b, f.c * y + f.d;
            ed_kind[n] = trust_set[i] and 3 or KIND_NUM[game.kind(i) or 'npc'] or 1;
            n = n + 1;
        end
    end
    lib.xm_empty_dots(n, ed_uv, ed_kind, kind_a('monsters', o.monsters), kind_a('npcs', o.npcs), kind_a('players', o.players));
end
-- logged out: the title screen, the character list, the character creator. The zone left, the plugin's "no map" and (there)
-- no compass looked like a zone without a map, and its empty window stayed up. (Between zones the status is not 0.)
-- arriving in a zone (or logging in): no map till the game's compass is there (keeping the compass, the map came a second or two
-- before it, over the zone still loading, and empty for a second of that, before the plugin had its map), or half a minute if
-- it never comes. 'leaving' from the old zone's last packet, 'in' from the new one's first; the compass still drawn while
-- leaving does not count
local trip, trip_at = nil, 0;
local function arriving()
    if (trip == 'in' and (lib.xm_compass_seen() > 0.5 or os.clock() - trip_at > 30)) then trip = nil; end
    if (trip == 'leaving' and os.clock() - trip_at > 60) then trip = nil; end   -- (a zone change that never came)
    return trip ~= nil;
end
local function login_status() return game.login(); end
local is_out, loading = false, false;            -- (looked at as each scene begins, and in present)
local function logged_out() return is_out; end
local function look_login() local ok, n = pcall(login_status); if (ok and n == 0 and not is_out) then lib.xm_zoning(0); end is_out = ok and n == 0; loading = ok and n == 1; lib.xm_black((is_out or loading) and 1 or 0); end
-- (B.gm: the game's map's answers from the DLL)
local GRID_FIT = { a = 1 / EMPTY_CELL, b = 0, c = -1 / EMPTY_CELL, d = 0 };   -- (the grid's: u = x / it, v = -y / it)
-- in a zone whose map you lack (or whose picture could not be read): the grid the game's map's own squares, from its
-- record, so the squares are the ones the game names (A-O, 1-15): in squares, a line at each (a 512-texel map's 32
-- texels, its lines half a texel past them, as the band draws the map's)
local SQUARES = { a = 0, b = 0, c = 0, d = 0 };
local function has_key(id) return game.key_item(id) == true; end
-- my facing, steadied: the game's own value jumps for a single frame as you start turning the other way (100 to 170
-- degrees, back the next frame: logged on the test server, 4 times in 700 frames of turning left and right), and the arrow
-- flipped with it. A jump of more than about 70 degrees is shown only once the next frame agrees (a real about-face
-- shows a frame late)
local JUMP = 1.2;
local function angle_diff(a, b) return (a - b + math.pi) % (2 * math.pi) - math.pi; end
local function steady_heading(st_, h)
    if (st_.shown == nil or math.abs(angle_diff(h, st_.shown)) <= JUMP) then st_.shown, st_.pending = h, nil; return h; end
    if (st_.pending ~= nil and math.abs(angle_diff(h, st_.pending)) <= JUMP) then st_.shown, st_.pending = h, nil; return h; end
    st_.pending = h;
    return st_.shown;
end
local heading_st = {};
local LOAD_WAIT = 3;                             -- (seconds the window waits for the game's map's picture, then the grid)
local function empty_update()
    local here = s.on and not logged_out() and not arriving() and not st.map and (zone or 0) ~= 0;
    local want = here and os.clock() - zoned_at > 3;
    if (not want) then nomap_since = nil; else nomap_since = nomap_since or os.clock(); end
    st.empty = want and os.clock() - nomap_since > 0.5;
    -- (the game's own map, if it has one here and you hold it: its fit; else the grid's. Asked as soon as you are in the
    -- zone, before the window shows (the picture read meanwhile); used once it shows. While this zone's picture is
    -- being made: another floor's of it, kept, or no window yet (not the grid), for LOAD_WAIT seconds at most)
    -- (not in the Mog House: it keeps its town's zone, so the town's map came up there; the grid, as the game's compass
    -- shows there with no map of its own: 0.26.19)
    local g = here and s.game_map ~= false and not track.mog and gamemap.update(lib, B.gm, st.ffxi, has_key) or nil;
    if (not here or s.game_map == false or track.mog) then gamemap.cur, gamemap.state, gamemap.failed, gamemap.map_now = nil, 'none', nil, nil; end
    track.points_map = gamemap.map_now;           -- (the map points shown: that map's, as the game's map screen shows them)
    if (st.empty and g == nil and gamemap.state == 'loading' and os.clock() - (gamemap.loading_since or 0) < LOAD_WAIT) then st.empty = false; end
    if (not st.empty) then g = nil; end
    if (g ~= nil) then lib.xm_gm(1, g.u, g.v, g.k, g.file); else lib.xm_gm(0, 0, 0, 0, 0); end
    local r = st.empty and g == nil and here and s.game_map ~= false and not track.mog and gamemap.grid or nil;
    if (r ~= nil) then
        SQUARES.a, SQUARES.b, SQUARES.c, SQUARES.d = 16 * r.a, 16 * r.b - 16.5 / 32, 16 * r.c, 16 * r.d - 16.5 / 32;
        lib.xm_empty_fit(1, SQUARES.a, SQUARES.b, SQUARES.c, SQUARES.d);
    else lib.xm_empty_fit(0, 0, 0, 0, 0); end
    track.exact = g and g.fit or st.empty and (r and SQUARES or GRID_FIT) or nil;
    if (st.empty) then empty_dots(); end
    local x, y, h = 0, 0, 0;
    if (st.empty) then                           -- (me on it: my place and facing)
        local me = game.me();
        if (me ~= nil) then x, y = game.pos(me); h = game.heading(me); if (h ~= nil) then h = steady_heading(heading_st, h); end end
    end
    lib.xm_empty(st.empty and 1 or 0, x or 0, y or 0, h or 0, s.turn == 'me' and 1 or 0);
    lib.xm_empty_alpha((s.opacity and s.opacity.map) or 1, (s.opacity and s.opacity.arrow) or 1);   -- (the map opacity: the plugin applies it to its map, ximap to its own)
end
local function zooms()
    local zs = tonumber(zone and s.zoom[tostring(zone)]) or tonumber(s.default_zoom) or 1;
    local zb = tonumber(zone and s.big_zoom[tostring(zone)]) or zs / 2;
    return zs, zb, big_shown() and math.min(zs, zb) or zs;
end
local function sync_zoom()
    local zs, zb, zp = zooms();
    if (use_plugin() and (sent_zoom == nil or math.abs(sent_zoom - zp) > 0.004)) then plugin.command(('/minimap zoom %.2f'):format(zp)); sent_zoom = zp; end
    lib.xm_view_zoom(zp / zs); lib.xm_zooms(zs, zb, zp);
    if (big_shown() and st.cw > 0) then
        local bx, by, bs = big_box();
        lib.xm_big(1, bx, by, bs, zp / zb, s.big_opacity or 0.85, 0); lib.xm_big_grid((s.big_grid ~= false and 1 or 0) + (s.big_grid_nomap ~= false and 2 or 0)); lib.xm_big_turn(s.big_turn == 'camera' and 1 or 0);
        lib.xm_big_style(s.big_band == 'dark' and 0 or 1, s.big_band_border ~= false and 1 or 0, s.big_vignette or 0);
        lib.xm_big_marks(s.big_dot_size or 1, (s.big_dot_outline or 0) > 0 and OUTLINE or 0, s.big_arrow_size or 1);
        lib.xm_big_points(s.big_points_size or 1);
    else lib.xm_big(0, 0, 0, 0, 1, 1, 0); end
end
local function apply_config(alpha)
    if (lib == nil) then return; end
    lib.xm_config(s.on and 1 or 0, s.pad, alpha, s.title);
    lib.xm_replace(s.replace_compass and 1 or 0, replace_snap() and 1 or 0);
    lib.xm_window_alpha(s.window_opacity or 1);
    local bx, by, bw, bh = layout_box();
    lib.xm_layout(bx >= 0 and bx or 0, by >= 0 and by or 0, (bx >= 0 and by >= 0) and bw or 0);
    lib.xm_layout_height(bh);
    local pd = s.pads or {};                     -- (each side's own, while "each side" is on; else the padding's)
    local function pv(k) return (s.pads_own and tonumber(pd[k])) or -1; end
    lib.xm_pads(pv('left'), pv('top'), pv('right'), pv('bottom'), pv('under'));
    local bc = s.border and hex_color(s.border_color) or 0;
    lib.xm_style(s.radius, bc or 0, s.border_width, s.vignette);
    lib.xm_turn(s.turn == 'camera' and 1 or 0);
end

-- the small map's scale for the plugin and its place (screen pixels), as set (not the compass's place); the plugin
-- told the larger side: its square then covers all a rectangle shows
local function small_place()
    local kk = k();
    local bx, by, bw, bh = layout_box();
    return math.max(bw, bh) * kk / plugin.MASK, math.floor(bx * kk + 0.5), math.floor(by * kk + 0.5);
end
-- the plugin told where the map is and how large (in screen pixels), when that changed
local function place()
    if (st.cw == 0) then return; end
    if (not use_plugin()) then                  -- (ximap's own map, the game's; first run: the top left)
        if (s.x < 0 or s.y < 0) then local kk = k(); s.x, s.y = math.floor(25 / kk + 0.5), math.floor(25 / kk + 0.5); save(); end
        return;
    end
    if (s.turn == '') then                      -- first run: as the plugin was set
        local t = plugin.read_ini();
        s.turn = (t and t.main and tonumber(t.main.rotate_map) == 1) and 'me' or 'north'; save();
    end
    local rot = s.turn == 'me' and 1 or 0;
    if (sent.rot ~= rot) then plugin.command(('/minimap rotatemap %d'):format(rot)); sent.rot = rot; end
    local kk = k();
    if (s.x < 0 or s.y < 0) then                -- first run: keep the map where the plugin has it
        local t = plugin.read_ini();
        local px, py = t and t.main and tonumber(t.main.x) or 25, t and t.main and tonumber(t.main.y) or 25;
        s.x, s.y = math.floor(px / kk + 0.5), math.floor(py / kk + 0.5);
        save();
    end
    local scale, px, py = small_place();
    if (s.replace_compass) then                 -- (where the DLL put it, in the compass's place)
        local o = B.placed; lib.xm_placed(o, 4);
        if (o[2] > 0) then px, py = math.floor(o[0] * kk + 0.5), math.floor(o[1] * kk + 0.5); end
    end
    if (big_shown()) then                       -- (the big map open: the plugin draws at its size and place, so the big map
        local gx, gy, gs = big_box();           -- is not the small one enlarged, nor its dots' places)
        scale = math.max(scale, gs * kk / plugin.MASK);
        px, py = math.floor(gx * kk + 0.5), math.floor(gy * kk + 0.5);
    end
    if (sent.scale == nil or math.abs(sent.scale - scale) > 1e-4) then
        plugin.command(('/minimap scale %.4f %.4f'):format(scale, scale)); sent.scale = scale;
    end
    if (sent.x ~= px or sent.y ~= py) then
        plugin.command(('/minimap pos %d %d'):format(px, py)); sent.x, sent.y = px, py;
    end
end

-- the game's own options (its Config menu), read through its function for them (as Ashita's config addon does):
-- 164 is Windows > Shared > Window Effect (0 on, the game's default; 1 off)
local function game_config(id)                  -- (the DLL calls the game's function: dll/gameconfig.h)
    if (lib == nil) then return nil; end
    local v = lib.xm_game_config(id);
    return v >= 0 and v or nil;
end
-- (the Window Effect's length: the DLL finds the game's and reads it; 0 with the option off)
local function window_effect_off() return game_config(164) == 1 or (lib ~= nil and lib.xm_effect_length() == 0); end

-- how the window opens and closes: 'game' (as the game's windows, in the DLL), 'fade' or 'instant'; with the game's
-- Window Effect off, or no window to see (its opacity 0), at once
local function motion()
    if (window_effect_off()) then return 'instant'; end
    local m = s.show_motion or 'game';
    if (m == 'game' and (s.window_opacity or 1) <= 0.004) then return 'instant'; end
    return m;
end
-- (replacing the compass: at once or with the Window Effect, the DLL decides in the same frame as the compass)
replace_snap = function () return motion() ~= 'fade'; end

-- the game's sound on (its configuration's 0007, as the game started)
local function game_sound() return H.game_sound(); end

local hidden = {};                               -- (the last time it went: since, why, how long, when it came back)
-- a number as the status writes it: to its places, no trailing zeros (2, 1.5, 0.0625)
local function num(x, places)
    local t = ('%.' .. (places or 1) .. 'f'):format(x);
    return t:find('.', 1, true) and (t:gsub('0+$', ''):gsub('%.$', '')) or t;
end
-- (the DLL's profile read: [5] to [7], the game's map's pictures made into textures since loaded, each over a few frames:
-- the longest of those frames, and the last picture's longest; [8] to [10] the longest frame's parts)
local function uploads(out, o)
    if (o[5] <= 0) then out[#out + 1] = 'map textures: none made yet'; return; end
    out[#out + 1] = ('map textures: %d made since loaded, longest frame %s ms, last %s ms'):format(o[5], num(o[6] / 1000), num(o[7] / 1000));
    out[#out + 1] = ('longest frame: making the texture %s ms, copying %s ms, swapping it in %s ms'):format(num(o[8] / 1000), num(o[9] / 1000), num(o[10] / 1000));
end
-- what /xm status says after its build line: at most 5 short lines a player needs (on or off, the map here, what isn't
-- working and why), one fact a line; a hint only when something is off or wrong
local function short_lines(out)
    if (not s.on) then
        out[#out + 1] = ('Off. Type %s on to switch it on.'):format(H.cmd);
        if (use_plugin()) then out[#out + 1] = "Map: the Minimap plugin's."; end   -- (off, the plugin draws its map itself)
        return;
    end
    local g, f = gamemap.cur, gamemap.failed;
    -- (where the plugin draws none, ximap draws the game's own map, or the grid, as without the plugin)
    out[#out + 1] = st.map and "Map: the Minimap plugin's."
        or (st.empty and g ~= nil) and "Map: the game's own."
        or gamemap.state == 'loading' and 'Map: being read.'
        or not st.empty and (use_plugin() and 'Map: none from the Minimap plugin yet. It may be hidden, loading or off.' or 'Map: not shown here yet.')
        or s.game_map == false and ("Map: a grid. The game's map is off. Type %s gamemap on to switch it on."):format(H.cmd)
        or (f ~= nil and f.why == -2) and "Map: a grid for now. The game's map couldn't be read. Retried every 10 s."
        or f ~= nil and "Map: a grid. This zone's map is a picture ximap can't read."
        or "Map: a grid. You don't have this zone's map, or it has none.";
    if (st.dat ~= 0xffffffff or bit.band(st.sheets or 0, 0xfff) ~= 0xfff) then
        out[#out + 1] = "Window: not drawn. Some of its pieces couldn't be read from the game's files.";
    end
    if (hidden.since ~= nil) then out[#out + 1] = ('Hidden: %s.'):format(hidden.short or 'by its rules'); end
    if (not game_sound()) then out[#out + 1] = "Button sounds: off. The game's sound is off in its config."; end
end
-- the status: the build line and the short lines; all (/xm status all, and the report): then every line for a diagnosis,
-- each a lowercase "label: values" (the map upload timings, fresh hooks, the frame orders, the Window Effect)
local function status_lines(all)
    local out = {};
    if (lib == nil) then return { 'Not running. The message from when it loaded says why.', all and st.failed or nil }; end
    -- (the build running, and since when: a screenshot or video checked against a change is of the build that has it)
    out[#out + 1] = ('%s, loaded at %s.'):format(H.version, st.loaded_at or '?');
    short_lines(out);
    if (not all) then return out; end
    if (not use_plugin()) then
        out[#out + 1] = plugin.loaded() and "map source: the game's own maps you hold, the Minimap plugin loaded but not used"
            or "map source: the game's own maps you hold";
    end
    if (st.dat ~= 0xffffffff or bit.band(st.sheets or 0, 0xfff) ~= 0xfff) then   -- (the window's sheets; the points' icons are extra)
        -- (the short line above says the window isn't drawn; the game's folder last: the report cuts a path to its last part, or <path>)
        out[#out + 1] = ('window pieces: %08x, sheets %x, from %s\\ROM'):format(st.dat or 0, st.sheets or 0, st.ffxi or '?');
    end
    out[#out + 1] = st.map and ("map: in the game's interface, %dx%d interface units, %d x %d on screen"):format(st.cw, st.ch, st.bw, st.bh)
        or st.empty and not use_plugin() and "map: ximap's own, the game's where you hold it, else a grid"
        or st.empty and "map: none from the plugin here, an empty map instead (this zone's map not found, or none)"
        or 'map: none drawn by the plugin yet (hidden, loading, or the plugin is off)';
    if (st.map) then out[#out + 1] = ("plugin's map: %s of its picture across at zoom 1"):format(num(lib.xm_zoom_c(), 4)); end
    local g = gamemap.cur;
    if (st.empty and g ~= nil) then
        out[#out + 1] = ("game's map: zone %d, map %d, scale %d, offsets %d, %d, file %d"):format(g.zone, g.map, g.scale, g.offx, g.offy, g.file);
        out[#out + 1] = ('you: at %d, %d, square %s'):format(g.px, g.py, gamemap.square(g.px, g.py) or '?');
    elseif (st.empty) then
        local f = gamemap.failed;
        out[#out + 1] = s.game_map == false and "game's map: off"
            or (f ~= nil and f.why == -2) and ("game's map: file %d unread now (locked, or no memory for it), the grid instead, tried every 10 s"):format(f.file)
            or f ~= nil and ("game's map: file %d not a picture ximap reads (or not there), the grid instead"):format(f.file)
            or "game's map: none here, or you don't hold it, the grid instead";
    end
    if (st.empty and gamemap.state == 'loading') then
        out[#out + 1] = ("game's map picture: being read, %s s"):format(num(os.clock() - (gamemap.loading_since or os.clock())));
    end
    if (B.prof ~= nil) then lib.xm_prof_read(B.prof, 11); uploads(out, B.prof); end
    local okf, fresh = pcall(function () return lib.xm_render_fresh(); end);
    if (okf and fresh ~= nil and fresh > 0) then
        out[#out + 1] = ('fresh hooks: %d drawing-thread calls needed one (one cut out of the chain, or frames not passed on)'):format(fresh);
    end
    out[#out + 1] = ("window type: %d, the one the game's windows use"):format(st.type or 1);
    local mn = control.menu_name() or '';          -- (the game's window in front, by its name: what a rule would follow)
    out[#out + 1] = ("game window in front: %s"):format(mn ~= '' and mn or 'none');
    -- (the game's two animations as learned from its draws: their frames in the order it shows them, a frame's time)
    for a, name in ipairs({ 'menu cursor', 'tracking arrow' }) do
        local o = B.anim;
        if (o ~= nil and lib.xm_anim_read ~= nil) then
            lib.xm_anim_read(a - 1, o, 26);
            local fr = {};
            for i = 0, o[0] - 1 do fr[#fr + 1] = ('%d,%d-%d,%d'):format(o[2 + i * 4], o[3 + i * 4], o[4 + i * 4], o[5 + i * 4]); end
            out[#out + 1] = ('%s: %d of its 6 frames seen, %s'):format(name, o[0], o[1] > 0 and ('%s ms a frame'):format(num(o[1], 0)) or 'frame time not learned yet');
            if (#fr > 0) then out[#out + 1] = ('%s frames, in the order shown: %s'):format(name, table.concat(fr, ' ')); end
        end
    end
    if (hidden.why ~= nil) then
        out[#out + 1] = hidden.since ~= nil and ('hidden now: %s s, by %s'):format(num(os.clock() - hidden.since), hidden.why)
            or ('last hidden: %d s ago, for %s s, by %s'):format(os.time() - (hidden.at or os.time()), num(hidden.long or 0), hidden.why);
    end
    local ei = B.effect; lib.xm_effect_info(ei, 10);
    local gp = B.gdip; lib.xm_gdip_stats(gp);
    out[#out + 1] = gp[0] ~= 0 and ("plugin's map building: faster, pixels set directly, %d so far, %d left to GDI+"):format(gp[1], gp[2])
        or "plugin's map building: the plugin's own (minimap.dll not loaded, or not as known)";
    local hv = B.xihdui; lib.xm_xh_version(hv, 24);
    out[#out + 1] = ei[5] == -1 and "xihdui's shared state: none, xihdui not loaded"
        or ("xihdui's shared state: %s%s"):format(H.str(hv) ~= '' and (H.str(hv) .. ', ') or '', ei[5] == 2 and ('live, timing the Window Effect, %d steps, %d a second, used'):format(ei[0], ei[6])
            or ei[5] == 1 and "live, the Window Effect the game's" or 'not live (off or unloaded)');
    if (ei[5] >= 0) then out[#out + 1] = ("xihdui's Window Effect: its length %d, the game's %d, its frame %d"):format(ei[8], ei[7], ei[9]); end
    out[#out + 1] = ('window effect: %d steps, %s'):format(ei[0],
        ei[1] == 1 and "xihdui's speed, by real time, 240 steps a second" or "the game's pace, 60 steps a second");
    out[#out + 1] = ("window effect code: its length %s, the opening's call %s%s"):format(
        ei[2] == 1 and 'found' or 'NOT found', ei[3] == 1 and 'found' or 'NOT found',
        ei[3] == 1 and (ei[4] == 1 and ', calling xihdui' or ei[4] == 0 and ', calling the game' or ei[4] == -2 and ', not a call' or '') or '');
    local rs = lib.xm_restacks();
    if (rs > 0) then out[#out + 1] = ('hooked in again: %d time%s, above an addon loaded after it (xihdui reloaded)'):format(rs, rs == 1 and '' or 's'); end
    out[#out + 1] = s.sound_vol <= 0 and ("button sounds: the game's sound-effect volume, %s dB"):format(num(s.sound_vol / 100))
        or "button sounds: quieter until the game plays its button click, then its sound-effect volume";
    if (not game_sound()) then out[#out + 1] = "game's sound: off in its config, so the buttons make none"; end
    local sl = B.sound; lib.xm_sound_last(sl, 7);
    out[#out + 1] = ('last button sound: result %d, device %08x, volume %s dB, status %x'):format(sl[0], sl[1], num(sl[2] / 100), sl[3]);
    out[#out + 1] = ("last button sound: focus %s, game in front %s, click %s"):format(
        sl[4] == 1 and 'global' or 'game only', sl[5] == 1 and 'yes' or 'no', sl[6] == 1 and "game's" or 'click.wav');
    local we = game_config(164);
    local how = ({ game = "opens and closes as the game's windows do", fade = 'fades in and out', instant = 'shows and hides at once' })[motion()];
    out[#out + 1] = we == nil and ("game's Window Effect: unread, taken as on, the map %s"):format(how)
        or ("game's Window Effect: %s, config 164 = %d, the map %s"):format(we == 1 and 'off' or 'on', we, how);
    return out;
end

-- the game's folder (its ROM folders, its sound effects), as the loader finds it
local function game_dir() return H.game_dir(); end
-- the buttons' sounds, made once on this PC: the hover is the game's se000001 at 48 kHz (as the game plays it for
-- its round buttons); the click is the game's own once it has played it (click.wav, if there is one, until then)
local function make_sounds()
    if (s.hover == '' and not exists(dir .. '\\hover.wav')) then
        local spw = game_dir() .. '\\sound\\win\\se\\se000\\se000001.spw';
        if (exists(spw) and lib.xm_make_wav(spw, dir .. '\\hover.wav', 48000) == 0) then s.hover = 'hover.wav'; save(); end
    elseif (s.hover == '' and exists(dir .. '\\hover.wav')) then s.hover = 'hover.wav'; save(); end
    if (s.click == '' and exists(dir .. '\\click.wav')) then s.click = 'click.wav'; save(); end
end

-- (xihdui's HD pictures of the map's orbs, markers and arrow, for drawing them on the screen, where it does not):
-- its pack, told to the DLL at load and every five seconds after (the DLL reads it again when it was rebuilt)
local hd_at = nil;
local function hd_pack()
    hd_at = os.clock();
    for _, p in ipairs(H.hd_packs()) do          -- (xihdui's pack where the loader keeps it)
        if (exists(p)) then lib.xm_hd_pack(p); return; end
    end
end

-- settings saved by older versions, brought up to date (at load, and when another character's are loaded)
local function migrate()
    -- (before 0.13 the window could be a circle: now the square's corners rounded all the way)
    if (s.shape ~= nil) then if (s.shape == 'circle') then s.radius = math.floor(s.size / 2); end s.shape = nil; save(); end
    -- (before 0.14.1 replacing the compass had its own choice: now the one for both)
    if (s.replace_motion ~= nil) then
        if (s.replace_motion == 'instant') then s.show_motion = 'instant'; elseif (s.replace_motion == 'animate') then s.show_motion = 'fade'; end
        s.replace_motion = nil; save();
    end
    if (s.buttons_above ~= nil) then s.buttons_above = nil; save(); end   -- (0.15: the buttons are always below the map)
    -- (before 0.29.3 the game's muted click (-100 dB, in the background) was kept as its volume: silent buttons)
    if ((tonumber(s.sound_vol) or 1) <= -5000) then s.sound_vol = 1; save(); end
    -- (before 0.16.2 the zooms brought from minimapcontrol were kept by number, and read by text: never found)
    local moved = false;
    for kk, v in pairs(s.zoom or {}) do
        if (type(kk) == 'number') then if (s.zoom[tostring(kk)] == nil) then s.zoom[tostring(kk)] = v; end s.zoom[kk] = nil; moved = true; end
    end
    if (moved) then save(); end
    -- (before 0.28 the dots' colours and the zoom step were the Minimap plugin's own, in its minimap.ini: taken once)
    if (not s.dots_imported) then
        local t = plugin.read_ini();
        if (t ~= nil) then
            for _, k in ipairs({ 'monsters', 'npcs', 'players' }) do
                local e, d = t['entity.' .. k], s.dots[k];
                if (e ~= nil) then
                    local r, g, b = tonumber(e.r), tonumber(e.g), tonumber(e.b);
                    if (r and g and b) then d.color = ('%02X%02X%02X'):format(r, g, b); end
                    if (tonumber(e.a)) then d.alpha = tonumber(e.a) / 255; end
                    if (tonumber(e.visible)) then d.shown = tonumber(e.visible) ~= 0; end
                end
            end
            if (t.main and tonumber(t.main.zoom_step)) then s.zoom_step = tonumber(t.main.zoom_step); end
        end
        s.dots_imported = true; save();
    end
end
-- the dots and the zoom step sent to the Minimap plugin while it is loaded, when they differ from what it was last sent
-- (its map and ximap's the same; the DLL tells its dots apart by their colours)
local plugin_sent, plugin_looked = nil, -10;
local function plugin_push()
    if (os.clock() - plugin_looked < 1) then return; end
    plugin_looked = os.clock();
    if (not use_plugin()) then plugin_sent = nil; return; end
    local d = s.dots;
    local sig = ('%s %s %s %s %s %s %s %s %s %s'):format(d.monsters.color, d.monsters.alpha, tostring(d.monsters.shown), d.npcs.color,
        d.npcs.alpha, tostring(d.npcs.shown), d.players.color, d.players.alpha, tostring(d.players.shown), s.zoom_step);
    if (sig == plugin_sent) then return; end
    plugin_sent = sig;
    for _, e in ipairs({ { 'monsters', 'cm', 'drawmonsters' }, { 'npcs', 'cn', 'drawnpcs' }, { 'players', 'cp', 'drawplayers' } }) do
        local k = d[e[1]];
        local c = tonumber(k.color, 16) or 0;
        plugin.command(('/minimap %s %d %d %d %d'):format(e[2], math.floor((k.alpha or 1) * 255 + 0.5), math.floor(c / 65536) % 256, math.floor(c / 256) % 256, c % 256));
        plugin.command(('/minimap %s %d'):format(e[3], k.shown ~= false and 1 or 0));
    end
    plugin.command(('/minimap zoomstep %.2f'):format(s.zoom_step or 0.1));
end

-- minimapcontrol's settings for this character, if it had any: once, the first time it is loaded for. quiet: not said
-- (at load: the load line says it, as load says one line); true when taken
local function import_once(quiet)
    if (s.imported) then return; end
    local me = game.party(0);
    local id = me and me.id or 0;
    if (id == 0) then return; end              -- (not logged in: the settings are not a character's yet)
    local path = H.minimapcontrol(me.name, id);   -- (Ashita's: its settings file; Windower has none)
    local m = path and control.import(path) or nil;
    if (m ~= nil) then
        for kk, v in pairs(m.show_when) do if (s.show_when[kk] ~= nil) then s.show_when[kk] = v; end end
        for kk, v in pairs(m.zoom) do s.zoom[tostring(kk)] = v; end   -- (its zones' numbers: kept as text, as read)
        if (m.default_zoom) then s.default_zoom = m.default_zoom; end
        for _, kk in ipairs({ 'map', 'arrow', 'monsters', 'npcs', 'players' }) do if (m.opacity[kk] ~= nil) then s.opacity[kk] = m.opacity[kk]; end end
        if (not quiet) then say("Took minimapcontrol's settings: when the map shows, and each zone's zoom."); end
    end
    s.imported = true; save();
    return m ~= nil;
end

-- in the Mog House or not, as the last zone-in packet said, kept in a file: loaded or reloaded there (an install), no packet
-- comes to say it. Kept with the character and the zone, and believed only for the same (logging in, a zone-in comes anyway)
local function mog_file() return H.config_dir .. '\\mog.txt'; end
local my_name = nil;                             -- (as last read: while zoning the game has none)
local function me_zone()
    local p = game.party(0);
    local nm = p and p.name;
    if (type(nm) ~= 'string' or nm == '') then local me = game.me(); nm = me and game.name(me) or nil; end
    if (type(nm) == 'string' and nm ~= '') then my_name = nm; end
    if (my_name ~= nil) then return my_name, tonumber(game.zone()) or 0; end
end
local function mog_keep(on, z)
    local nm = me_zone();
    local f = nm and io.open(mog_file(), 'w');
    if (f) then f:write(('%s %d %d\n'):format(nm, z or 0, on and 1 or 0)); f:close(); end
end
local function mog_kept()
    local nm, z = me_zone();
    local f = nm and io.open(mog_file(), 'r');
    if (not f) then return false; end
    local l = f:read('*l') or ''; f:close();
    local kn, kz, on = l:match('^(%S+) (%d+) (%d)');
    return kn == nm and tonumber(kz) == z and on == '1';
end

-- the loader's pieces (see xm_host_ashita.lua and Windower's xm_host_windower.lua for what each gives)
function app.init(host)
    H = host;
    plugin, ui, update, report = H.plugin, H.ui, H.update, H.report;
    dir = H.dir;
    H.on_settings = function (n) app.settings_changed(n); end   -- (another character's settings loaded)
end
-- the settings (another character's: again), brought up to date
function app.settings_changed(n)
    if (n == nil) then return; end
    s = n; migrate(); import_once(); sent = {}; control.resend();
end
function app.load()
    update.start('xirefined/ximap');
    s = H.settings_load(defaults);
    migrate();
    local took = import_once(true);
    remove_old_dlls();
    track.points_file = H.config_dir .. '\\mappoints.dat';   -- (the game's map points, as kept)
    track.mog = mog_kept();
    -- (nil, what to do about it (the file missing, or there and refused) and Windows' own words, for /xm status all)
    local l, why, detail = H.load_dll();
    if (l == nil) then st.failed = detail; warn(why); return; end
    local r = l.xm_install(H.device());
    if (r ~= 0) then warn(("Couldn't start (error %d). Type %s."):format(r, H.reload)); return; end
    lib = l;
    H.start(lib);                                -- (the game's memory read through it)
    B = { status = H.buf('d', 16), placed = H.buf('d', 4), effect = H.buf('d', 10), gdip = H.buf('d', 3), xihdui = H.buf('c', 24),
          sound = H.buf('d', 7), gm = H.buf('d', 13), ed_uv = H.buf('f', 1024), ed_kind = H.buf('i', 512), trust_uv = H.buf('f', 34),
          prof = H.buf('d', 11), sheets = H.buf('i', 1), anim = H.buf('d', 26) };
    -- the window's pieces, from the game's own files (read-only)
    st.ffxi = game_dir();
    local sh = B.sheets;
    st.dat = lib.xm_dat_load(st.ffxi, sh); st.sheets = sh[0];
    -- (the game's own map's pictures: the loader's overlays first (Ashita's Pivot: Remapster's), as the game reads them)
    overlays_sent = H.overlays(); overlays_at = os.clock();
    lib.xm_gm_overlays(overlays_sent);
    hd_pack();
    make_sounds();
    -- the game's sound-effect volume: read from its click as it plays it (and kept, for before it plays one)
    if (s.sound_vol <= 0) then lib.xm_sound_volume(s.sound_vol); end
    apply_config(1);
    trip, trip_at = 'in', os.clock() - 22;       -- (loaded while a zone is: the compass waited for here too, 8 seconds at most)
    zone = game.zone();                          -- (its zoom sent with the first frame)
    if (H.minimapcontrol_loaded()) then warn('minimapcontrol is loaded too, and both hide and show the map. Type /addon unload minimapcontrol.'); end
    st.loaded_at = os.date('%H:%M');
    -- (one line: the build and where the settings are (Windower: the commands); switched off, how to switch it on;
    -- minimapcontrol's settings taken just now, that too)
    say((s.on and ('%s on. %s for %s.'):format(H.version, H.no_window and (H.cmd .. ' help') or H.cmd, H.no_window and 'commands' or 'settings')
        or ('%s, switched off. %s on to switch it on.'):format(H.version, H.cmd)) .. (took and " Took minimapcontrol's settings." or ''));
end

function app.unload()
    track.unload(); ui.flush();               -- (a setting being changed, saved)
    if (lib == nil) then return; end
    local r = H.uninstall(lib);
    if (r == 0) then
        say('Unloaded. A small part stays, doing nothing, until the addon loaded after ximap unloads or ximap loads again.');
    elseif (r == 2) then
        warn("Couldn't unload fully: the map stays, as last drawn, until ximap loads again or the game restarts.");
    end

    lib = nil;
    -- the plugin's own opacities back (ximap may have faded it out), and its map the small map's: where it was put
    -- (replacing the compass, ximap had moved it there), its size and its zoom (the big map open, the plugin drew at
    -- the big map's)
    local o = s.opacity;
    control.plugin_opacities(o.map, 0, o.arrow, o.monsters, o.npcs, o.players);
    if (s.x >= 0 and s.y >= 0 and st.cw > 0 and use_plugin()) then
        local scale, px, py = small_place();
        if (sent.scale == nil or math.abs(sent.scale - scale) > 1e-4) then plugin.command(('/minimap scale %.4f %.4f'):format(scale, scale)); end
        if (sent.x ~= px or sent.y ~= py) then plugin.command(('/minimap pos %d %d'):format(px, py)); end
        local zs = zooms();
        if (sent_zoom == nil or math.abs(sent_zoom - zs) > 0.004) then plugin.command(('/minimap zoom %.2f'):format(zs)); end
    end
end

-- e: { id, size, data } (the packet's bytes, its header too)
function app.packet_in(e)
    if (s == nil) then return; end
    track.packet_in(e);
    if (e.id == control.ZONE_OUT or e.id == control.ZONE_IN) then zoned_at = os.clock(); end
    if (e.id == control.ZONE_OUT) then
        trip, trip_at = 'leaving', os.clock();
        me_zone();                               -- (my name read while there is one, for the Mog House's file)
        if (lib ~= nil) then lib.xm_label_forget(); lib.xm_zoning(2); end   -- (the old zone's line not shown in the new one; the game's
        -- own line, drawn for a moment without its compass while zoning, kept hidden replacing it, until the compass is back)
    elseif (e.id == control.ZONE_IN) then
        trip, trip_at = 'in', os.clock();
        zone = bytes.u16(e.data, 0x30);
        -- (the Mog House keeps its town's zone: the packet's byte 0x80 is 1 there, as atom0s' filterscan reads it)
        track.mog = #e.data > 0x80 and bytes.i8(e.data, 0x80) == 1; mog_keep(track.mog, zone);
        if (lib ~= nil) then lib.xm_zoning(1); end   -- (and arriving: the game's compass kept hidden till it is drawn in the canvas)
        sent_zoom = nil;                         -- (the plugin's zoom sent again, as the maps want it here)
    end
end

-- (at the start of each frame, so nothing of ours is in the first one logged out or loading)
function app.beginscene()
    if (lib ~= nil and s ~= nil) then look_login(); end
end
local map_shown = false;                         -- (the map is on screen: the zoom buttons are a stop for the controller)
-- /xm perf: for ten seconds, the DLL's time a frame (its hooks, less the game's below them) and this addon's (its work
-- each frame), then reported
local perf = nil;
local present;
local click_at = nil;                            -- (the game's click last looked for, to keep)
function app.present()
    update.step();
    if (perf == nil) then present(); return; end
    local t0 = H.clock(); present(); local d = (H.clock() - t0) * 1e6;   -- (microseconds)
    perf.lua = perf.lua + d; perf.n = perf.n + 1; if (d > perf.max) then perf.max = d; end
    if (os.clock() - perf.t0 < 10) then return; end
    local o = B.prof; lib.xm_prof_read(o, 11); lib.xm_prof(0);
    local us = 1;
    -- (one line; the map's pictures' upload times are in /xm status all)
    say(('Over %d frames: ximap %.2f ms a frame, worst %.2f, the window and map %.2f of it; its addon %.2f ms, worst %.2f; %.0f hook calls a frame.')
        :format(o[0], o[1] / 1000, o[2] / 1000, o[3] / 1000, perf.lua * us / math.max(perf.n, 1) / 1000, perf.max * us / 1000, o[4]));
    perf = nil;
end
present = function ()
    if (lib == nil or s == nil) then return; end
    lib.xm_alive();                             -- (the DLL's heartbeat: stopped without its unload, it stops drawing)
    lib.xm_own(use_plugin() and 0 or 1);        -- (ximap's own map, whatever the plugin draws, unless the plugin's is chosen)
    look_login();                                -- (and at the frame's start, above: before it is drawn)
    away = loading or arriving();
    if (big and logged_out()) then big = false; end   -- (the big map: not there when you log in again)
    read_status();
    trusts_update();
    empty_update();
    place();
    -- (the compass replaced: shown as the game shows its compass, never in a cutscene, whatever the rules)
    local m = motion();
    local by = nil;
    if (s.replace_compass) then                 -- (fading: as much as the compass shows; else the DLL decides, in the same
        -- (in battle too: the compass then shows only while the battle's commands step aside (an item's or a spell's
        -- target being chosen, the cursor on the chat log), and the map with it, all of it. Hidden in battle from 0.21.6,
        -- only the window and the dots went: the map's picture, which follows the compass in the DLL, stayed alone)
        local off = control.in_event();
        by = off and 0 or lib.xm_compass_seen();   -- frame as the compass, and the map is not faded here)
        if (m ~= 'fade') then by = off and 0 or 1; end
    end
    -- (as the game's windows: in the DLL, told here whether it is wanted shown (replacing the compass, the DLL decides by
    -- the compass), the plugin's map kept drawn while it closes)
    local effect = m == 'game';
    local hold = effect and lib.xm_effect_step() > 0.001;
    -- (logged out: hidden, and the plugin's map with it, at once. Not switched off: off, the plugin draws its map itself,
    -- over the game's error window when the connection was lost, 0.27.1)
    -- (and on the loading screen, logging in or between zones (the status is 1 then), as the game's windows: with no compass seen
    -- yet, the window opened there where it was last set; closing, its time and place stayed a moment on the black)
    local out = logged_out() or loading or (not s.replace_compass and away);   -- (replacing it, the compass itself shows and hides it)
    if (out) then by, hold = 0, false; end
    -- (shown while the settings window is open, whatever the rules: it shows what is being set)
    -- (the big map open: the plugin's map kept drawn, the small map still as its rules say, by the window's fade)
    local fade = control.update(s, ui.open[1] and not s.replace_compass and not out, out or m ~= 'fade' or s.replace_compass, by, hold or (big and not away));
    sync_zoom();
    lib.xm_effect(effect and 1 or 0, fade > 0.5 and 1 or 0);
    apply_config((effect and hold) and 1 or fade);
    map_shown = s.on and not logged_out() and (st.map or st.empty) and fade > 0.01;
    -- (why it last went, for /xm status: what hid it, and for how long)
    local ev = control.in_event();
    local up = s.replace_compass and (not ev and lib.xm_compass_seen() > 0.5) or (not s.replace_compass and fade > 0.5);
    if (not up and hidden.since == nil) then
        hidden.since = os.clock();
        hidden.why = ev and 'the game\'s event flag (a cutscene or other event)'
            or (s.replace_compass and 'the game\'s compass went' or ('its rules' .. ((control.menu_name() or '') ~= '' and (' (menu ' .. control.menu_name() .. ')') or '')));
        -- (and in a player's words, for /xm status: no menu's internal name)
        hidden.short = ev and 'in a cutscene or event' or s.replace_compass and "the game's compass is hidden"
            or ((control.menu_name() or '') ~= '' and 'by its rules, a game window is open' or 'by its rules');
        hidden.long = nil;
    elseif (up and hidden.since ~= nil) then
        hidden.long = os.clock() - hidden.since; hidden.at = os.time(); hidden.since = nil;
    end
    buttons.update(lib, s, map_shown, control.menu_name());
    track.update(lib, s, zone);
    if (s.map_follow ~= false) then track.map_follow(lib, zone, control.menus()); end   -- (the game's map screen: you live)
    if (track.points_watch(control.menus()) and not points_told) then   -- (the game's map points: kept as its map screen loads them)
        points_told = true; say("Map points kept: they show on the maps from now on.");
    end
    if (os.clock() - (hd_at or 0) > 5) then hd_pack(); end   -- (xihdui's pack: rebuilt, read again)
    -- (the overlays over the game's files, looked at again every ten seconds: one added in game (Windower's XIPivot,
    -- //pivot add) takes the next picture from it)
    if (os.clock() - (overlays_at or 0) > 10) then
        overlays_at = os.clock();
        local o = H.overlays();
        if (o ~= overlays_sent) then overlays_sent = o; lib.xm_gm_overlays(o); gamemap.forget(); end   -- (every picture read again from where it is now)
    end
    lib.xm_compass(s.compass and (s.compass_north and 2 or 1) or 0, s.compass_size or 1, s.track_size or 1);
    lib.xm_text_size(s.text_size or 1);
    local zn = s.zone_name and zone_text(zone) or '';
    if (zn ~= zone_sent) then lib.xm_zone_name(zn); zone_sent = zn; end
    lib.xm_zone_pad(s.zone_pad or -1);
    lib.xm_zone_wrap(s.zone_wrap and 1 or 0);
    lib.xm_marks(s.dot_size or 1, (s.dot_outline or 0) > 0 and OUTLINE or 0, s.arrow_size or 1);
    -- (which dot is which: by the plugin's colour for each, read from its settings every few seconds)
    if (dot_kinds == nil or os.clock() - dot_kinds.at > 3) then
        local function rgb(k) return tonumber(s.dots[k].color, 16) or 0; end
        dot_kinds = { at = os.clock(), rgb('monsters'), rgb('npcs'), rgb('players') };
    end
    plugin_push();
    lib.xm_dot_kinds(s.game_dots ~= false and 1 or 0, dot_kinds[1], dot_kinds[2], dot_kinds[3]);
    lib.xm_target_kind(target_kind());          -- (the plugin draws the target as a crosshair: drawn as its dot, of this kind)
    lib.xm_player_arrow(s.player_arrow == 'game' and 1 or 0);
    lib.xm_weather(s.label_weather ~= false and 1 or 0);
    local mp, mw = moon_phase();
    lib.xm_moon(s.label_moon and 1 or 0, mp, mw and 1 or 0);
    lib.xm_label(s.replace_compass and 3 or ((s.label_time and 1 or 0) + (s.label_place and 2 or 0)));   -- (the compass's line: in the window, its only place)
    if (track.dirty and os.clock() - (track.saved or 0) > 10) then track.dirty = false; track.saved = os.clock(); save(); end
    local gv = lib.xm_sound_volume(1);
    if (gv <= 0 and gv > -5000 and gv ~= s.sound_vol) then s.sound_vol = gv; save(); end
    -- (the game's click, once it has played it, kept as click.wav: the buttons' click from the start next time)
    if (s.click == '' and os.clock() - (click_at or -10) > 5) then
        click_at = os.clock();
        if (lib.xm_click_save(dir .. '\\click.wav') == 1) then s.click = 'click.wav'; save(); end
    end
    ui.draw({ s = s, save = save, status = st, k = k(), zone = zone, plugin = plugin, version = H.version,
              rules = control.RULES, resend = control.resend, status_lines = function () return status_lines(true); end, hex_color = hex_color,
              run = H.command });
end;

-- the buttons' sounds, at the game's volume: the click the game's own (copied once it has played it), the hover our copy
local function sound(which)
    if (lib == nil or not game_sound()) then return; end
    local f = s[which] or '';
    local p = f ~= '' and (dir .. '\\' .. f) or '';
    if (p ~= '' and not exists(p)) then p = ''; end
    if (p ~= '' or which == 'click') then lib.xm_play_sound(p, s.sound_gain, which == 'click' and 1 or 0); end
end

function app.packet_out(e) track.packet_out(e); end

-- the controller: the zoom buttons as a stop in the game's own Y cycle (see xm_buttons.lua)
local function buff_count()
    local n = 0;
    for _, id in pairs(game.buffs()) do if (id > 0 and id < 255) then n = n + 1; end end
    return n;
end
-- e: { button, state } (XInput's: Ashita's only); blocked set when it was the map's
function app.pad(e)
    if (lib == nil or s == nil or e.button == nil) then return; end
    -- (the big map's button: the game does not see it, press or release; ui.capture: the next button pressed becomes it)
    local down = (e.state or 0) ~= 0;
    if (ui.capture and ui.open[1] and e.button < 16) then
        if (down) then s.big_pad = e.button; s.big_key = 0; save(); ui.capture = false; end
        e.blocked = true; return;
    end
    if (s.big_bind and e.button == s.big_pad and s.on and not logged_out()) then
        if (down) then big = not big; end
        e.blocked = true; return;
    end
    local env = { s = s, zone = zone, ini = plugin.read_ini, command = plugin.command, save = save, sound = sound,
                  visible = map_shown, focus = control.menu_name(), buffs = buff_count() };
    if (buttons.pad_button(e, env)) then e.blocked = true; end
end

-- where the map is on the screen (x, y, w, h, corner radius: pixels), or nil while it is not shown
local function map_rect()
    if (not map_shown) then return nil; end
    local o = B.placed; lib.xm_placed(o, 4);
    local kk = k();
    if (o[2] <= 0) then return nil; end
    return { x = o[0] * kk, y = o[1] * kk, w = o[2] * kk, h = (o[3] > 0 and o[3] or o[2]) * kk, r = (s.radius or 0) * kk };
end
local function shift_down() if (control.shift_stand_in ~= nil) then return control.shift_stand_in == true; end return H.shift_down(); end
-- Shift + drag on the map moves it (when that is on, the settings window closed, not replacing the compass): the press,
-- the moves and the release are the map's, the game sees none of them
local shift_drag = nil;
local function drag_mouse(e)
    if (shift_drag ~= nil) then
        local kk = k();
        if (e.message == 0x200) then
            s.x = math.max(0, math.floor(shift_drag.sx + (e.x - shift_drag.mx) / kk + 0.5)); s.y = math.max(0, math.floor(shift_drag.sy + (e.y - shift_drag.my) / kk + 0.5));
            return true;
        elseif (e.message == 0x202) then save(); shift_drag = nil; return true; end
        return false;
    end
    if (e.message ~= 0x201 or not s.shift_drag or s.replace_compass or ui.open[1] or not shift_down()) then return false; end
    local m = map_rect();
    if (m == nil or e.x < m.x or e.y < m.y or e.x > m.x + m.w or e.y > m.y + m.h) then return false; end
    shift_drag = { mx = e.x, my = e.y, sx = s.x, sy = s.y };
    return true;
end

-- the big map's key: pressed, the big map opens or closes (the game does not see it), not while typing in the chat
-- line; ui.capture: the next key pressed becomes it
local function typing() return game.typing(); end
-- e: { wparam (the virtual key), lparam (as the window's message: bit 31 up, bit 30 held) }; blocked set when it was ours
function app.key(e)
    if (s == nil) then return; end
    local down = (e.lparam or 0) < 0x80000000;
    if (ui.capture and ui.open[1]) then
        if (down) then s.big_key = (e.wparam == 0x1B) and 0 or e.wparam; s.big_pad = -1; save(); ui.capture = false; end   -- (Escape: none)
        e.blocked = true; return;
    end
    if (lib == nil or not s.on or logged_out() or not s.big_bind or (s.big_key or 0) == 0 or e.wparam ~= s.big_key or typing()) then return; end
    if (down and math.floor((e.lparam or 0) / 0x40000000) % 2 == 0) then big = not big; end   -- (not again while held)
    e.blocked = true;
end

-- e: { message (the window's: 0x200 move, 0x201 left down, 0x202 left up, 0x20A wheel), x, y (screen pixels), delta }
function app.mouse(e)
    if (lib == nil or s == nil) then return; end
    if (drag_mouse(e)) then e.blocked = true; return; end
    local env = { s = s, zone = zone, ini = plugin.read_ini, command = plugin.command, save = save, sound = sound };
    if (e.message == 0x020A) then                -- (WM_MOUSEWHEEL: over the big map, its zoom; over the small one, its)
        if (big_shown() and st.cw > 0) then
            local bx, by, bs = big_box(); local kk = k();
            if (buttons.wheel(e, env, { x = bx * kk, y = by * kk, w = bs * kk, h = bs * kk, r = 6 * kk }, 'big_zoom', (select(2, zooms())))) then e.blocked = true; return; end
        end
        if (buttons.wheel(e, env, map_rect())) then e.blocked = true; end
        return;
    end
    if (buttons.mouse(e, env)) then e.blocked = true; end
end

-- the commands (xm_commands.lua), with what of the addon they use
function app.command(e)
    commands.run(e, { s = s, lib = lib, zone = zone, dir = dir, defaults = defaults, H = H, ui = ui, update = update, report = report, track = track, control = control, say = say, save = save, status_lines = status_lines, use_plugin = use_plugin, hex_color = hex_color, setting_names = setting_names, setting_at = setting_at, shown = shown, range_of = range_of, CHOICES = CHOICES,
        set_perf = function (t) perf = t; end, toggle_big = function () big = not big; end, clear_sent = function () sent = {}; end });
end

-- (for the tests: every setting's name, its range, the defaults)
app._names, app._range, app._defaults = setting_names, range_of, defaults;
app._steady_heading = steady_heading;

return app;
