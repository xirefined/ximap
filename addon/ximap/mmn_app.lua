--[[
* ximap - its logic, shared by both loaders (Ashita: ximap.lua; Windower: windower/ximap/ximap.lua): the settings,
* the map each frame (the plugin's, or the game's own), its window, the rules for showing it, the commands. What only a
* loader can do (its events, settings file, messages, the DLL, paths) comes from it through app.init(host); the game
* through mmn_game, its memory through mmn_mem. Plain Lua 5.1 (Windower's): no ffi, struct or Ashita's common here.
--]]

local bit      = require 'bit';
local game     = require 'mmn_game';
local bytes    = require 'mmn_bytes';
local control  = require 'mmn_control';
local buttons  = require 'mmn_buttons';
local track    = require 'mmn_track';
local gamemap  = require 'mmn_gamemap';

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
    track_distance = true,                    -- the distance to it beside its name (measured by xirange, when loaded)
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

-- older versions' DLLs in the addon's folder, removed (those not loaded: a loaded one is pinned until the game closes)
local function remove_old_dlls()
    for _, name in ipairs(H.dlls()) do
        local v = name:match('^ximap%-(%d+%.%d+%.%d+)%-?%a*%.dll$');
        if (v ~= nil and v ~= H.version) then os.remove(('%s\\%s'):format(dir, name)); end
    end
end
local function exists(p) local f = p and p ~= '' and io.open(p, 'rb'); if (f) then f:close(); return true; end return false; end

local function read_status()
    if (lib == nil) then return; end
    local o = B.status;
    lib.mmn_status(o, 16);                       -- (it writes no more than the room it is given)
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
        local idx = (m ~= nil and m.active and m.zone == here) and m.index or 0;
        if (idx ~= nil and idx > 0 and idx < 2304) then
            trust_set[idx] = true;
            local x, y = game.pos(idx);
            local u, v = track.map_uv(x, y);
            if (u ~= nil) then trust_uv[2 * n], trust_uv[2 * n + 1] = u, v; n = n + 1; end
        end
    end
    local rgb = hex_color(s.trust_color) or 0xFFB4F0F0;
    lib.mmn_trusts(s.trust_dots ~= false and 1 or 0, bit.band(rgb, 0xffffff), (s.opacity and s.opacity.trusts) or 1, n, trust_uv);
end
local function empty_dots()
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
    lib.mmn_empty_dots(n, ed_uv, ed_kind, kind_a('monsters', o.monsters), kind_a('npcs', o.npcs), kind_a('players', o.players));
end
-- logged out: the title screen, the character list, the character creator. The zone left, the plugin's "no map" and (there)
-- no compass looked like a zone without a map, and its empty window stayed up. (Between zones the status is not 0.)
-- arriving in a zone (or logging in): no map till the game's compass is there (keeping the compass, the map came a second or two
-- before it, over the zone still loading, and empty for a second of that, before the plugin had its map), or half a minute if
-- it never comes. 'leaving' from the old zone's last packet, 'in' from the new one's first; the compass still drawn while
-- leaving does not count
local trip, trip_at = nil, 0;
local function arriving()
    if (trip == 'in' and (lib.mmn_compass_seen() > 0.5 or os.clock() - trip_at > 30)) then trip = nil; end
    if (trip == 'leaving' and os.clock() - trip_at > 60) then trip = nil; end   -- (a zone change that never came)
    return trip ~= nil;
end
local function login_status() return game.login(); end
local is_out, loading = false, false;            -- (looked at as each scene begins, and in present)
local function logged_out() return is_out; end
local function look_login() local ok, n = pcall(login_status); if (ok and n == 0 and not is_out) then lib.mmn_zoning(0); end is_out = ok and n == 0; loading = ok and n == 1; lib.mmn_black((is_out or loading) and 1 or 0); end
-- (B.gm: the game's map's answers from the DLL)
local GRID_FIT = { a = 1 / EMPTY_CELL, b = 0, c = -1 / EMPTY_CELL, d = 0 };   -- (the grid's: u = x / it, v = -y / it)
local function has_key(id) return game.key_item(id) == true; end
local function empty_update()
    local want = s.on and not logged_out() and not arriving() and not st.map and (zone or 0) ~= 0 and os.clock() - zoned_at > 3;
    if (not want) then nomap_since = nil; else nomap_since = nomap_since or os.clock(); end
    st.empty = want and os.clock() - nomap_since > 0.5;
    -- (the game's own map, if it has one here and you hold it: its fit; else the grid's)
    local g = st.empty and s.game_map ~= false and gamemap.update(lib, B.gm, st.ffxi, has_key) or nil;
    if (g ~= nil) then lib.mmn_gm(1, g.u, g.v, g.k); else lib.mmn_gm(0, 0, 0, 0); end
    track.exact = g and g.fit or st.empty and GRID_FIT or nil;
    if (st.empty) then empty_dots(); end
    local x, y, h = 0, 0, 0;
    if (st.empty) then                           -- (me on it: my place and facing)
        local me = game.me();
        if (me ~= nil) then x, y = game.pos(me); h = game.heading(me); end
    end
    lib.mmn_empty(st.empty and 1 or 0, x or 0, y or 0, h or 0, s.turn == 'me' and 1 or 0);
    lib.mmn_empty_alpha((s.opacity and s.opacity.map) or 1, (s.opacity and s.opacity.arrow) or 1);   -- (the map opacity: the plugin applies it to its map, ximap to its own)
end
local function zooms()
    local zs = tonumber(zone and s.zoom[tostring(zone)]) or tonumber(s.default_zoom) or 1;
    local zb = tonumber(zone and s.big_zoom[tostring(zone)]) or zs / 2;
    return zs, zb, big_shown() and math.min(zs, zb) or zs;
end
local function sync_zoom()
    local zs, zb, zp = zooms();
    if (use_plugin() and (sent_zoom == nil or math.abs(sent_zoom - zp) > 0.004)) then plugin.command(('/minimap zoom %.2f'):format(zp)); sent_zoom = zp; end
    lib.mmn_view_zoom(zp / zs); lib.mmn_zooms(zs, zb, zp);
    if (big_shown() and st.cw > 0) then
        local bx, by, bs = big_box();
        lib.mmn_big(1, bx, by, bs, zp / zb, s.big_opacity or 0.85, 0); lib.mmn_big_grid(s.big_grid ~= false and 1 or 0); lib.mmn_big_turn(s.big_turn == 'camera' and 1 or 0);
        lib.mmn_big_style(s.big_band == 'dark' and 0 or 1, s.big_band_border ~= false and 1 or 0, s.big_vignette or 0);
        lib.mmn_big_marks(s.big_dot_size or 1, (s.big_dot_outline or 0) > 0 and OUTLINE or 0, s.big_arrow_size or 1);
        lib.mmn_big_points(s.big_points_size or 1);
    else lib.mmn_big(0, 0, 0, 0, 1, 1, 0); end
end
local function apply_config(alpha)
    if (lib == nil) then return; end
    lib.mmn_config(s.on and 1 or 0, s.pad, alpha, s.title);
    lib.mmn_replace(s.replace_compass and 1 or 0, replace_snap() and 1 or 0);
    lib.mmn_window_alpha(s.window_opacity or 1);
    local bx, by, bw, bh = layout_box();
    lib.mmn_layout(bx >= 0 and bx or 0, by >= 0 and by or 0, (bx >= 0 and by >= 0) and bw or 0);
    lib.mmn_layout_height(bh);
    local pd = s.pads or {};                     -- (each side's own, while "each side" is on; else the padding's)
    local function pv(k) return (s.pads_own and tonumber(pd[k])) or -1; end
    lib.mmn_pads(pv('left'), pv('top'), pv('right'), pv('bottom'), pv('under'));
    local bc = s.border and hex_color(s.border_color) or 0;
    lib.mmn_style(s.radius, bc or 0, s.border_width, s.vignette);
    lib.mmn_turn(s.turn == 'camera' and 1 or 0);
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
        local o = B.placed; lib.mmn_placed(o, 4);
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
    local v = lib.mmn_game_config(id);
    return v >= 0 and v or nil;
end
-- (the Window Effect's length: the DLL finds the game's and reads it; 0 with the option off)
local function window_effect_off() return game_config(164) == 1 or (lib ~= nil and lib.mmn_effect_length() == 0); end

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
local function status_lines()
    local out = {};
    if (lib == nil) then return { 'ximap is not running.' }; end
    if (not s.on) then out[#out + 1] = use_plugin() and 'Off: the Minimap plugin draws its map itself.' or 'Off: no map.'; end
    if (not use_plugin()) then
        out[#out + 1] = plugin.loaded() and "ximap draws the game's own maps (those you hold); the Minimap plugin is loaded, not used (/xm set map_source plugin: its map)."
            or "ximap draws the game's own maps (those you hold).";
    end
    if (st.dat ~= 0xffffffff or bit.band(st.sheets or 0, 0xfff) ~= 0xfff) then   -- (the window's sheets; the points' icons are extra)
        out[#out + 1] = ('Some of the game\'s window pieces could not be read from its files in %s\\ROM (window pieces %08x, sheets %x): the window is not drawn without them.'):format(st.ffxi or '?', st.dat or 0, st.sheets or 0);
    end
    out[#out + 1] = st.map and ('The map is in the game\'s interface (%dx%d interface units, %d x %d on screen).'):format(st.cw, st.ch, st.bw, st.bh)
        or st.empty and not use_plugin() and "ximap's own map: the game's where you hold it, else a grid."
        or st.empty and 'No map from the plugin here (you have not found this zone\'s map, or it has none): an empty map in its place.'
        or 'No map drawn by the plugin yet (hidden, loading, or the plugin is off).';
    if (st.map) then out[#out + 1] = ('The plugin\'s map: %.4f of its picture across at zoom 1.'):format(lib.mmn_zoom_c()); end
    local g = gamemap.cur;
    if (st.empty and g ~= nil) then
        out[#out + 1] = ('The game\'s own map drawn: zone %d map %d (scale %d, offsets %d, %d; file %d), you at %d, %d (%s).'):format(
            g.zone, g.map, g.scale, g.offx, g.offy, g.file, g.px, g.py, gamemap.square(g.px, g.py) or '?');
    elseif (st.empty) then
        out[#out + 1] = s.game_map == false and 'The game\'s own map: off.' or 'The game\'s own map: none here, or you do not hold it: the grid instead.';
    end
    if (H.xr_state ~= nil) then                 -- (Windower: xirange's distance, through the command queue)
        local asked, idx, text, age, n = H.xr_state();
        out[#out + 1] = (asked or 0) == 0 and 'Tracked distance: nothing tracked (xirange not asked).'
            or ('Tracked distance: xirange asked about entity %d; %d answers, the last for %s (%s), %.1f s ago.'):format(asked, n, tostring(idx), text ~= '' and text or 'none', age);
    end
    out[#out + 1] = ('Window type %d (the one the game\'s windows are drawn in).'):format(st.type or 1);
    local mn = control.menu_name() or '';          -- (the game's window in front, by its name: what a rule would follow)
    out[#out + 1] = mn ~= '' and ('The game\'s window in front: %s.'):format(mn) or 'No game window in front.';
    if (hidden.why ~= nil) then
        out[#out + 1] = hidden.since ~= nil and ('Hidden now (%.1f s) by %s.'):format(os.clock() - hidden.since, hidden.why)
            or ('Last hidden %d s ago, for %.1f s, by %s.'):format(os.time() - (hidden.at or os.time()), hidden.long or 0, hidden.why);
    end
    local ei = B.effect; lib.mmn_effect_info(ei, 10);
    local gp = B.gdip; lib.mmn_gdip_stats(gp);
    out[#out + 1] = gp[0] ~= 0 and ('The Minimap plugin\'s map built faster (its pixels set directly): %d pixels so far, %d left to GDI+.'):format(gp[1], gp[2])
        or 'The Minimap plugin\'s map building is as the plugin does it (minimap.dll not loaded, or not as known).';
    local hv = B.hdui; lib.mmn_hdui_version(hv, 24);
    out[#out + 1] = ei[5] == -1 and 'xihdui\'s shared state: none (xihdui not loaded).'
        or ('xihdui %s\'s shared state: %s.'):format(H.str(hv), ei[5] == 2 and ('live, timing the Window Effect (%d steps, %d a second): used') :format(ei[0], ei[6])
            or ei[5] == 1 and 'live, the Window Effect the game\'s' or 'not live (off or unloaded)');
    if (ei[5] >= 0) then out[#out + 1] = ('  (its length %d, the game\'s %d; its frame %d)'):format(ei[8], ei[7], ei[9]); end
    out[#out + 1] = ('Window Effect length %d steps (%s); its length %s, the opening\'s call %s%s.'):format(ei[0],
        ei[1] == 1 and 'hdui\'s speed: by real time, 240 steps a second' or 'the game\'s pace: 60 steps a second',
        ei[2] == 1 and 'found' or 'NOT found', ei[3] == 1 and 'found' or 'NOT found',
        ei[3] == 1 and (ei[4] == 1 and ', calling hdui' or ei[4] == 0 and ', calling the game' or ei[4] == -2 and ', not a call' or '') or '');
    local rs = lib.mmn_restacks();
    if (rs > 0) then out[#out + 1] = ('Hooked in again above an addon loaded after it (hdui reloaded): %d time%s.'):format(rs, rs == 1 and '' or 's'); end
    out[#out + 1] = s.sound_vol <= 0 and ('The buttons\' sounds follow the game\'s sound-effect volume (%.1f dB).'):format(s.sound_vol / 100)
        or 'The buttons\' sounds will follow the game\'s sound-effect volume once the game plays its button click.';
    if (not game_sound()) then out[#out + 1] = 'The game\'s sound is off (in its configuration), so the buttons make none.'; end
    local sl = B.sound; lib.mmn_sound_last(sl, 7);
    out[#out + 1] = ('Last button sound: result %d, device %08x, volume %.1f dB, status %x, focus %s, game in front %s, click %s.'):format(
        sl[0], sl[1], sl[2] / 100, sl[3], sl[4] == 1 and 'global' or 'game only', sl[5] == 1 and 'yes' or 'no', sl[6] == 1 and 'game\'s' or 'click.wav');
    local we = game_config(164);
    local how = ({ game = 'opens and closes as the game\'s windows do', fade = 'fades in and out', instant = 'shows and hides at once' })[motion()];
    out[#out + 1] = we == nil and ('The game\'s Window Effect could not be read (taken as on): the map %s.'):format(how)
        or ('The game\'s Window Effect is %s (config 164 = %d): the map %s.'):format(we == 1 and 'off' or 'on', we, how);
    return out;
end

-- the game's folder (its ROM folders, its sound effects), as the loader finds it
local function game_dir() return H.game_dir(); end
-- the buttons' sounds, made once on this PC: the hover is the game's se000001 at 48 kHz (as the game plays it for
-- its round buttons); the click is the game's own once it has played it (click.wav, if there is one, until then)
local function make_sounds()
    if (s.hover == '' and not exists(dir .. '\\hover.wav')) then
        local spw = game_dir() .. '\\sound\\win\\se\\se000\\se000001.spw';
        if (exists(spw) and lib.mmn_make_wav(spw, dir .. '\\hover.wav', 48000) == 0) then s.hover = 'hover.wav'; save(); end
    elseif (s.hover == '' and exists(dir .. '\\hover.wav')) then s.hover = 'hover.wav'; save(); end
    if (s.click == '' and exists(dir .. '\\click.wav')) then s.click = 'click.wav'; save(); end
end

-- (xihdui's HD pictures of the map's orbs, markers and arrow, for drawing them on the screen, where it does not):
-- its pack, told to the DLL at load and every five seconds after (the DLL reads it again when it was rebuilt)
local hd_at = nil;
local function hd_pack()
    hd_at = os.clock();
    for _, p in ipairs(H.hd_packs()) do          -- (xihdui's pack where the loader keeps it; hdui was its old name)
        if (exists(p)) then lib.mmn_hd_pack(p); return; end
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

-- minimapcontrol's settings for this character, if it had any: once, the first time it is loaded for
local function import_once()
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
        say('Read minimapcontrol\'s settings (when the map shows, its zoom in each zone).');
    end
    s.imported = true; save();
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

-- the loader's pieces (see mmn_host_ashita.lua and Windower's mmn_host_windower.lua for what each gives)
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
    update.start('petreman/ximap');
    s = H.settings_load(defaults);
    migrate();
    import_once();
    remove_old_dlls();
    track.points_file = H.config_dir .. '\\mappoints.dat';   -- (the game's map points, as kept)
    track.mog = mog_kept();
    local l, why = H.load_dll();                 -- (nil, and what to do about it: the file missing, or there and refused)
    if (l == nil) then warn(why); return; end
    local r = l.mmn_install(H.device());
    if (r ~= 0) then warn(('ximap could not start (error %d).'):format(r)); return; end
    lib = l;
    H.start(lib);                                -- (the game's memory read through it)
    B = { status = H.buf('d', 16), placed = H.buf('d', 4), effect = H.buf('d', 10), gdip = H.buf('d', 3), hdui = H.buf('c', 24),
          sound = H.buf('d', 7), gm = H.buf('d', 13), ed_uv = H.buf('f', 1024), ed_kind = H.buf('i', 512), trust_uv = H.buf('f', 34),
          prof = H.buf('d', 5), sheets = H.buf('i', 1) };
    -- the window's pieces, from the game's own files (read-only)
    st.ffxi = game_dir();
    local sh = B.sheets;
    st.dat = lib.mmn_dat_load(st.ffxi, sh); st.sheets = sh[0];
    -- (the game's own map's pictures: the loader's overlays first (Ashita's Pivot: Remapster's), as the game reads them)
    overlays_sent = H.overlays(); overlays_at = os.clock();
    lib.mmn_gm_overlays(overlays_sent);
    hd_pack();
    make_sounds();
    -- the game's sound-effect volume: read from its click as it plays it (and kept, for before it plays one)
    if (s.sound_vol <= 0) then lib.mmn_sound_volume(s.sound_vol); end
    apply_config(1);
    trip, trip_at = 'in', os.clock() - 22;       -- (loaded while a zone is: the compass waited for here too, 8 seconds at most)
    zone = game.zone();                          -- (its zoom sent with the first frame)
    if (H.minimapcontrol_loaded()) then warn('minimapcontrol is loaded too: both would hide and show the map. Unload it (/addon unload minimapcontrol); ximap does what it did.'); end
    say(('ximap %s is on. Type %s for its settings.'):format(H.version, H.cmd));
end

function app.unload()
    track.unload(); ui.flush();               -- (xirange told nothing is tracked; a setting being changed, saved)
    if (lib == nil) then return; end
    if (lib.mmn_uninstall() == 0) then
        say('ximap is off. Another addon hooked the game\'s graphics after it, so a jump to the next hook stays in its place (no work of its own) until that addon is gone or ximap loads again.');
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
        if (lib ~= nil) then lib.mmn_label_forget(); lib.mmn_zoning(2); end   -- (the old zone's line not shown in the new one; the game's
        -- own line, drawn for a moment without its compass while zoning, kept hidden replacing it, until the compass is back)
    elseif (e.id == control.ZONE_IN) then
        trip, trip_at = 'in', os.clock();
        zone = bytes.u16(e.data, 0x30);
        -- (the Mog House keeps its town's zone: the packet's byte 0x80 is 1 there, as atom0s' filterscan reads it)
        track.mog = #e.data > 0x80 and bytes.i8(e.data, 0x80) == 1; mog_keep(track.mog, zone);
        if (lib ~= nil) then lib.mmn_zoning(1); end   -- (and arriving: the game's compass kept hidden till it is drawn in the canvas)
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
    local o = B.prof; lib.mmn_prof_read(o, 5); lib.mmn_prof(0);
    local us = 1;
    say(('Over %d frames: the DLL %.0f us a frame (worst %.0f; drawing the window and map %.0f), %.0f calls through its hooks a frame; the addon %.0f us a frame (worst %.0f).')
        :format(o[0], o[1], o[2], o[3], o[4], perf.lua * us / math.max(perf.n, 1), perf.max * us));
    perf = nil;
end
present = function ()
    if (lib == nil or s == nil) then return; end
    lib.mmn_alive();                             -- (the DLL's heartbeat: stopped without its unload, it stops drawing)
    lib.mmn_own(use_plugin() and 0 or 1);        -- (ximap's own map, whatever the plugin draws, unless the plugin's is chosen)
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
        -- (nor in battle: the compass then shows only while the battle's commands step aside, and the map, larger, came
        -- up in their place)
        local off = control.in_event() or control.engaged();
        by = off and 0 or lib.mmn_compass_seen();   -- frame as the compass, and the map is not faded here)
        if (m ~= 'fade') then by = off and 0 or 1; end
    end
    -- (as the game's windows: in the DLL, told here whether it is wanted shown (replacing the compass, the DLL decides by
    -- the compass), the plugin's map kept drawn while it closes)
    local effect = m == 'game';
    local hold = effect and lib.mmn_effect_step() > 0.001;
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
    lib.mmn_effect(effect and 1 or 0, fade > 0.5 and 1 or 0);
    apply_config((effect and hold) and 1 or fade);
    map_shown = s.on and not logged_out() and (st.map or st.empty) and fade > 0.01;
    -- (why it last went, for /xm status: what hid it, and for how long)
    local ev = control.in_event();
    local fight = s.replace_compass and not ev and control.engaged();
    local up = s.replace_compass and (not ev and not fight and lib.mmn_compass_seen() > 0.5) or (not s.replace_compass and fade > 0.5);
    if (not up and hidden.since == nil) then
        hidden.since = os.clock();
        hidden.why = ev and 'the game\'s event flag (a cutscene or other event)' or fight and 'in battle (the battle\'s commands are in the compass\'s place)'
            or (s.replace_compass and 'the game\'s compass went' or ('its rules' .. ((control.menu_name() or '') ~= '' and (' (menu ' .. control.menu_name() .. ')') or '')));
        hidden.long = nil;
    elseif (up and hidden.since ~= nil) then
        hidden.long = os.clock() - hidden.since; hidden.at = os.time(); hidden.since = nil;
    end
    buttons.update(lib, s, map_shown, control.menu_name());
    track.update(lib, s, zone);
    if (s.map_follow ~= false) then track.map_follow(lib, zone, control.menus()); end   -- (the game's map screen: you live)
    if (track.points_watch(control.menus()) and not points_told) then   -- (the game's map points: kept as its map screen loads them)
        points_told = true; say("The game's map points are kept: they show on the maps from now on.");
    end
    if (os.clock() - (hd_at or 0) > 5) then hd_pack(); end   -- (xihdui's pack: rebuilt, read again)
    -- (the overlays over the game's files, looked at again every ten seconds: one added in game (Windower's XIPivot,
    -- //pivot add) takes the next picture from it)
    if (os.clock() - (overlays_at or 0) > 10) then
        overlays_at = os.clock();
        local o = H.overlays();
        if (o ~= overlays_sent) then overlays_sent = o; lib.mmn_gm_overlays(o); end
    end
    lib.mmn_compass(s.compass and (s.compass_north and 2 or 1) or 0, s.compass_size or 1, s.track_size or 1);
    lib.mmn_text_size(s.text_size or 1);
    local zn = s.zone_name and zone_text(zone) or '';
    if (zn ~= zone_sent) then lib.mmn_zone_name(zn); zone_sent = zn; end
    lib.mmn_zone_pad(s.zone_pad or -1);
    lib.mmn_zone_wrap(s.zone_wrap and 1 or 0);
    lib.mmn_marks(s.dot_size or 1, (s.dot_outline or 0) > 0 and OUTLINE or 0, s.arrow_size or 1);
    -- (which dot is which: by the plugin's colour for each, read from its settings every few seconds)
    if (dot_kinds == nil or os.clock() - dot_kinds.at > 3) then
        local function rgb(k) return tonumber(s.dots[k].color, 16) or 0; end
        dot_kinds = { at = os.clock(), rgb('monsters'), rgb('npcs'), rgb('players') };
    end
    plugin_push();
    lib.mmn_dot_kinds(s.game_dots ~= false and 1 or 0, dot_kinds[1], dot_kinds[2], dot_kinds[3]);
    lib.mmn_target_kind(target_kind());          -- (the plugin draws the target as a crosshair: drawn as its dot, of this kind)
    lib.mmn_player_arrow(s.player_arrow == 'game' and 1 or 0);
    lib.mmn_weather(s.label_weather ~= false and 1 or 0);
    local mp, mw = moon_phase();
    lib.mmn_moon(s.label_moon and 1 or 0, mp, mw and 1 or 0);
    lib.mmn_label(s.replace_compass and 3 or ((s.label_time and 1 or 0) + (s.label_place and 2 or 0)));   -- (the compass's line: in the window, its only place)
    if (track.dirty and os.clock() - (track.saved or 0) > 10) then track.dirty = false; track.saved = os.clock(); save(); end
    local gv = lib.mmn_sound_volume(1);
    if (gv <= 0 and gv > -5000 and gv ~= s.sound_vol) then s.sound_vol = gv; save(); end
    -- (the game's click, once it has played it, kept as click.wav: the buttons' click from the start next time)
    if (s.click == '' and os.clock() - (click_at or -10) > 5) then
        click_at = os.clock();
        if (lib.mmn_click_save(dir .. '\\click.wav') == 1) then s.click = 'click.wav'; save(); end
    end
    ui.draw({ s = s, save = save, status = st, k = k(), zone = zone, plugin = plugin, version = H.version,
              rules = control.RULES, resend = control.resend, status_lines = status_lines, hex_color = hex_color,
              run = H.command });
end;

-- the buttons' sounds, at the game's volume: the click the game's own (copied once it has played it), the hover our copy
local function sound(which)
    if (lib == nil or not game_sound()) then return; end
    local f = s[which] or '';
    local p = f ~= '' and (dir .. '\\' .. f) or '';
    if (p ~= '' and not exists(p)) then p = ''; end
    if (p ~= '' or which == 'click') then lib.mmn_play_sound(p, s.sound_gain, which == 'click' and 1 or 0); end
end

function app.packet_out(e) track.packet_out(e); end

-- the controller: the zoom buttons as a stop in the game's own Y cycle (see mmn_buttons.lua)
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
    local o = B.placed; lib.mmn_placed(o, 4);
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

-- e: { args (the words: the command's own first, as /xm), blocked }; blocked set when it was ximap's
function app.command(e)
    local args = e.args;
    local cmd = #args > 0 and args[1]:lower() or '';
    if (cmd ~= '/xm' and cmd ~= '/ximap' and cmd ~= '/mmn' and cmd ~= '/minimapnative') then return; end
    e.blocked = true;
    if (cmd == '/mmn' or cmd == '/minimapnative') then say(('%s is an old name: ximap\'s commands are /ximap and /xm.'):format(cmd)); end
    local c, v = (args[2] or ''):lower(), args[3];
    if (update.command({ c, v and v:lower() }, say)) then return; end   -- (/xm update [on | off | now])
    -- (the settings a command sets, each said back once set; a value it does not take says what it takes, nothing set)
    local function num(key, name, lo, hi, int, unit)
        local n = tonumber(v);
        if (n == nil or n ~= n or n < lo or n > hi or (int and n ~= math.floor(n))) then
            say(('%s takes %s from %s to %s.'):format(name, int and 'a whole number' or 'a number', tostring(lo), tostring(hi))); return false;
        end
        s[key] = n; save(); say(('%s: %s%s.'):format(name, tostring(n), unit or '')); return true;
    end
    local function onoff(key, name, on_says, off_says)
        if (v ~= 'on' and v ~= 'off') then say(('%s takes on or off.'):format(name)); return; end
        s[key] = v == 'on'; save(); say(('%s: %s.'):format(name, s[key] and (on_says or 'on') or (off_says or 'off')));
    end
    local ONOFF = { buttons = { 'buttons', 'The zoom buttons' }, zone = { 'zone_name', "The zone's name" }, shiftdrag = { 'shift_drag', 'Shift + drag' },
                    zonewrap = { 'zone_wrap', "A long zone name wrapped" }, trackdist = { 'track_distance', "The tracked target's distance" },
                    target = { 'target_mark', "The current target's cursor on the maps" },
                    follow = { 'map_follow', "Your marker on the game's map screen" }, time = { 'label_time', 'The time' },
                    place = { 'label_place', 'The place' }, moon = { 'label_moon', "The moon's phase" } };
    if (c == '') then ui.open[1] = not ui.open[1];
    elseif (c == 'status') then for _, l in ipairs(status_lines()) do say(l); end
    elseif (c == 'report') then
        local lines = status_lines();
        for _, l in ipairs(report.settings(s)) do lines[#lines + 1] = 'setting ' .. l; end
        say(report.run({ name = 'ximap', version = H.version, dir = dir, lines = lines }));
    elseif (c == 'on' or c == 'off') then s.on = c == 'on'; save(); say(s.on and 'On.' or (use_plugin() and 'Off: the plugin draws its map itself.' or 'Off: no map.'));
    elseif (c == 'size') then num('size', "The map's size", 40, 260, true, ' interface units');
    elseif (c == 'pad') then num('pad', 'The padding', 0, 40, true, ' interface units');
    elseif (c == 'height' and v ~= nil and v:lower() == 'square') or c == 'square' then s.square = true; save(); say("The map: square (its height its width).");
    elseif (c == 'height') then if (num('height', "The map's height", 40, 260, true, ' interface units')) then s.square = false; save(); end
    elseif (c == 'radius') then num('radius', "The map's corner radius", 0, math.floor(math.min(s.size, s.square == false and (s.height or s.size) or s.size) / 2), true, ' (half the map: round)');
    elseif (c == 'vignette') then num('vignette', 'The vignette', 0, 1);
    elseif (c == 'frame') then num('window_opacity', "The window's opacity", 0, 1);
    elseif (c == 'text') then num('text_size', 'The text size', 0.4, 2, false, " times the game's");
    elseif (c == 'zonepad') then
        if (tonumber(v) == -1) then s.zone_pad = -1; save(); say("The zone name's padding: the window's.");
        else num('zone_pad', "The zone name's padding", 0, 40, true, ' interface units (-1: the window\'s)'); end
    elseif (c == 'border') then
        local h = v and v:gsub('^#', '') or '';
        if (v == 'off') then s.border = false; save(); say('The border: off.');
        elseif (#h == 6 and hex_color(h)) then s.border = true; s.border_color = h:upper(); save(); say(('The border: %s.'):format(s.border_color));
        else say('The border takes a colour as RRGGBB (as 00ff00), or off.'); end
    elseif (c == 'turn') then
        if (v == 'north' or v == 'me' or v == 'camera') then s.turn = v; save(); say(('The map: %s.'):format(({ north = 'north up', me = 'turned with you', camera = 'turned with the camera' })[v]));
        else say('The map\'s turn takes north, me or camera.'); end
    elseif (c == 'compass' and (v == 'replace' or v == 'keep')) then
        s.replace_compass = v == 'replace'; save(); say(s.replace_compass and "The map: in the game's compass's place, instead of it." or "The game's compass: kept, the map where you put it.");
    elseif (c == 'compass') then
        if (v == 'on' or v == 'off' or v == 'north') then s.compass = v ~= 'off'; s.compass_north = v == 'north'; save(); say(('The compass letters: %s.'):format(({ on = 'all four', north = 'N only', off = 'none' })[v]));
        else say('/xm compass takes on, north or off (the letters), or replace or keep (the game\'s compass).'); end
    elseif (c == 'effect') then
        if (v == 'game' or v == 'fade' or v == 'instant') then s.show_motion = v; save(); say(('Opening and closing: %s.'):format(({ game = "as the game's windows", fade = 'fading', instant = 'at once' })[v]));
        else say('Opening and closing takes game, fade or instant.'); end
    elseif (ONOFF[c] ~= nil) then onoff(ONOFF[c][1], ONOFF[c][2]);
    elseif (c == 'points') then
        if (v == 'dump') then                    -- (a diagnosis: where the map points are, or are not, found)
            local path = dir .. '\\pointsdump.txt';
            local o = track.points_dump(lib, path, zone);
            if (o ~= nil) then for i = 1, math.min(#o, 6) do say(o[i]); end say('Written to ' .. path .. '.'); end
        elseif (v == 'on' or v == 'off') then onoff('map_points', "The game's map points");
        elseif (v == 'size' or v == 'bigsize') then   -- (their icons' size, on the small map or the big one)
            v = args[4];
            if (args[3] == 'size') then num('points_size', "The map points' size", 0.5, 3, false, " (1: a little smaller than the game's map screen's)");
            else num('big_points_size', "The big map's map points' size", 0.5, 3, false, " (1: a little smaller than the game's map screen's)"); end
        else num('points_opacity', "The map points' opacity", 0, 1); end
    elseif (c == 'party' or c == 'trusts') then   -- (the party's dots, and their colour)
        local h = v and v:gsub('^#', '') or '';
        if (v == 'on' or v == 'off') then onoff('trust_dots', "The party's dots");
        elseif (#h == 6 and hex_color(h)) then s.trust_color = h:upper(); save(); say(("The party's dots: %s."):format(s.trust_color));
        else say("/xm party takes on, off or a colour as RRGGBB."); end
    elseif (c == 'zoom') then                    -- (this zone's zoom: a number, or a step in or out)
        local key = tostring(zone or '');
        local z = tonumber(s.zoom[key]) or tonumber(s.default_zoom) or 1;
        if (v == 'in' or v == 'out') then z = z + (v == 'in' and 1 or -1) * (tonumber(s.zoom_step) or 0.1);
        elseif (tonumber(v) ~= nil and tonumber(v) >= 0.1 and tonumber(v) <= 6) then z = tonumber(v);
        else say('/xm zoom takes a number from 0.1 to 6, or in or out (by the zoom step).'); return; end
        z = math.floor(math.max(0.1, math.min(6, z)) * 100 + 0.5) / 100;
        if (zone ~= nil) then s.zoom[key] = z; save(); end
        say(('The zoom in this zone: %.2f.'):format(z));
    elseif (c == 'zoomstep') then num('zoom_step', 'The zoom step', 0.01, 1);
    elseif (c == 'gamemap') then onoff('game_map', "The game's own map (where the plugin draws none, and without it)");
    elseif (c == 'dots') then                    -- (monsters, NPCs or players: shown or not, their colour and opacity)
        local k = v and v:lower();
        local d = k and s.dots[k];
        local w = (args[4] or ''):lower();
        local h = w:gsub('^#', '');
        local usage = '/xm dots takes monsters, npcs or players, then on, off, or a colour as RRGGBB and an opacity from 0 to 1 (as ff0000 0.8).';
        if (d == nil) then say(usage);
        elseif (w == 'on' or w == 'off') then d.shown = w == 'on'; save(); say(('The %s: %s.'):format(k, d.shown and 'shown' or 'not shown'));
        elseif (#h == 6 and hex_color(h)) then
            local a = tonumber(args[5]);
            if (args[5] ~= nil and (a == nil or a < 0 or a > 1)) then say(usage); return; end
            d.color = h:upper(); if (a ~= nil) then d.alpha = a; end save();
            say(('The %s: %s, opacity %s.'):format(k, d.color, tostring(d.alpha or 1)));
        else say(usage); end
    elseif (c == 'title') then
        local t = v == nil and '' or v == 'none' and '' or table.concat(args, ' ', 3):gsub('[^%a ]', '');
        if (v == nil) then say('/xm title takes a word (letters and spaces, up to 23), or none.');
        elseif (#t > 23) then say(('The title takes up to 23 letters and spaces (that one has %d).'):format(#t));
        else s.title = t; save(); say(t == '' and 'The title: none.' or ('The title: %s.'):format(t)); end
    elseif (c == 'perf' and lib ~= nil) then
        lib.mmn_prof(1); perf = { t0 = os.clock(), lua = 0, max = 0, n = 0 };
        say('Measuring for ten seconds: play as usual (open menus, move about).');
    elseif (c == 'big' and lib ~= nil) then big = not big;   -- (the big map, open or closed)
    elseif (c == 'zonetrace' and lib ~= nil) then       -- (a diagnosis: the next zoning's draws in the compass's place)
        local path = dir .. '\\zonetrace.txt';
        if (lib.mmn_zonetrace(path, 0) ~= 0) then say('Tracing the next zoning (40 seconds from it) to ' .. path .. '.'); end
    elseif (c == 'areatrace' and lib ~= nil) then       -- (the same, from now: what is drawn in the compass's place)
        local path = dir .. '\\areatrace.txt';
        if (lib.mmn_zonetrace(path, 1) ~= 0) then say('Tracing the compass\'s place for 40 seconds to ' .. path .. '.'); end
    elseif (c == 'trace' and lib ~= nil) then           -- (a diagnosis: 5 seconds of the plugin's map as read, the big map open)
        local path = dir .. '\\trace.txt';
        if (lib.mmn_trace(path, 600) ~= 0) then say('Tracing the big map for 600 frames (open it, and move) to ' .. path .. '.'); end
    elseif (c == 'list') then                    -- (every setting, or those under a name: /xm list opacity)
        local pre = v and v:lower() or nil;
        local n = 0;
        for _, name in ipairs(setting_names()) do
            if (pre == nil or name:sub(1, #pre) == pre) then
                local t, k = setting_at(name, s, defaults);
                if (t ~= nil) then say(('%s = %s'):format(name, shown(t[k]))); n = n + 1; end
            end
        end
        if (n == 0) then say(('No setting is called %s (%s list: all of them).'):format(tostring(v), H.cmd)); end
    elseif (c == 'get') then
        local t, k = setting_at(v or '', s, defaults);
        if (t == nil) then say(('%s get takes a setting\'s name (%s list shows them).'):format(H.cmd, H.cmd));
        else say(('%s = %s'):format(v, shown(t[k]))); end
    elseif (c == 'set') then                     -- (/xm set <name> <value>: on or off, a number, a word or the rest as text)
        local t, k, d = setting_at(v or '', s, defaults);
        local w = table.concat(args, ' ', 4);
        local ok, val = false, nil;
        if (t == nil) then say(('%s set takes a setting\'s name, then its value (%s list shows them).'):format(H.cmd, H.cmd)); return; end
        if (type(d) == 'boolean') then
            local l = w:lower(); ok = l == 'on' or l == 'off' or l == 'true' or l == 'false'; val = l == 'on' or l == 'true';
        elseif (type(d) == 'number') then
            local r = range_of(v);
            val = tonumber(w);
            ok = r ~= nil and val ~= nil and val == val and val >= r[1] and val <= r[2] and (not r.int or val == math.floor(val));
        else
            val = w; ok = w ~= '';
            local ch = CHOICES[k];
            if (ok and ch ~= nil) then ok = false; for _, x in ipairs(ch) do if (x == w:lower()) then ok = true; val = x; end end end
        end
        if (not ok) then
            local r = type(d) == 'number' and range_of(v) or nil;
            local what = type(d) == 'boolean' and 'on or off' or r and ('%s from %s to %s'):format(r.int and 'a whole number' or 'a number', tostring(r[1]), tostring(r[2]))
                or CHOICES[k] and table.concat(CHOICES[k], ', ') or 'some text';
            say(('%s takes %s.'):format(v, what)); return;
        end
        t[k] = val; save(); sent = {}; control.resend();
        say(('%s = %s'):format(v, shown(val)));
    elseif (c == 'reset') then                   -- (/xm reset <name>: its default; /xm reset all: every one)
        if (v == 'all') then
            for _, name in ipairs(setting_names()) do local t, k, d = setting_at(name, s, defaults); if (t ~= nil) then t[k] = d; end end
            save(); sent = {}; control.resend(); say('Every setting back to its default (the zones\' zooms kept).');
        else
            local t, k, d = setting_at(v or '', s, defaults);
            if (t == nil) then say(('%s reset takes a setting\'s name, or all.'):format(H.cmd)); return; end
            t[k] = d; save(); sent = {}; control.resend(); say(('%s = %s (its default)'):format(v, shown(d)));
        end
    elseif (c == 'help') then
        say(('%s status | report | on | off | big | zoom <n> | in | out | dots <kind> on | off | <RRGGBB> [opacity] | turn north | me | camera | compass replace | keep | on | north | off'):format(H.cmd));
        say(('Every setting: %s list [name], %s get <name>, %s set <name> <value>, %s reset <name> | all.'):format(H.cmd, H.cmd, H.cmd, H.cmd));
    else say('/xm, /xm status, /xm report, /xm on | off,/xm size <n>, /xm height <n> | square, /xm pad <n>, /xm title <word> | none, /xm radius <n>, /xm vignette <0..1>, /xm border <RRGGBB> | off, /xm turn north | me | camera, /xm buttons on | off, /xm compass on | north | off | replace | keep, /xm frame <0..1>, /xm text <0.4..2>, /xm effect game | fade | instant, /xm time on | off, /xm place on | off, /xm moon on | off, /xm zone on | off, /xm zonepad <n> | -1, /xm zonewrap on | off, /xm trackdist on | off, /xm target on | off, /xm points on | off | <0..1> | size <n> | bigsize <n>, /xm follow on | off, /xm party on | off | <RRGGBB>, /xm update on | off | now, /xm shiftdrag on | off, /xm perf, /xm big'); end
end

-- (for the tests: every setting's name, its range, the defaults)
app._names, app._range, app._defaults = setting_names, range_of, defaults;

return app;
