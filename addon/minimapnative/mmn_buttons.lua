--[[
* minimapnative - the zoom buttons (below the map, or above it): the mouse over them (hover, press, release), the zoom they change
* (the plugin's, kept for the zone), and the game's own sounds: one when the mouse comes onto a button, one when it
* is pressed.
--]]

require 'common';
local ffi = require 'ffi';

local buttons = T{ hover = -1, press = -1 };

local WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP = 0x200, 0x201, 0x202;
local rects = ffi.new('double[9]');

-- which button the screen point is on (0 minus, 1 plus), or -1
local function hit(x, y)
    if (rects[8] == 0) then return -1; end
    for i = 0, 1 do
        if (x >= rects[4 * i] and x < rects[4 * i + 2] and y >= rects[4 * i + 1] and y < rects[4 * i + 3]) then return i; end
    end
    return -1;
end

-- the controller's cursor: on a button (0 minus, 1 plus), or -1 (the game has it)
buttons.pad = -1;

-- once a frame: where the buttons are, and their look; visible: the map is shown; focus: the game's window with the
-- cursor
function buttons.update(lib, s, visible, focus)
    lib.mmn_button_rects(rects, 9);                  -- (it writes no more than 9)
    if (not s.buttons) then buttons.hover, buttons.press = -1, -1; end
    -- (the cursor back to the game: the map hidden, or the game's cursor come back to the chat log or the buffs; not
    -- just still there: the game moves on from the buffs a moment after the Y that brought the cursor here)
    local back = focus ~= buttons.focus and (focus == 'logwindo' or focus == 'buff');
    buttons.focus = focus;
    if (buttons.pad >= 0 and (not s.buttons or not visible or back)) then buttons.pad = -1; end
    lib.mmn_buttons(s.buttons and 1 or 0, buttons.pad >= 0 and buttons.pad or buttons.hover, buttons.press);
    lib.mmn_button_cursor(buttons.pad);           -- (the game's menu cursor at the controller's button)
end

-- the zoom one step out (0) or in (1), for this zone, by the plugin's wheel step (the buttons and the wheel alike);
-- env: s, zone, ini (the plugin's settings), save, sound. quiet: no click (the mouse wheel). which: the zooms kept
-- ('zoom', the small map's; 'big_zoom', the big map's), from (its zoom now, when the zone has none kept yet). The
-- addon sends the plugin its zoom each frame, as the maps want it
local function zoom(env, i, quiet, which, from)
    local s = env.s;
    local t = env.ini();
    local step = (t and t.main and tonumber(t.main.zoom_step)) or s.zoom_step;
    which = which or 'zoom';
    local z = (env.zone and s[which][tostring(env.zone)]) or from or (t and t.main and tonumber(t.main.zoom)) or s.default_zoom or 1;
    z = tonumber(z) or 1;
    z = math.max(0.1, math.min(6, z + (i == 1 and step or -step)));
    z = math.floor(z * 100 + 0.5) / 100;
    if (env.zone ~= nil) then s[which][tostring(env.zone)] = z; env.save(); end
    if (not quiet) then env.sound('click'); end
end

-- the mouse wheel over the map itself (its rounded shape, not the rest of the window): a zoom step in or out, by the
-- plugin's own wheel step, the game not seeing it; map: x, y, size, corner radius (screen pixels), or nil when it is
-- not shown (x, y, w, h). Returns true when it was the map's
function buttons.wheel(e, env, map, which, from)
    if (map == nil or (e.delta or 0) == 0) then return false; end
    local hx, hy = map.w / 2, map.h / 2;
    local cx, cy = map.x + hx, map.y + hy;
    local ax, ay = math.abs(e.x - cx), math.abs(e.y - cy);
    if (ax > hx or ay > hy) then return false; end
    local r = math.min(math.max(map.r, 0), hx, hy);
    local dx, dy = math.max(ax - (hx - r), 0), math.max(ay - (hy - r), 0);
    if (dx * dx + dy * dy > r * r) then return false; end   -- (outside a rounded corner)
    zoom(env, e.delta > 0 and 1 or 0, true, which, from);
    return true;
end

-- the mouse: over a button it is the button's (the game does not see it); returns true when it was
function buttons.mouse(e, env)
    if (not env.s.buttons) then return false; end
    local b = hit(e.x, e.y);
    if (e.message == WM_MOUSEMOVE) then
        if (b >= 0 and b ~= buttons.hover) then env.sound('hover'); end   -- (onto a button: the game's hover sound)
        buttons.hover = b;
        return false;
    elseif (e.message == WM_LBUTTONDOWN) then
        if (b < 0) then return false; end
        buttons.press = b;
        return true;
    elseif (e.message == WM_LBUTTONUP) then
        local was = buttons.press;
        buttons.press = -1;
        if (was < 0) then return false; end
        if (b == was) then zoom(env, b); end
        return true;
    end
    return false;
end

-- The controller (XInput): the game's Y moves its cursor from the chat log to the buffs and on (to the menu, or
-- nowhere). With the map shown, the zoom buttons are a stop after the buffs: Y on the buffs (or on the chat log with
-- no buffs to go to) lets the game move on and puts the controller's cursor on the buttons; left and right move it, A
-- zooms (pressed, then on release), B or Y gives it back (Y passing on to the chat log when the game's cursor is
-- nowhere). While the buttons have it, those presses are the buttons' (the game does not see them); any other button
-- gives the cursor back and goes to the game.
local XI_LEFT, XI_RIGHT, XI_UP, XI_DOWN, XI_A, XI_B, XI_Y = 2, 3, 0, 1, 12, 13, 15;
local kept = {};                                     -- buttons whose press was the buttons': their release too
-- env: as for zoom, and visible (the map is shown), focus (the game's window with the cursor), buffs (how many);
-- returns true when the press is the buttons'
function buttons.pad_button(e, env)
    local b, down = e.button, (e.state or 0) ~= 0;
    if (b >= 16) then return false; end              -- (the sticks and triggers, reported here too: left to the game)
    if (not down) then
        if (not kept[b]) then return false; end
        kept[b] = nil;
        if (b == XI_A and buttons.press >= 0) then local was = buttons.press; buttons.press = -1; zoom(env, was); end
        return true;
    end
    if (buttons.pad < 0) then
        if (b == XI_Y and env.s.buttons and env.visible and (env.focus == 'buff' or (env.focus == 'logwindo' and env.buffs == 0))) then
            buttons.pad = 0; env.sound('hover');     -- (the game moves its cursor on: past the buffs, to the menu or nowhere)
        end
        return false;
    end
    if (b == XI_Y) then
        buttons.pad = -1;
        if (env.focus == '') then return false; end  -- (the game's cursor is nowhere: Y takes it to the chat log)
        kept[b] = true; return true;                 -- (it is on the menu: there it stays)
    elseif (b == XI_B) then
        buttons.pad = -1; kept[b] = true; return true;
    elseif (b == XI_LEFT or b == XI_RIGHT) then
        local to = b == XI_LEFT and 0 or 1;
        if (to ~= buttons.pad) then buttons.pad = to; env.sound('hover'); end
        kept[b] = true; return true;
    elseif (b == XI_UP or b == XI_DOWN) then
        kept[b] = true; return true;
    elseif (b == XI_A) then
        buttons.press = buttons.pad; kept[b] = true; return true;
    end
    buttons.pad = -1;                                -- (any other button: the game's again)
    return false;
end

return buttons;
