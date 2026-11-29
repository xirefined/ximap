--[[
* ximap for Windower 4 - the game's own map (the one its map screen shows, for the maps you hold) drawn in a window
* of the game's own kind, in the game's interface; the compass's line, the dots, the tracked target and the game's map
* points on it; a big map. The same logic as Ashita's ximap (mmn_app.lua), Windower's events and API to it
* (mmn_host_windower.lua). Every setting is a command:
*   //xm status | report | on | off            what it is doing; what an issue needs (report.txt)
*   //xm size <n> | height <n> | square | pad <n> | radius <n> | title <word>   the window
*   //xm zoom <n> | in | out | zoomstep <n>    the zoom in this zone, and its step
*   //xm turn north | me | camera              the map's turn
*   //xm compass replace | keep | on | north | off   in the compass's place, or not; the letters
*   //xm dots monsters | npcs | players on | off | <RRGGBB> [opacity]
*   //xm big                                   the big map (bind a key to it: //bind ^m xm big)
*   //xm help                                  every command
--]]

_addon.name     = 'ximap';
_addon.author   = 'petreman';
_addon.version  = '0.30.3';
_addon.commands = { 'ximap', 'xm' };

local host = require 'mmn_host_windower';
local app  = require 'mmn_app';

local H = host.make({ version = _addon.version });
H.xr_state = host.xr_state;                   -- (//xm status: xirange's answers about the tracked target)
app.init(H);

windower.register_event('load', function () app.load(); end);
windower.register_event('unload', function () app.unload(); end);
windower.register_event('login', function () H.character_changed(); end);
windower.register_event('incoming chunk', function (id, original) app.packet_in({ id = id, size = #original, data = original }); end);
windower.register_event('outgoing chunk', function (id, original) app.packet_out({ id = id, size = #original, data = original }); end);
windower.register_event('prerender', function () app.beginscene(); app.present(); end);

-- the mouse: Windower's kinds as the window's messages the shared code reads (0 move, 1 left down, 2 left up, 10 the
-- wheel), its place in screen pixels (Windower gives its interface's units: the window over its UI scale); true: it was
-- the map's (the game does not see it)
local MESSAGE = { [0] = 0x200, [1] = 0x201, [2] = 0x202, [10] = 0x20A };
local function ui_scale()
    local w = windower.get_windower_settings();
    if (w and w.y_res and w.ui_y_res and w.ui_y_res > 0) then return w.y_res / w.ui_y_res; end
    return 1;
end
windower.register_event('mouse', function (kind, x, y, delta)
    local m = MESSAGE[kind];
    if (m == nil) then return false; end
    local k = ui_scale();
    local e = { message = m, x = x * k, y = y * k, delta = delta or 0, blocked = false };
    app.mouse(e);
    return e.blocked;
end);
-- the keyboard: only Shift is followed (Shift + drag moves the map); the big map's key is Windower's own bind
windower.register_event('keyboard', function (dik, down) H.key_seen(dik, down); return false; end);

windower.register_event('addon command', function (...)
    local words = { ... };
    if ((words[1] or ''):lower() == 'xrdist') then   -- (xirange's answer: the tracked entity's distance, not a command of yours)
        host.xr_answer(words[2], table.concat(words, ' ', 3));
        return;
    end
    local args = { '/xm' };
    for _, a in ipairs({ ... }) do args[#args + 1] = a; end
    app.command({ args = args, blocked = false });
end);
