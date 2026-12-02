--[[
* ximap for Windower 4 - the game's own map (the one its map screen shows, for the maps you hold) drawn in a window
* of the game's own kind, in the game's interface; the compass's line, the dots, the tracked target and the game's map
* points on it; a big map. The same logic as Ashita's ximap (xm_app.lua), Windower's events and API to it
* (xm_host_windower.lua). Every setting is a command:
*   //xm status [all] | report | on | off      what it is doing (all: for a diagnosis); what an issue needs (report.txt)
*   //xm size <n> | height <n> | square | pad <n> | radius <n> | title <word>   the window
*   //xm zoom <n> | in | out | zoomstep <n>    the zoom in this zone, and its step
*   //xm turn north | me | camera              the map's turn
*   //xm compass replace | keep | on | north | off   in the compass's place, or not; the letters
*   //xm dots monsters | npcs | players on | off | <RRGGBB> [opacity]
*   //xm big                                   the big map (bind a key to it: //bind ^m xm big)
*   //xm help                                  the main commands (every one: the README's Commands)
--]]

_addon.name     = 'ximap';
_addon.author   = 'xirefined';
_addon.version  = '0.31.0';
_addon.commands = { 'ximap', 'xm' };

local host = require 'xm_host_windower';
local app  = require 'xm_app';

local H = host.make({ version = _addon.version });
app.init(H);

-- Windower runs this Lua on a thread of its own. The DLL calls that hook the device or make its textures are posted to
-- the thread that draws and made at the game's next frame (dll/render_call.h); never here, and this thread never waits
-- for them: Windower's render thread may itself be waiting for this one to take an event (a packet, a key), and a wait
-- held both until it ran out (frames of exactly 5 s at zone changes, 2026-12-01). So ximap's start runs as a coroutine
-- from the first frame after its load event (Windower may hold the game while it loads an addon): each such call
-- suspends it, and it goes on at a later prerender once the call is made (H.collect). Commands that come before it is
-- done are made after it, in order. The unload asks the DLL to unhook at the next frame, no one waiting (H.uninstall).
local function pack(...) return { n = select('#', ...), ... }; end
local start, after = nil, nil;                   -- (the start, while it runs or waits; the commands that came meanwhile)
local function step_start()
    local r;
    if (coroutine.status(start) == 'suspended' and after.begun) then
        local got = pack(H.collect());
        if (not got[1]) then return; end         -- (the call it waits on not made yet: the next frame)
        r = pack(coroutine.resume(start, unpack(got, 2, got.n)));
    else after.begun = true; r = pack(coroutine.resume(start)); end
    if (not r[1]) then start = nil; local q = after; after = nil; for _, c in ipairs(q) do app.command(c); end error(r[2], 0); end
    if (coroutine.status(start) ~= 'dead') then return; end
    start = nil;
    local q = after; after = nil;
    for _, c in ipairs(q) do app.command(c); end
end
windower.register_event('load', function () start = coroutine.create(app.load); after = {}; end);
windower.register_event('unload', function () start = nil; after = nil; app.unload(); end);
windower.register_event('login', function () H.character_changed(); end);
-- (while the start waits on a call, the events that read what it sets up wait for it: not taken)
windower.register_event('incoming chunk', function (id, original) if (start ~= nil) then return; end app.packet_in({ id = id, size = #original, data = original }); end);
windower.register_event('outgoing chunk', function (id, original) if (start ~= nil) then return; end app.packet_out({ id = id, size = #original, data = original }); end);
windower.register_event('prerender', function ()
    host.frame();                                -- (the API's answers kept for this frame)
    if (start ~= nil) then step_start(); end
    if (start ~= nil) then return; end           -- (not started yet: nothing of the frame's own)
    app.beginscene(); app.present();
end);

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
    if (start ~= nil) then return false; end
    app.mouse(e);
    return e.blocked;
end);
-- the keyboard: only Shift is followed (Shift + drag moves the map); the big map's key is Windower's own bind
windower.register_event('keyboard', function (dik, down) H.key_seen(dik, down); return false; end);

windower.register_event('addon command', function (...)
    local args = { '/xm' };
    for _, a in ipairs({ ... }) do args[#args + 1] = a; end
    if (after ~= nil) then after[#after + 1] = { args = args, blocked = false }; return; end   -- (made once started)
    app.command({ args = args, blocked = false });
end);

