--[[
* ximap - the settings window (/xm), in tabs: Window (its place, size, padding, look), Contents (what is in
* it), Map (zoom, edge, compass, dots: the Minimap plugin's settings through its commands), Big map, Showing (how and when),
* Status. Resizable; its size is remembered by ImGui.
--]]

require 'common';
local imgui = require 'imgui';

local ui = T{ open = { false } };


-- a hovered setting's tooltip: each sentence on a line of its own, wrapped at about 24 characters' widths
local function tip(t)
    if (not imgui.IsItemHovered()) then return; end
    local fs = imgui.GetFontSize();
    imgui.BeginTooltip();
    imgui.PushTextWrapPos((type(fs) == 'number' and fs or 13) * 24);
    imgui.TextUnformatted((t:gsub('([%.%?!]) +([%u%d])', '%1\n%2')));   -- (a sentence ends, the next begins)
    imgui.PopTextWrapPos();
    imgui.EndTooltip();
end
local function int_slider(label, v, lo, hi, fmt)
    local c = { v };
    local ch = imgui.SliderInt(label, c, lo, hi, fmt or '%d');
    return ch, c[1];
end
local function on_off(b) return b and 1 or 0; end

-- the plugin's settings as minimap.ini has them (read when the window opens, kept as they are changed here)
local ini = nil;
local function main_val(k, d) return ini and ini.main and tonumber(ini.main[k]) or d; end
local function ent_val(sec, k, d) return ini and ini[sec] and tonumber(ini[sec][k]) or d; end
local function set_ini(sec, k, v) if (ini ~= nil) then ini[sec] = ini[sec] or T{}; ini[sec][k] = tostring(v); end end

-- env: s (settings), save(), status (from the DLL), k (screen pixels a UI texel), zone, plugin, version, rules,
-- resend, status_lines, hex_color, run (a command, as typed)
local HEAD = { 0.95, 0.80, 0.45, 1.0 };          -- (sections' titles: the game's gold)
-- sizes in ImGui's default font's pixels (13), scaled with the font (another addon, imguiscale, may scale ImGui)
local function em(v) local fs = imgui.GetFontSize(); return v * ((type(fs) == 'number' and fs > 0) and fs / 13 or 1); end
local function W() return em(210); end            -- (sliders' and inputs' width)
local function head(name) imgui.Spacing(); imgui.TextColored(HEAD, name); imgui.Separator(); imgui.Spacing(); end
local function note(t) imgui.PushTextWrapPos(0); imgui.TextDisabled(t); imgui.PopTextWrapPos(); end
local function check(label, v, t) local c = { v == true }; local ch = imgui.Checkbox(label, c); tip(t); return ch, c[1]; end
local function fslider(label, v, lo, hi, fmt, t)
    local c = { v }; imgui.PushItemWidth(W()); local ch = imgui.SliderFloat(label, c, lo, hi, fmt or '%.2f'); imgui.PopItemWidth(); tip(t); return ch, c[1];
end
local function islider(label, v, lo, hi, t)
    imgui.PushItemWidth(W()); local ch, nv = int_slider(label, v, lo, hi, '%d'); imgui.PopItemWidth(); tip(t); return ch, nv;
end
local function radios(id, cur, opts, t)               -- (one choice of several, on a line)
    for i, o in ipairs(opts) do
        if (i > 1) then imgui.SameLine(); end
        if (imgui.RadioButton(o[2] .. '##' .. id .. o[1], cur == o[1])) then return o[1]; end
        tip(t);
    end
    return nil;
end
local function px(env, v) imgui.SameLine(); imgui.TextDisabled(('%d px'):fmt(math.floor(v * env.k + 0.5))); end
local function tab(name) return imgui.BeginTabItem(name); end
-- a controller button's name (XInput's), and a key's, from its virtual-key code
local PAD = { [0] = 'D-pad up', 'D-pad down', 'D-pad left', 'D-pad right', 'Start', 'Back', 'Left stick', 'Right stick', 'LB', 'RB', [12] = 'A', 'B', 'X', 'Y' };
local VK = { [0x08] = 'Backspace', [0x09] = 'Tab', [0x0D] = 'Enter', [0x13] = 'Pause', [0x14] = 'Caps Lock', [0x20] = 'Space',
    [0x21] = 'Page Up', [0x22] = 'Page Down', [0x23] = 'End', [0x24] = 'Home', [0x25] = 'Left', [0x26] = 'Up', [0x27] = 'Right',
    [0x28] = 'Down', [0x2C] = 'Print Screen', [0x2D] = 'Insert', [0x2E] = 'Delete', [0x6A] = 'Numpad *', [0x6B] = 'Numpad +',
    [0x6D] = 'Numpad -', [0x6E] = 'Numpad .', [0x6F] = 'Numpad /', [0x90] = 'Num Lock', [0x91] = 'Scroll Lock', [0xBA] = ';',
    [0xBB] = '=', [0xBC] = ',', [0xBD] = '-', [0xBE] = '.', [0xBF] = '/', [0xC0] = '`', [0xDB] = '[', [0xDC] = '\\', [0xDD] = ']', [0xDE] = '\'' };
local function vk_name(c)
    if (c == 0) then return 'none'; end
    if ((c >= 0x30 and c <= 0x39) or (c >= 0x41 and c <= 0x5A)) then return string.char(c); end
    if (c >= 0x60 and c <= 0x69) then return 'Numpad ' .. (c - 0x60); end
    if (c >= 0x70 and c <= 0x87) then return 'F' .. (c - 0x6F); end
    return VK[c] or ('0x%02X'):fmt(c);
end

local function tab_window(env, s)
    head('Place');
    local ch, v = check('Replace the game\'s compass##xm_replace', s.replace_compass,
        'Hide the game\'s compass and its line, and put this window in their place, docked as the game docks its windows. It shows when the compass would (never in cutscenes), whatever "When the map shows" says.');
    if (ch) then s.replace_compass = v; env.save(); end
    local cw, chh = env.status.cw, env.status.ch;
    local mh = s.square == false and (s.height or s.size) or s.size;
    if (s.replace_compass) then
        note('Docked where the compass is: its place is set by the game.');
    elseif (cw > 0) then
        ch, v = islider('Left##xm_x', s.x, 0, math.max(0, cw - s.size), 'The map\'s left edge, in the game\'s interface units.');
        if (ch) then s.x = v; env.save(); end
        ch, v = islider('Top##xm_y', s.y, 0, math.max(0, chh - mh), 'The map\'s top edge, in the game\'s interface units.');
        if (ch) then s.y = v; env.save(); end
        note('Or drag the map: it can be dragged while this window is open.');
        ch, v = check('Shift + drag to move it any time##xm_shiftdrag', s.shift_drag, 'With this window closed: hold Shift and drag the map to move it. The game does not see that click.');
        if (ch) then s.shift_drag = v; env.save(); end
    end

    head('Size');
    ch, v = check('Square (1:1)##xm_square', s.square ~= false, 'As tall as wide. Untick for a rectangle, with a height of its own.');
    if (ch) then s.square = v; if (not v and not s.height) then s.height = s.size; end env.save(); end
    ch, v = islider((s.square ~= false and 'Size' or 'Width') .. '##xm_size', s.size, 40, 260, 'The map, in the game\'s interface units. The window grows around it; its lines and title stay the game\'s size.');
    if (ch) then s.size = v; env.save(); end
    px(env, s.size);
    if (s.square == false) then
        ch, v = islider('Height##xm_height', s.height or s.size, 40, 260, 'The map\'s height, apart from its width.');
        if (ch) then s.height = v; env.save(); end
        px(env, s.height or s.size);
    end

    head('Padding');
    ch, v = islider('Padding##xm_pad', s.pad, 0, 40, 'Room between the map and the window\'s edge, on every side.');
    if (ch) then s.pad = v; env.save(); end
    ch, v = check('Each side separately##xm_padsown', s.pads_own, 'Set the left, right, top and bottom apart, and the room between the map and the rows under it.');
    if (ch) then
        s.pads_own = v;
        if (v) then s.pads = s.pads or T{}; for _, k in ipairs({ 'left', 'top', 'right', 'bottom', 'under' }) do s.pads[k] = s.pads[k] or s.pad; end end
        env.save();
    end
    if (s.pads_own) then
        imgui.Indent();
        for _, p in ipairs({ { 'left', 'Left' }, { 'right', 'Right' }, { 'top', 'Top' }, { 'bottom', 'Bottom', 'Below the last row under the map (or the map).' },
                             { 'under', 'Under the map', 'Between the map and the rows under it (day and time, place, buttons).' } }) do
            local pc, pv = islider(p[2] .. '##xm_pad_' .. p[1], s.pads[p[1]] or s.pad, 0, 40, p[3] or ('The window\'s padding at the ' .. p[1] .. '.'));
            if (pc) then s.pads[p[1]] = pv; env.save(); end
        end
        imgui.Unindent();
    end

    head('Look');
    local t = { s.title };
    imgui.PushItemWidth(W());
    if (imgui.InputText('Title##xm_title', t, 24)) then s.title = t[1]:gsub('[^%a ]', ''); env.save(); end
    imgui.PopItemWidth();
    tip('In the game\'s window-title letters (A to Z). Leave it empty for none.');
    ch, v = fslider('Window opacity##xm_wopacity', s.window_opacity or 1, 0, 1, '%.2f',
        'The window itself (its background, frame and title), apart from the map, the buttons and the text. 0: no window, only what is in it.');
    if (ch) then s.window_opacity = v; env.save(); end
end

local function tab_contents(env, s)
    head('Under the map');
    local ch, v = check('Day and time##xm_ltime', s.label_time, 'The day\'s orb and the time, as under the game\'s compass.');
    if (ch) then s.label_time = v; env.save(); end
    imgui.SameLine();
    ch, v = check('Where you are##xm_lplace', s.label_place, 'Your place on the map\'s grid, such as (K-7).');
    if (ch) then s.label_place = v; env.save(); end
    imgui.SameLine();
    ch, v = check('Moon phase##xm_lmoon', s.label_moon, 'The moon after the time: a small moon lit as it is, and how full (100%: full, 0%: new). Lit on the right while waxing.');
    if (ch) then s.label_moon = v; env.save(); end
    ch, v = check('Zoom buttons##xm_buttons', s.buttons ~= false, 'A minus and a plus at the right of the bottom row. The mouse wheel over the map zooms either way.');
    if (ch) then s.buttons = v; env.save(); end
    if (s.buttons ~= false) then
        imgui.Indent();
        ch, v = fslider('Button sounds##xm_sgain', s.sound_gain, 0, 1, '%.2f', 'Their click and hover, of the game\'s sound-effect volume (1: as loud as the game\'s own buttons; 0: none).');
        if (ch) then s.sound_gain = v; env.save(); end
        imgui.Unindent();
    end
    if (s.replace_compass) then note('Replacing the compass, the day, time and place are always shown.'); end

    head('Above the map');
    ch, v = check('Zone name##xm_zname', s.zone_name, 'The zone\'s name, in a row above the map.');
    if (ch) then s.zone_name = v; env.save(); end
    ch, v = check('Weather##xm_weather', s.label_weather ~= false, "The weather's icon, as the game's compass shows it, left of the zone's name (in that row even with the name off). None in clear weather.");
    if (ch) then s.label_weather = v; env.save(); end
    if (s.zone_name) then
        imgui.Indent();
        ch, v = check('Wrap a long name##xm_zwrap', s.zone_wrap, 'Too long for the window: on up to three lines, broken at its spaces or after a dash. Off (or one long word): cut with "...".');
        if (ch) then s.zone_wrap = v; env.save(); end
        ch, v = islider('Padding##xm_zpad', (s.zone_pad or -1) >= 0 and s.zone_pad or s.pad, 0, 40, 'Room above the name and below it (at least 7 with a title). Until moved, the window\'s padding.');
        if (ch) then s.zone_pad = v; env.save(); end
        imgui.Unindent();
    end

    head('Text');
    ch, v = fslider('Text size##xm_textsize', s.text_size or 1, 0.4, 2, '%.2f',
        'All the window\'s text (day and time, place, zone, tracked target). 1: the game\'s own size. It never grows with a wider window, and shrinks only when a line does not fit.');
    if (ch) then s.text_size = v; env.save(); end
end

local function tab_map(env, s, plugin)
    if (not plugin.loaded()) then imgui.TextDisabled("The Minimap plugin is not loaded: ximap draws the game's own maps (those you hold)."); end
    head('Zoom and turning');
    local ch, v = fslider('Zoom in this zone##xm_zoom', tonumber(env.zone and s.zoom[tostring(env.zone)]) or tonumber(s.default_zoom) or 1, 0.1, 6.0, '%.2f',
        'Remembered for each zone. The zoom buttons and the mouse wheel over the map change it too.');
    if (ch) then
        set_ini('main', 'zoom', v);             -- (the addon sends the plugin its zoom)
        if (env.zone ~= nil) then s.zoom[tostring(env.zone)] = v; env.save(); end
    end
    ch, v = fslider('Zoom step##xm_zstep', tonumber(s.zoom_step) or 0.1, 0.01, 1.0, '%.2f', 'How much one press of a zoom button, or one turn of the mouse wheel, zooms.');
    if (ch) then s.zoom_step = v; env.save(); end
    imgui.Text('Turn the map:');
    local r = radios('xm_turn_', s.turn, { { 'north', 'North up' }, { 'me', 'With me' }, { 'camera', 'With the camera' } },
        'North always up; turned as your character faces; or turned with the camera.');
    if (r ~= nil) then s.turn = r; env.save(); end

    head('Edge');
    local mh = s.square == false and (s.height or s.size) or s.size;
    ch, v = islider('Corner radius##xm_radius', s.radius, 0, math.floor(math.min(s.size, mh) / 2), 'Rounded corners. At its largest the map is a circle (or, as a rectangle, a pill); the window stays square.');
    if (ch) then s.radius = v; env.save(); end
    ch, v = fslider('Vignette##xm_vig', s.vignette, 0, 1, '%.2f', 'Darker toward the map\'s edge, inside it. 0: none.');
    if (ch) then s.vignette = v; env.save(); end
    ch, v = check('Border##xm_border', s.border, 'A line around the map.');
    if (ch) then s.border = v; env.save(); end
    if (s.border) then
        imgui.Indent();
        local hx = { s.border_color };
        imgui.PushItemWidth(em(110));
        if (imgui.InputText('Colour (hex)##xm_bcol', hx, 10)) then
            s.border_color = hx[1]:gsub('^#', ''):upper();
            if (env.hex_color(s.border_color)) then env.save(); end
        end
        imgui.PopItemWidth();
        tip('RRGGBB, or AARRGGBB with its opacity first.');
        ch, v = fslider('Width##xm_bw', s.border_width, 0.25, 4, '%.2f', 'In the game\'s interface units.');
        if (ch) then s.border_width = v; env.save(); end
        imgui.Unindent();
    end

    head('Compass and tracking');
    ch, v = check('Compass letters (N E S W)##xm_compass', s.compass, 'The compass\'s letters on the map\'s edge, turning with the map.');
    if (ch) then s.compass = v; env.save(); end
    if (s.compass) then
        imgui.SameLine();
        ch, v = check('North only##xm_cnorth', s.compass_north, 'Only the N.');
        if (ch) then s.compass_north = v; env.save(); end
        imgui.Indent();
        ch, v = fslider('Letter size##xm_csize', s.compass_size or 1, 0.5, 3, '%.2f', '1: the size of the game\'s compass\'s own.');
        if (ch) then s.compass_size = v; env.save(); end
        imgui.Unindent();
    end
    ch, v = fslider('Tracking marker size##xm_tsize', s.track_size or 1, 0.5, 3, '%.2f', 'The marker for the target you track (Wide Scan). 1: the size of the game\'s compass\'s own.');
    if (ch) then s.track_size = v; env.save(); end
    ch, v = check('Distance to the tracked target##xm_tdist', s.track_distance ~= false, 'Beside its name in the window, in yalms: from where the game draws the target while it is near, else from where its tracking says it is.');
    if (ch) then s.track_distance = v; env.save(); end
    ch, v = check('Mark the current target##xm_tgt', s.target_mark ~= false, 'The target you have selected, marked on the maps with the cursor the game shows over it in the field: its tip on the target, or on the map\'s edge toward it when it is further than the map shows.');
    if (ch) then s.target_mark = v; env.save(); end
    if (s.target_mark ~= false) then
        imgui.Indent();
        ch, v = fslider('Size##xm_tgtsize', s.target_size or 1, 0.5, 3, '%.2f', 'The target\'s cursor on the maps. 1: half the size of the one the game shows over it.');
        if (ch) then s.target_size = v; env.save(); end
        imgui.Unindent();
    end
    ch, v = check("The game's map points##xm_points", s.map_points ~= false, 'Home points, survival guides, zone changes, waypoints, beginners\' points and the arrows to other floors, with the icons the game\'s map screen shows them with: those of the map you are on. Placed once the map\'s scale is learned (walk a few yalms in a new zone).');
    if (ch) then s.map_points = v; env.save(); end
    if (s.map_points ~= false) then
        imgui.Indent();
        ch, v = fslider('Point icon size##xm_psize', s.points_size or 1, 0.5, 3, '%.2f', 'The small map\'s (the big map has its own, under Big map). 1: a little smaller than the game\'s map screen\'s.');
        if (ch) then s.points_size = v; env.save(); end
        ch, v = fslider('Point icon opacity##xm_palpha', s.points_opacity or 1, 0, 1, '%.2f', '1: solid, as the game\'s map screen draws them.');
        if (ch) then s.points_opacity = v; env.save(); end
        imgui.Unindent();
    end

    ch, v = check("Live position on the game's map##xm_follow", s.map_follow ~= false, "The game's own map screen (Commands > Map) shows where you were when you opened it. On: your marker there moves as you do (auto-run, say).");
    if (ch) then s.map_follow = v; env.save(); end

    head('Dots');
    ch, v = check("The game's map dots##xm_gamedots", s.game_dots ~= false, "Monsters, NPCs and players as the game's map screen shows them: its red, green and blue orbs (in HD with xihdui). Which is which by the colours below. Off: the plugin's own dots, in those colours.");
    if (ch) then s.game_dots = v; env.save(); end
    imgui.TextDisabled('My arrow');
    local pa = radios('xm_parrow_', s.player_arrow or 'plugin', { { 'plugin', "The Minimap plugin's" }, { 'game', "The game's map screen's" } },
        "Your marker on both maps: the plugin's arrow, or the game's map screen's (a red orb, an arrow on its edge pointing as you face; in HD with xihdui).");
    if (pa ~= nil) then s.player_arrow = pa; env.save(); end
    ch, v = fslider('Dot size##xm_dotk', s.dot_size or 1, 0.5, 3, '%.2f', 'Monsters, NPCs and players on the map. 1: the plugin\'s size.');
    if (ch) then s.dot_size = v; env.save(); end
    ch, v = check('Dot outline##xm_dotol', (s.dot_outline or 0) > 0, 'A thin dark line round each dot\'s edge, so it stands out on any part of the map; the dot keeps its own colour.');
    if (ch) then s.dot_outline = v and 1 or 0; env.save(); end
    ch, v = fslider('My arrow size##xm_arrowk', s.arrow_size or 1, 0.5, 3, '%.2f', 'Your own arrow. 1: the plugin\'s size.');
    if (ch) then s.arrow_size = v; env.save(); end
    if (plugin.loaded()) then                   -- (the plugin's own: the game's maps, ximap's, are those you hold)
        ch, v = check('Hide maps I have not found##xm_hide', main_val('hide_unknown_maps', 0) == 1, 'Until you have a zone\'s map: an empty grid in its place, with your arrow, the dots and the compass letters. The window stays.');
        if (ch) then set_ini('main', 'hide_unknown_maps', on_off(v)); plugin.command(('/minimap hideunknown %d'):fmt(on_off(v))); end
    end
    for _, e in ipairs({ { 'monsters', 'Monsters' }, { 'npcs', 'NPCs' }, { 'players', 'Players' } }) do
        local d = s.dots[e[1]];
        local h = tonumber(tostring(d.color), 16) or 0;
        local c = { math.floor(h / 65536) % 256 / 255, math.floor(h / 256) % 256 / 255, h % 256 / 255, d.alpha or 1 };
        if (imgui.ColorEdit4('##xm_c_' .. e[1], c, ImGuiColorEditFlags_NoInputs or 32)) then
            d.color = ('%02X%02X%02X'):fmt(math.floor(c[1] * 255 + 0.5), math.floor(c[2] * 255 + 0.5), math.floor(c[3] * 255 + 0.5));
            d.alpha = math.floor(c[4] * 100 + 0.5) / 100; env.save();
        end
        tip('Their colour.');
        imgui.SameLine();
        ch, v = check(e[2] .. '##xm_v_' .. e[1], d.shown ~= false, 'Shown on the map or not.');
        if (ch) then d.shown = v; env.save(); end
    end
    do                                           -- (the trusts: ximap's own kind, the plugin drawing them as NPCs)
        local h = tonumber(tostring(s.trust_color or 'B4F0F0'), 16) or 0xB4F0F0;
        local c = { math.floor(h / 65536) % 256 / 255, math.floor(h / 256) % 256 / 255, h % 256 / 255 };
        if (imgui.ColorEdit3('##xm_c_trusts', c, ImGuiColorEditFlags_NoInputs or 32)) then
            s.trust_color = ('%02X%02X%02X'):fmt(math.floor(c[1] * 255 + 0.5), math.floor(c[2] * 255 + 0.5), math.floor(c[3] * 255 + 0.5)); env.save();
        end
        tip('Their colour (by default the pale blue of party members\' names).');
        imgui.SameLine();
        ch, v = check('Party and trusts##xm_v_trusts', s.trust_dots ~= false, 'Your party and alliance on the map, players and trusts, in a colour of their own (the plugin draws trusts as NPCs and players as players). Off: not shown.');
        if (ch) then s.trust_dots = v; env.save(); end
    end
    imgui.Spacing();
    imgui.TextDisabled('Opacity');
    for _, o in ipairs({ { 'map', 'Map' }, { 'arrow', 'My arrow' }, { 'monsters', 'Monsters' }, { 'npcs', 'NPCs' }, { 'players', 'Players' }, { 'trusts', 'Party and trusts' } }) do
        ch, v = fslider(o[2] .. '##xm_o_' .. o[1], s.opacity[o[1]] or 1, 0, 1, '%.2f', 'How see-through, 0 to 1 (the window\'s own is under Window).');
        if (ch) then s.opacity[o[1]] = v; env.save(); env.resend(); end
    end
end

local function tab_big(env, s)
    note('A large map in the middle of the screen, over everything, with no window: play on underneath it. The small map stays as it is; the big one shows whatever hides the small one, but not on the game\'s own map screen.');

    head('Opening it');
    local ch, v = check('With a key or button##xm_bigbind', s.big_bind ~= false, 'The game does not see that key or button: with Start, the log-out window does not open.');
    if (ch) then s.big_bind = v; env.save(); end
    local label = ui.capture and 'Press a key or button (Esc: none)'
        or ((s.big_pad or -1) >= 0 and ('Button: ' .. (PAD[s.big_pad] or tostring(s.big_pad))) or ('Key: ' .. vk_name(s.big_key or 0)));
    if (imgui.Button(label .. '##xm_bigkey', { W(), 0 })) then ui.capture = not ui.capture; end
    tip('Click, then press a key or a controller button. A key still reaches the chat line while you type.');
    imgui.SameLine();
    if (imgui.Button('Open / close##xm_bigopen') and env.run) then env.run('/xm big'); end
    tip('As /xm big.');
    note('The mouse wheel over it zooms it, apart from the small map; its zoom is kept for each zone.');

    head('Look');
    ch, v = fslider('Opacity##xm_bigop', s.big_opacity or 0.85, 0.1, 1, '%.2f', 'How see-through the big map is. 1: solid.');
    if (ch) then s.big_opacity = v; env.save(); end
    local bt = radios('xm_bigturn_', s.big_turn or 'north', { { 'north', 'North up' }, { 'camera', 'Turned with the camera' } },
        'North up, or turned as the camera faces (its facing up). The squares round it follow either way.');
    if (bt ~= nil) then s.big_turn = bt; env.save(); end
    ch, v = fslider('Vignette##xm_bigvig', s.big_vignette or 0, 0, 1, '%.2f', "Darkening toward the big map's edges. 0: none.");
    if (ch) then s.big_vignette = v; env.save(); end

    head('Dots and my arrow');
    ch, v = fslider('Dot size##xm_bigdotk', s.big_dot_size or 1, 0.25, 3, '%.2f', "The big map's dots. 1: as the small map's at 1.");
    if (ch) then s.big_dot_size = v; env.save(); end
    ch, v = check('Dot outline##xm_bigdotol', (s.big_dot_outline or 1) > 0, "A thin dark line round the edge of each of the big map's dots; the dot keeps its own colour.");
    if (ch) then s.big_dot_outline = v and 1 or 0; env.save(); end
    ch, v = fslider('My arrow size##xm_bigarrowk', s.big_arrow_size or 1, 0.25, 3, '%.2f', "Your arrow on the big map (the plugin's, or the map screen's: Map, My arrow). 1: as the small map's at 1.");
    if (ch) then s.big_arrow_size = v; env.save(); end
    ch, v = fslider('Point icon size##xm_bigpsize', s.big_points_size or 1, 0.5, 3, '%.2f', "The game's map points on the big map (home points' crystals, survival guides, zone changes...). 1: as the small map's at 1.");
    if (ch) then s.big_points_size = v; env.save(); end

    head('Squares round it');
    ch, v = check('Shown##xm_biggrid', s.big_grid ~= false, "A band round the big map split at the map's squares, each with its letter (A to O) or number (1 to 15), so you can read a place's square at a glance. Turned, the squares lean as the map's lines do.");
    if (ch) then s.big_grid = v; env.save(); end
    if (s.big_grid ~= false) then
        ch, v = check("Where you lack the map##xm_biggridnomap", s.big_grid_nomap ~= false, "In a zone whose map you don't have, the band round the grid too: the grid is then the game's own squares for the zone, so their letters and numbers are the ones the game names.");
        if (ch) then s.big_grid_nomap = v; env.save(); end
        local bl = radios('xm_bigband_', s.big_band or 'parchment', { { 'parchment', 'Parchment' }, { 'dark', 'Dark' } },
            "The band's colours: the map's own parchment, or dark as the game's windows.");
        if (bl ~= nil) then s.big_band = bl; env.save(); end
        ch, v = check('Border##xm_bigbandb', s.big_band_border ~= false, 'A thin line round the band, along the map\'s edge and at each square.');
        if (ch) then s.big_band_border = v; env.save(); end
    end
end

local function tab_showing(env, s)
    head('Opening and closing');
    local r = radios('xm_smotion_', s.show_motion or 'game', { { 'game', 'As the game\'s windows' }, { 'fade', 'Fade' }, { 'instant', 'At once' } },
        'With the game\'s Window Effect on (Config > Windows > Shared): grow and shrink as the game\'s windows do, fade (replacing the compass: as the compass does), or come and go at once.');
    if (r ~= nil) then s.show_motion = r; env.save(); end
    note('With the game\'s Window Effect off, or the window\'s opacity at 0, it comes and goes at once.');

    head('When the map shows');
    if (s.replace_compass) then
        note('Replacing the compass, it shows whenever the game shows its compass: these do not apply.');
    else
        note('While this settings window is open the map always shows; these apply once it is closed.');
    end
    for _, rr in ipairs(env.rules) do
        local c = { s.show_when[rr[1]] == true };
        if (imgui.Checkbox(rr[2] .. '##xm_w_' .. rr[1], c)) then s.show_when[rr[1]] = c[1]; env.save(); end
    end
end

local function tab_status(env)
    head('What ximap is doing');
    -- (every line, as /xm status all; unformatted: ImGui's Text reads its text as a printf format, and a line can hold a %)
    for _, line in ipairs(env.status_lines()) do imgui.PushTextWrapPos(0); imgui.TextUnformatted(line); imgui.PopTextWrapPos(); end
    head('Performance');
    if (imgui.Button('Measure for ten seconds##xm_perf') and env.run) then env.run('/xm perf'); end
    tip('Its time a frame (the DLL\'s and the addon\'s), said in the chat log after ten seconds. Play as usual meanwhile.');
end

-- the settings saved once a change is done (a slider let go, a text field left), not at each step of it
local pending, real_save = false, nil;
local function flush(force)
    if (pending and real_save ~= nil and (force or not imgui.IsAnyItemActive())) then pending = false; real_save(); end
end
-- (at unload: a change still being made saved now)
function ui.flush() flush(true); end
function ui.draw(env)
    if (not ui.open[1]) then ini = nil; flush(true); return; end
    real_save = env.save;
    env = setmetatable({ save = function () pending = true; end }, { __index = env });
    local s, plugin = env.s, env.plugin;
    if (ini == nil) then ini = plugin.read_ini() or T{}; end
    imgui.SetNextWindowSize({ em(470), em(600) }, ImGuiCond_FirstUseEver or 4);
    if (imgui.Begin(('ximap %s###xm_settings'):fmt(env.version), ui.open, ImGuiWindowFlags_NoCollapse or 0)) then
        if (imgui.BeginTabBar('##xm_tabs')) then
            if (tab('Window')) then tab_window(env, s); imgui.EndTabItem(); end
            if (tab('Contents')) then tab_contents(env, s); imgui.EndTabItem(); end
            if (tab('Map')) then tab_map(env, s, plugin); imgui.EndTabItem(); end
            if (tab('Big map')) then tab_big(env, s); imgui.EndTabItem(); end
            if (tab('Showing')) then tab_showing(env, s); imgui.EndTabItem(); end
            if (tab('Status')) then tab_status(env); imgui.EndTabItem(); end
            imgui.EndTabBar();
        end
    end
    imgui.End();
    ui.drag(env);
    flush(false);
end

-- the map, dragged where it should be: a see-through ImGui window over it while the settings window is open (not
-- while it replaces the compass: its place is the compass's), its hint in the middle, wrapped to fit
local dragging = false;
local function num(v, d) if (type(v) == 'number') then return v; elseif (type(v) == 'table') then return v[1] or v.x or d; end return d; end
function ui.drag(env)
    if (env.status.cw == 0 or env.s.replace_compass) then return; end
    local s, k = env.s, env.k;
    local px, py, w, h = s.x * k, s.y * k, s.size * k, (s.square == false and (s.height or s.size) or s.size) * k;
    if (not dragging) then imgui.SetNextWindowPos({ px, py }, ImGuiCond_Always or 1); end
    imgui.SetNextWindowSize({ w, h }, ImGuiCond_Always or 1);
    imgui.SetNextWindowBgAlpha(0.25);
    local minsz = ImGuiStyleVar_WindowMinSize ~= nil;   -- (its size the map's, however small, whatever ImGui's scale)
    if (minsz) then imgui.PushStyleVar(ImGuiStyleVar_WindowMinSize, { 1, 1 }); end
    local flags = bit.bor(ImGuiWindowFlags_NoTitleBar or 1, ImGuiWindowFlags_NoResize or 2, ImGuiWindowFlags_NoScrollbar or 8,
        ImGuiWindowFlags_NoSavedSettings or 256, ImGuiWindowFlags_NoCollapse or 32);
    local open = imgui.Begin('##xm_drag', nil, flags);
    if (minsz) then imgui.PopStyleVar(); end
    if (open) then
        local lines, line = {}, '';
        for word in ('Drag to move the map'):gmatch('%S+') do   -- (wrapped at its spaces to the map's width)
            local try = line == '' and word or (line .. ' ' .. word);
            if (line ~= '' and num(imgui.CalcTextSize(try), 0) > w - 8) then lines[#lines + 1] = line; line = word; else line = try; end
        end
        lines[#lines + 1] = line;
        local lh = num(imgui.GetTextLineHeightWithSpacing(), 16);
        local y0 = math.max(0, (h - #lines * lh) / 2);
        for i, l in ipairs(lines) do
            imgui.SetCursorPos({ math.max(0, (w - num(imgui.CalcTextSize(l), 0)) / 2), y0 + (i - 1) * lh });
            imgui.Text(l);
        end
        dragging = imgui.IsWindowFocused() and imgui.IsMouseDown(0);
        local wx, wy = imgui.GetWindowPos();
        local nx, ny = math.floor(wx / k + 0.5), math.floor(wy / k + 0.5);
        if (dragging and (nx ~= s.x or ny ~= s.y)) then s.x = nx; s.y = ny; env.save(); end
    end
    imgui.End();
end

return ui;
