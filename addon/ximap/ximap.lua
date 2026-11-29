--[[
* ximap - a minimap drawn as part of FINAL FANTASY XI's own interface: the game's own maps (those its map screen
* shows, for the maps you hold; a grid where you hold none), or with `map_source plugin` Ashita's Minimap plugin's
* (atom0s; optional). The map sits in a window of the game's own kind (its background, silver lines and title letters), drawn into the game's
* interface layer with the game's own textures, under every game window, in whichever window type the game is set to
* (found from the game's own windows as it draws them, so it changes when the game's does). A larger map makes a
* larger window; its lines and title stay the size of the game's interface. With xihdui loaded, the window and the map are drawn in
* HD by xihdui like the rest of the interface; without it, as the game draws its windows.
* Also does what the minimapcontrol addon (onimitch, MIT) does: hides the map in menus, fights, cutscenes... and
* remembers its zoom in each zone (use one or the other).
*
*   /xm                       opens the settings window
*   /xm status                what ximap is doing
*   /xm report                what a bug report needs (no paths or names), on the clipboard and in report.txt
*   /xm size <n> | pad <n>    the map's size (its width) and the room around it, in the game's interface units
*   /xm height <n> | square   the map's height apart from its width, or square again
*   /xm title <word>          the window's title ("none" for none)
*   /xm radius <n> | vignette <0..1> | border <RRGGBB | off>   the map's corners, darkening and border
*   /xm turn north | me | camera   the map north up, turned with the character, or with the camera
*   /xm buttons on | off      the zoom buttons
*   /xm compass on | north | off   the compass's letters on the map's edge (or N alone)
*   /xm compass replace | keep     the window in the game's compass's place, instead of it, or not
*   /xm time on | off | place on | off | text <0.4..2>   the day and time, where you are, and the text's size
*   /xm zone on | off | zonepad <n>   the zone's name above the map, and the room around it (-1: the padding's)
*   /xm zonewrap on | off     a long zone name wrapped (else cut)
*   /xm moon on | off         the moon's phase after the time
*   /xm effect game | fade | instant   how it opens and closes (with the game's Window Effect on)
*   /xm frame <0..1>          the window's own opacity (0: no window, only what is in it)
*   /xm big                   the big map, open or closed
*   /xm trackdist on | off    the distance to the tracked target beside its name (measured by xirange)
*   /xm target on | off       the current target marked on the maps with the game's field cursor
*   /xm points on | off       the game's map points (home points, survival guides, zone changes)
*   /xm follow on | off       the game's own map screen: your marker kept live while it is open
*   /xm party on | off | <RRGGBB>    the party's and alliance's dots (players and trusts), in a colour of their own (or /xm trusts)
*   /xm update on | off | now  the check for a newer release on GitHub (once a day; told in the chat), or now
*   /xm shiftdrag on | off    Shift + drag moves the map, the settings window closed
*   /xm perf                  ximap's time a frame, measured for ten seconds
*   /xm on | off              ximap on or off (off: no map; with the plugin, it draws its map itself again)
*   (/mmn and /minimapnative, its old names, still work)
*
* Files: ximap-<version>.dll, mmn_*.lua. The window's pieces are read from the game's own files (its ROM
* folder, read-only) each time it loads; nothing is copied or written beside them.
--]]

addon.name      = 'ximap';
addon.author    = 'petreman';
addon.version     = '0.30.3';
addon.desc      = 'A minimap of the game\'s own maps, drawn as part of its interface in a window of its own kind.';
addon.link      = 'https://github.com/petreman/ximap';

require 'common';
local ffi      = require 'ffi';
local cdef     = require 'mmn_cdef';
local host     = require 'mmn_host_ashita';        -- (Ashita's answers to the shared code: mmn_game, mmn_mem, the loader's pieces)
local app      = require 'mmn_app';                -- (the shared logic: both loaders)

ffi.cdef(cdef.text);                              -- (the DLL's exports: mmn_cdef.lua, shared with Windower's build)

-- Ashita's events, to the shared logic
app.init(host.make(addon));
ashita.events.register('load', 'mmn_load', function () app.load(); end);
ashita.events.register('unload', 'mmn_unload', function () app.unload(); end);
ashita.events.register('packet_in', 'mmn_packet_in', function (e) app.packet_in(e); end);
ashita.events.register('packet_out', 'mmn_packet_out', function (e) app.packet_out(e); end);
ashita.events.register('d3d_beginscene', 'mmn_beginscene', function () app.beginscene(); end);
ashita.events.register('d3d_present', 'mmn_present', function () app.present(); end);
ashita.events.register('xinput_button', 'mmn_pad', function (e) app.pad(e); end);
ashita.events.register('key', 'mmn_key', function (e) app.key(e); end);
ashita.events.register('mouse', 'mmn_mouse', function (e) app.mouse(e); end);
ashita.events.register('command', 'mmn_command', function (e)
    local c = { args = e.command:args(), blocked = false };
    app.command(c);
    if (c.blocked) then e.blocked = true; end
end);
