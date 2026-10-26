--[[
* minimapnative - the zoom buttons under the map: the mouse over them (hover, press, release), the zoom they change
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

-- once a frame: where the buttons are, and their look
function buttons.update(lib, s)
    lib.mmn_button_rects(rects, 9);                  -- (it writes no more than 9)
    if (not s.buttons) then buttons.hover, buttons.press = -1, -1; end
    lib.mmn_buttons(s.buttons and 1 or 0, buttons.hover, buttons.press);
end

-- the zoom one step out (0) or in (1), for this zone; env: s, zone, ini (the plugin's settings), command, save, sound
local function zoom(env, i)
    local s = env.s;
    local t = env.ini();
    local z = (env.zone and s.zoom[tostring(env.zone)]) or (t and t.main and tonumber(t.main.zoom)) or s.default_zoom or 1;
    z = tonumber(z) or 1;
    z = math.max(0.1, math.min(6, z + (i == 1 and s.zoom_step or -s.zoom_step)));
    z = math.floor(z * 100 + 0.5) / 100;
    env.command(('/minimap zoom %.2f'):fmt(z));
    if (env.zone ~= nil) then s.zoom[tostring(env.zone)] = z; env.save(); end
    env.sound('click');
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

return buttons;
