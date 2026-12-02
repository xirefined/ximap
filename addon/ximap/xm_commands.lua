--[[
* ximap - its commands (/xm and /ximap; Windower //xm): each sets a setting and says it back, or says what it takes.
* run(e, x): e the command (args, blocked), x what of the addon they use (xm_app.lua makes it for each command)
--]]

local commands = {};

-- a title as the window can show it: the letters (the game's title letters have no others) and spaces
local function title_text(t) return (t:gsub('[^%a ]', '')); end

-- e: { args (the words: the command's own first, as /xm), blocked }; blocked set when it was ximap's
function commands.run(e, x)
    local s, lib, zone, dir, defaults, H, ui, update, report, track, control, say, save, status_lines, use_plugin, hex_color, setting_names, setting_at, shown, range_of, CHOICES
        = x.s, x.lib, x.zone, x.dir, x.defaults, x.H, x.ui, x.update, x.report, x.track, x.control, x.say, x.save, x.status_lines, x.use_plugin, x.hex_color, x.setting_names, x.setting_at, x.shown, x.range_of, x.CHOICES;
    local args = e.args;
    local cmd = #args > 0 and args[1]:lower() or '';
    if (cmd ~= '/xm' and cmd ~= '/ximap') then return; end
    e.blocked = true;
    local c, v = (args[2] or ''):lower(), args[3] and args[3]:lower();   -- (the words it takes in any case: ON, Size)
    local function takes(m) say((m:gsub('/xm', H.cmd))); end   -- (what a command takes, with the loader's own command: //xm on Windower)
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
    if (c == '' and H.no_window) then say(('No settings window on Windower: every setting is a command (%s help, %s list).'):format(H.cmd, H.cmd));
    elseif (c == '') then ui.open[1] = not ui.open[1];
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
        else takes('/xm compass takes on, north or off (the letters), or replace or keep (the game\'s compass).'); end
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
            local which = v; v = args[4];
            if (which == 'size') then num('points_size', "The map points' size", 0.5, 3, false, " (1: a little smaller than the game's map screen's)");
            else num('big_points_size', "The big map's map points' size", 0.5, 3, false, " (1: a little smaller than the game's map screen's)"); end
        else num('points_opacity', "The map points' opacity", 0, 1); end
    elseif (c == 'party' or c == 'trusts') then   -- (the party's dots, and their colour)
        local h = v and v:gsub('^#', '') or '';
        if (v == 'on' or v == 'off') then onoff('trust_dots', "The party's dots");
        elseif (#h == 6 and hex_color(h)) then s.trust_color = h:upper(); save(); say(("The party's dots: %s."):format(s.trust_color));
        else takes("/xm party takes on, off or a colour as RRGGBB."); end
    elseif (c == 'zoom') then                    -- (this zone's zoom: a number, or a step in or out)
        local key = tostring(zone or '');
        local z = tonumber(s.zoom[key]) or tonumber(s.default_zoom) or 1;
        if (v == 'in' or v == 'out') then z = z + (v == 'in' and 1 or -1) * (tonumber(s.zoom_step) or 0.1);
        elseif (tonumber(v) ~= nil and tonumber(v) >= 0.1 and tonumber(v) <= 6) then z = tonumber(v);
        else takes('/xm zoom takes a number from 0.1 to 6, or in or out (by the zoom step).'); return; end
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
        local usage = ('/xm dots takes monsters, npcs or players, then on, off, or a colour as RRGGBB and an opacity from 0 to 1 (as ff0000 0.8).'):gsub('/xm', H.cmd);
        if (d == nil) then say(usage);
        elseif (w == 'on' or w == 'off') then d.shown = w == 'on'; save(); say(('The %s: %s.'):format(k, d.shown and 'shown' or 'not shown'));
        elseif (#h == 6 and hex_color(h)) then
            local a = tonumber(args[5]);
            if (args[5] ~= nil and (a == nil or a < 0 or a > 1)) then say(usage); return; end
            d.color = h:upper(); if (a ~= nil) then d.alpha = a; end save();
            say(('The %s: %s, opacity %s.'):format(k, d.color, tostring(d.alpha or 1)));
        else say(usage); end
    elseif (c == 'title') then
        local t = v == nil and '' or v == 'none' and '' or title_text(table.concat(args, ' ', 3));
        if (v == nil) then takes('/xm title takes words (letters and spaces, up to 23), or none.');
        elseif (#t > 23) then say(('The title takes up to 23 letters and spaces (that one has %d).'):format(#t));
        else s.title = t; save(); say(t == '' and 'The title: none.' or ('The title: %s.'):format(t)); end
    elseif (c == 'perf' and lib ~= nil) then
        lib.xm_prof(1); x.set_perf({ t0 = os.clock(), lua = 0, max = 0, n = 0 });
        say('Measuring for ten seconds: play as usual (open menus, move about).');
    elseif (c == 'big' and lib ~= nil) then x.toggle_big();   -- (the big map, open or closed)
    elseif (c == 'zonetrace' and lib ~= nil) then       -- (a diagnosis: the next zoning's draws in the compass's place)
        local path = dir .. '\\zonetrace.txt';
        if (lib.xm_zonetrace(path, 0) ~= 0) then say('Tracing the next zoning (40 seconds from it) to ' .. path .. '.'); end
    elseif (c == 'areatrace' and lib ~= nil) then       -- (the same, from now: what is drawn in the compass's place)
        local path = dir .. '\\areatrace.txt';
        if (lib.xm_zonetrace(path, 1) ~= 0) then say('Tracing the compass\'s place for 40 seconds to ' .. path .. '.'); end
    elseif (c == 'trace' and lib ~= nil) then           -- (a diagnosis: 5 seconds of the plugin's map as read, the big map open)
        local path = dir .. '\\trace.txt';
        if (lib.xm_trace(path, 600) ~= 0) then say('Tracing the big map for 600 frames (open it, and move) to ' .. path .. '.'); end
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
        elseif (v == 'title') then               -- (as /xm title: the title letters the game has, and spaces)
            val = w:lower() == 'none' and '' or title_text(w); ok = w ~= '' and #val <= 23;
        else
            val = w; ok = w ~= '';
            local ch = CHOICES[k];
            if (ok and ch ~= nil) then ok = false; for _, x in ipairs(ch) do if (x == w:lower()) then ok = true; val = x; end end end
        end
        if (not ok) then
            local r = type(d) == 'number' and range_of(v) or nil;
            local what = type(d) == 'boolean' and 'on or off' or r and ('%s from %s to %s'):format(r.int and 'a whole number' or 'a number', tostring(r[1]), tostring(r[2]))
                or v == 'title' and 'letters and spaces, up to 23, or none'
                or CHOICES[k] and table.concat(CHOICES[k], ', ') or 'some text';
            say(('%s takes %s.'):format(v, what)); return;
        end
        t[k] = val; save(); x.clear_sent(); control.resend();
        say(('%s = %s'):format(v, shown(val)));
    elseif (c == 'reset') then                   -- (/xm reset <name>: its default; /xm reset all: every one)
        if (v == 'all') then
            for _, name in ipairs(setting_names()) do local t, k, d = setting_at(name, s, defaults); if (t ~= nil) then t[k] = d; end end
            save(); x.clear_sent(); control.resend(); say('Every setting back to its default (the zones\' zooms kept).');
        else
            local t, k, d = setting_at(v or '', s, defaults);
            if (t == nil) then say(('%s reset takes a setting\'s name, or all.'):format(H.cmd)); return; end
            t[k] = d; save(); x.clear_sent(); control.resend(); say(('%s = %s (its default)'):format(v, shown(d)));
        end
    elseif (c == 'help') then
        say(('%s status | report | on | off | big | zoom <n> | in | out | dots <kind> on | off | <RRGGBB> [opacity] | turn north | me | camera | compass replace | keep | on | north | off'):format(H.cmd));
        say(('Every setting: %s list [name], %s get <name>, %s set <name> <value>, %s reset <name> | all.'):format(H.cmd, H.cmd, H.cmd, H.cmd));
    else takes(('/xm, /xm status, /xm report, /xm on | off, /xm size <n>, /xm height <n> | square, /xm pad <n>, /xm title <words> | none, /xm radius <n>, /xm vignette <0..1>, /xm border <RRGGBB> | off, /xm turn north | me | camera, /xm buttons on | off, /xm compass on | north | off | replace | keep, /xm frame <0..1>, /xm text <0.4..2>, /xm effect game | fade | instant, /xm time on | off, /xm place on | off, /xm moon on | off, /xm zone on | off, /xm zonepad <n> | -1, /xm zonewrap on | off, /xm trackdist on | off, /xm target on | off, /xm points on | off | <0..1> | size <n> | bigsize <n>, /xm follow on | off, /xm party on | off | <RRGGBB>, /xm update on | off | now, /xm shiftdrag on | off, /xm perf, /xm big'):gsub(H.no_update and ', /xm update on | off | now' or '\0', '')); end
end

return commands;
