--[[
* minimapnative - the settings window (/mmn): the window around the map, the map itself (the Minimap plugin's
* settings, through its commands), and when it shows. Resizable; its size is remembered by ImGui.
--]]

require 'common';
local imgui = require 'imgui';

local ui = T{ open = { false } };


local function section(name) imgui.Spacing(); imgui.TextDisabled(name); imgui.Separator(); end
local function tip(t) if (imgui.IsItemHovered()) then imgui.SetTooltip(t); end end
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
-- resend, status_lines, hex_color
function ui.draw(env)
    if (not ui.open[1]) then ini = nil; return; end
    local s, plugin = env.s, env.plugin;
    if (ini == nil) then ini = plugin.read_ini() or T{}; end
    imgui.SetNextWindowSize({ 460, 560 }, ImGuiCond_FirstUseEver or 4);
    if (imgui.Begin(('minimapnative %s###mmn_settings'):fmt(env.version), ui.open, ImGuiWindowFlags_NoCollapse or 0)) then
        section('The window');
        local rc = { s.replace_compass == true };
        if (imgui.Checkbox('Replace the game\'s compass##mmn_replace', rc)) then s.replace_compass = rc[1]; env.save(); end
        tip('The game\'s compass and the line under it are hidden, and this window takes their place: docked where the compass was as the game docks its windows, with the day, time and place in it; shown whenever the game shows its compass, never in cutscenes. It overrides the placement and "When the map shows".');
        if (s.replace_compass) then imgui.TextDisabled('(Replacing the compass: place and "When the map shows" are set by it.)'); end
        imgui.Text('Opens and closes:');
        for _, m in ipairs({ { 'game', 'As the game\'s windows' }, { 'fade', 'Fades' }, { 'instant', 'At once' } }) do
            imgui.SameLine();
            if (imgui.RadioButton(m[2] .. '##mmn_smotion_' .. m[1], (s.show_motion or 'game') == m[1])) then s.show_motion = m[1]; env.save(); end
        end
        tip('With the game\'s Window Effect on (Config > Windows > Shared): the window grows from its middle and shrinks back as the game\'s windows do, fades in and out (replacing the compass: as much as the compass shows), or comes and goes at once. With Window Effect off, or the window\'s opacity 0, always at once.');
        local lt = { s.label_time };
        if (imgui.Checkbox('Day and time##mmn_ltime', lt)) then s.label_time = lt[1]; env.save(); end
        tip('The day and the time from under the game\'s compass, in the window\'s bottom row.');
        imgui.SameLine();
        local lp = { s.label_place };
        if (imgui.Checkbox('Where you are##mmn_lplace', lp)) then s.label_place = lp[1]; env.save(); end
        tip('Your place on the map ("(K-7)") from under the game\'s compass, in the window\'s bottom row.');
        imgui.SameLine();
        local zc = { s.zone_name == true };
        if (imgui.Checkbox('Zone name##mmn_zname', zc)) then s.zone_name = zc[1]; env.save(); end
        tip('The zone\'s name just above the map, in the window.');
        imgui.SameLine();
        local zb = { s.buttons ~= false };
        if (imgui.Checkbox('Zoom buttons##mmn_buttons', zb)) then s.buttons = zb[1]; env.save(); end
        tip('The minus and plus at the right of the window\'s bottom row (the mouse wheel over the map zooms either way).');
        local tz = { s.text_size or 1 };
        if (imgui.SliderFloat('Text size##mmn_textsize', tz, 0.4, 2, '%.2f')) then s.text_size = tz[1]; env.save(); end
        tip('The window\'s text (day and time, where you are, the zone, the tracked target\'s name): 1 is the game\'s own size. It never grows with a wider window; it shrinks only when the line does not fit.');
        local sq = { s.square ~= false };
        if (imgui.Checkbox('Square (1:1)##mmn_square', sq)) then s.square = sq[1]; if (not sq[1] and not s.height) then s.height = s.size; end env.save(); end
        tip('As tall as wide; off, the map\'s height is its own (a rectangle).');
        local ch, v = int_slider((s.square ~= false and 'Map size' or 'Map width') .. '##mmn_size', s.size, 40, 260, '%d');
        if (ch) then s.size = v; env.save(); end
        tip('In the game\'s interface units (the window grows around the map; its lines and title stay the game\'s size).');
        imgui.SameLine(); imgui.TextDisabled(('(%d px)'):fmt(math.floor(s.size * env.k + 0.5)));
        if (s.square == false) then
            ch, v = int_slider('Map height##mmn_height', s.height or s.size, 40, 260, '%d');
            if (ch) then s.height = v; env.save(); end
            tip('In the game\'s interface units, apart from the width.');
            imgui.SameLine(); imgui.TextDisabled(('(%d px)'):fmt(math.floor((s.height or s.size) * env.k + 0.5)));
        end
        ch, v = int_slider('Padding##mmn_pad', s.pad, 0, 40, '%d');
        if (ch) then s.pad = v; env.save(); end
        tip('Room between the map and the window\'s edge, the same on every side.');
        local po = { s.pads_own == true };
        if (imgui.Checkbox('Pad each side separately##mmn_padsown', po)) then
            s.pads_own = po[1];
            if (po[1]) then s.pads = s.pads or T{}; for _, k in ipairs({ 'left', 'top', 'right', 'bottom', 'under' }) do s.pads[k] = s.pads[k] or s.pad; end end
            env.save();
        end
        tip('Left, top, right and bottom apart, and the room between the map and the rows under it (the time, the place, the buttons).');
        if (s.pads_own) then
            for _, p in ipairs({ { 'left', 'Left' }, { 'right', 'Right' }, { 'top', 'Top' }, { 'bottom', 'Bottom' }, { 'under', 'Under the map' } }) do
                local pc, pv = int_slider(p[2] .. ' padding##mmn_pad_' .. p[1], s.pads[p[1]] or s.pad, 0, 40, '%d');
                if (pc) then s.pads[p[1]] = pv; env.save(); end
            end
        end
        if (s.zone_name) then
            ch, v = int_slider('Zone name padding##mmn_zpad', (s.zone_pad or -1) >= 0 and s.zone_pad or s.pad, 0, 40, '%d');
            if (ch) then s.zone_pad = v; env.save(); end
            tip('Room above the zone\'s name and below it (at least 7 with a title). Until moved, the window\'s padding.');
            local zw = { s.zone_wrap == true };
            if (imgui.Checkbox('Wrap a long zone name##mmn_zwrap', zw)) then s.zone_wrap = zw[1]; env.save(); end
            tip('Too long for the window: on more lines, broken at its spaces (or after a dash), three at most. Off, or one long word: cut with "...".');
        end
        local t = { s.title };
        if (imgui.InputText('Title##mmn_title', t, 24)) then s.title = t[1]:gsub('[^%a ]', ''); env.save(); end
        tip('In the game\'s window-title letters (A to Z, a to z). Empty for none.');
        local cw, ch2 = env.status.cw, env.status.ch;
        if (cw > 0) then
            local cx = { s.x }; local cy = { s.y };
            local mh = s.square == false and (s.height or s.size) or s.size;
            if (imgui.SliderInt('Left##mmn_x', cx, 0, math.max(0, cw - s.size), '%d')) then s.x = cx[1]; env.save(); end
            if (imgui.SliderInt('Top##mmn_y', cy, 0, math.max(0, ch2 - mh), '%d')) then s.y = cy[1]; env.save(); end
            if (not s.replace_compass) then imgui.TextDisabled('(While this window is open, drag the map to move it.)'); end
        end

        section('The map\'s edge');
        ch, v = int_slider('Corner radius##mmn_radius', s.radius, 0, math.floor(math.min(s.size, s.square == false and (s.height or s.size) or s.size) / 2), '%d');
        if (ch) then s.radius = v; env.save(); end
        tip('The map\'s corners: at half the map\'s size it is a circle (the window stays square, with its text and buttons).');
        local bb = { s.border };
        if (imgui.Checkbox('Border##mmn_border', bb)) then s.border = bb[1]; env.save(); end
        if (s.border) then
            imgui.SameLine();
            local hx = { s.border_color };
            imgui.PushItemWidth(110);
            if (imgui.InputText('Colour (hex)##mmn_bcol', hx, 10)) then
                s.border_color = hx[1]:gsub('^#', ''):upper();
                if (env.hex_color(s.border_color)) then env.save(); end
            end
            imgui.PopItemWidth();
            tip('RRGGBB, or AARRGGBB with its opacity first.');
            local bw = { s.border_width };
            if (imgui.SliderFloat('Border width##mmn_bw', bw, 0.25, 4, '%.2f')) then s.border_width = bw[1]; env.save(); end
        end
        local cb = { s.compass };
        if (imgui.Checkbox('Compass directions (N E S W)##mmn_compass', cb)) then s.compass = cb[1]; env.save(); end
        tip('The compass\'s letters on the map\'s edge, turning with the map.');
        if (s.compass) then
            imgui.SameLine();
            local nb = { s.compass_north == true };
            if (imgui.Checkbox('North only##mmn_cnorth', nb)) then s.compass_north = nb[1]; env.save(); end
            local cs = { s.compass_size or 1 };
            if (imgui.SliderFloat('Letters\' size##mmn_csize', cs, 0.5, 3, '%.2f')) then s.compass_size = cs[1]; env.save(); end
            tip('1: the size of the game\'s compass\'s own.');
        end
        local ts = { s.track_size or 1 };
        if (imgui.SliderFloat('Tracked target\'s size##mmn_tsize', ts, 0.5, 3, '%.2f')) then s.track_size = ts[1]; env.save(); end
        tip('The marker for the target you track (Wide Scan); 1: the size of the game\'s compass\'s own.');
        local vg = { s.vignette };
        if (imgui.SliderFloat('Vignette##mmn_vig', vg, 0, 1, '%.2f')) then s.vignette = vg[1]; env.save(); end
        tip('Darker toward the map\'s edge, inside it.');

        section('The map (the Minimap plugin\'s settings)');
        if (not plugin.loaded()) then imgui.TextWrapped('The Minimap plugin is not loaded (/load minimap).'); end
        local z = { tonumber(env.zone and s.zoom[tostring(env.zone)]) or main_val('zoom', 1) };   -- (as the buttons and the wheel leave it)
        if (imgui.SliderFloat('Zoom in this zone##mmn_zoom', z, 0.1, 6.0, '%.2f')) then
            set_ini('main', 'zoom', z[1]); plugin.command(('/minimap zoom %.2f'):fmt(z[1]));
            if (env.zone ~= nil) then s.zoom[tostring(env.zone)] = z[1]; env.save(); end
        end
        tip('Remembered for each zone. The zoom buttons and the mouse wheel over the map zoom too, by the wheel step below.');
        local zs = { main_val('zoom_step', 0.1) };
        if (imgui.SliderFloat('Wheel step##mmn_zstep', zs, 0.01, 1.0, '%.2f')) then set_ini('main', 'zoom_step', zs[1]); plugin.command(('/minimap zoomstep %.2f'):fmt(zs[1])); end
        imgui.Text('Turn the map:');
        for _, t in ipairs({ { 'north', 'North up' }, { 'me', 'With my character' }, { 'camera', 'With the camera' } }) do
            imgui.SameLine();
            if (imgui.RadioButton(t[2] .. '##mmn_turn_' .. t[1], s.turn == t[1])) then s.turn = t[1]; env.save(); end
        end
        local b;
        b = { main_val('hide_unknown_maps', 0) == 1 };
        if (imgui.Checkbox('Hide maps I have not found##mmn_hide', b)) then set_ini('main', 'hide_unknown_maps', on_off(b[1])); plugin.command(('/minimap hideunknown %d'):fmt(on_off(b[1]))); end
        for _, e in ipairs({ { 'monsters', 'Monsters', 'cm', 'drawmonsters' }, { 'npcs', 'NPCs', 'cn', 'drawnpcs' }, { 'players', 'Players', 'cp', 'drawplayers' } }) do
            local sec = 'entity.' .. e[1];
            local vis = { ent_val(sec, 'visible', 1) == 1 };
            if (imgui.Checkbox(e[2] .. '##mmn_v_' .. e[1], vis)) then set_ini(sec, 'visible', on_off(vis[1])); plugin.command(('/minimap %s %d'):fmt(e[4], on_off(vis[1]))); end
            imgui.SameLine();
            local c = { ent_val(sec, 'r', 255) / 255, ent_val(sec, 'g', 0) / 255, ent_val(sec, 'b', 0) / 255, ent_val(sec, 'a', 255) / 255 };
            if (imgui.ColorEdit4('##mmn_c_' .. e[1], c, ImGuiColorEditFlags_NoInputs or 32)) then
                local r, g, bl, a = math.floor(c[1] * 255 + 0.5), math.floor(c[2] * 255 + 0.5), math.floor(c[3] * 255 + 0.5), math.floor(c[4] * 255 + 0.5);
                set_ini(sec, 'r', r); set_ini(sec, 'g', g); set_ini(sec, 'b', bl); set_ini(sec, 'a', a);
                plugin.command(('/minimap %s %d %d %d %d'):fmt(e[3], a, r, g, bl));
            end
        end

        local sg = { s.sound_gain };
        if (imgui.SliderFloat('Button sounds##mmn_sgain', sg, 0, 1, '%.2f')) then s.sound_gain = sg[1]; env.save(); end
        tip('Of the game\'s own sound-effect volume (1: as loud as the game\'s buttons).');

        section('Opacity');
        local wo = { s.window_opacity or 1 };
        if (imgui.SliderFloat('Window##mmn_wopacity', wo, 0, 1, '%.2f')) then s.window_opacity = wo[1]; env.save(); end
        tip('The window itself (its background, frame and title), apart from the map, the buttons and the text: 0 for none.');
        for _, o in ipairs({ { 'map', 'Map' }, { 'arrow', 'My arrow' }, { 'monsters', 'Monsters' }, { 'npcs', 'NPCs' }, { 'players', 'Players' } }) do
            local c = { s.opacity[o[1]] };
            if (imgui.SliderFloat(o[2] .. '##mmn_o_' .. o[1], c, 0, 1, '%.2f')) then s.opacity[o[1]] = c[1]; env.save(); env.resend(); end
        end

        section('When the map shows');
        imgui.TextDisabled('(While this window is open the map always shows; they apply once it is closed.)');
        for _, r in ipairs(env.rules) do
            local c = { s.show_when[r[1]] == true };
            if (imgui.Checkbox(r[2] .. '##mmn_w_' .. r[1], c)) then s.show_when[r[1]] = c[1]; env.save(); end
        end

        section('Status');
        for _, line in ipairs(env.status_lines()) do imgui.TextWrapped(line); end
    end
    imgui.End();
    ui.drag(env);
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
    local flags = bit.bor(ImGuiWindowFlags_NoTitleBar or 1, ImGuiWindowFlags_NoResize or 2, ImGuiWindowFlags_NoScrollbar or 8,
        ImGuiWindowFlags_NoSavedSettings or 256, ImGuiWindowFlags_NoCollapse or 32);
    if (imgui.Begin('##mmn_drag', nil, flags)) then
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
