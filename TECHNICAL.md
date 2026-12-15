# ximap: technical notes

How ximap works, what each feature does in detail, and how to build, test and release it. For what it is and how to install and use it, see the [README](README.md).

## Map

### Contents

- [How it works](#how-it-works): how the DLL hooks the game's drawing, and on which thread.
- [Each feature in detail](#each-feature-in-detail): every feature, the game's own map, and the two loaders.
- [Build, install and release from source](#build-install-and-release-from-source): the install script, versions and releases.
- [Testing without the game](#testing-without-the-game): the replay tool, the tests, and each Direct3D 8.

### Codemap

| Path | What |
|---|---|
| `dll\ximap.c`, `dll\xm\*.c` | the DLL. It hooks the device, holds the plugin's draws, and draws the window, the map, the compass's line (or the window in the compass's place) and the Window Effect in the canvas. `ximap.c` includes its pieces in order, as one unit (settings, textures, window, map, marks, pins, compass, text, empty, hooks, chain, install) |
| `dll\xi_find.h`, `dll\xi_chain.c` | the suite's shared code (from xihdui, by its `tools/suite.py sync`): the game's code and device found by pattern; the hook chain the suite's DLLs share |
| `dll\gdiphook.h` | the Minimap plugin's GDI+ map bitmaps written straight to memory |
| `dll\dat.h` | reading the window pieces and sheets from the game's DAT files |
| `dll\buttons.h` | the zoom buttons and the controller's cursor on them |
| `dll\soundwatch.h` | the buttons' sounds: the game's click seen and copied, its volume followed |
| `dll\typecol.h` | each window type's colours and blending (numbers, made by `tools\typecol.py`) |
| `dll\font0.h`, `dll\letters.h` | where each menu-font glyph and title letter is on the game's sheets (numbers) |
| `dll\replay.c`, `dll\build.sh` | the capture replay tool; the build |
| `dll\gamemap.h`, `dll\memread.h`, `dll\gameconfig.h` | the game's own map; the game's memory and options read for the addon |
| `dll\windower\` | Windower's build: the Lua module and its `LuaCore.dll` import list |
| `dll\render_call.h` | calls into the DLL made at the next frame, on the thread that draws (the suite's shared copy: change it in xihdui) |
| `addon\ximap\xiupdate.lua`, `xireport.lua` | the update check (Ashita) and `/xm report`; the same files in every mod of the suite (changed in xihdui) |
| `addon\ximap\` | the addon. `ximap.lua` is Ashita's entry and `xm_app.lua` the shared logic (settings, each frame, commands). `xm_host_ashita.lua` is Ashita's side. `xm_game.lua`, `xm_mem.lua`, `xm_bytes.lua` and `xm_cdef.lua` reach the game, its memory, packets and the DLL's exports. `xm_gamemap.lua` is the game's own map and `xm_ui.lua` the settings window. `xm_control.lua` decides when the map shows (minimapcontrol's rules). `xm_buttons.lua` runs the zoom buttons (mouse and controller), `xm_track.lua` the tracked target, and `xm_plugin.lua` the plugin's settings and commands |
| `addon\ximap\xm_commands.lua` | every command, for both loaders |
| `windower\` | Windower's entry and side (`ximap\ximap.lua`, `ximap\xm_host_windower.lua`), and `MANIFEST` (its files) |
| `tools\install.ps1` | build, run the tests, install |
| `tools\release.sh` | the release zips, from a release as made ("Versions and releases") |
| `tools\ci.sh` | the checks that need no game (GitHub runs them) |
| `tools\xiver.py`, `tools\test_xiver.py` | the version, the change files and the changelog (the suite's own); its tests |
| `changes\` | the changelog's lines of the changes waiting for the next release |
| `tools\wrappers.py` | the layout test once per Direct3D 8 players use |
| `.github\workflows\` | `checks.yml` (each push and pull request), `prepare-release.yml` (a release made on GitHub) and `release.yml` (its GitHub release); the suite's own |
| `tools\typecol.py`, `tools\font0.py`, `tools\spw2wav.py` | made `typecol.h` and `font0.h`; a game sound to WAV |
| `tests\run.sh` | the Lua tests and every Lua file's syntax |
| `tests\test_addon.lua` | the addon under a stand-in Ashita |
| `tests\test_xireport.lua` | the shared report |
| `tests\test_dat.c` | the DAT reader against the game's files |
| `tests\test_gmupload.c` | the game's map's picture put into its texture over frames, on a real Direct3D 8 device, byte for byte: the game's pictures, and pictures it makes (a 2048-texel overlay's, asked from another thread, switched mid-upload, let go of mid-upload, files missing or not pictures) |
| `tests\test_layout.py` | the window's layout and drawing on in-game captures |
| `tests\test_gdip.c`, `tests\test_render_call.c`, `tests\test_wmodule.lua` | the plugin's map through GDI+; the render-thread calls under another addon's hook, with no frame, taken as their time ran out, and posted with no standoff (the suite's shared test); the Lua side of the Windower module test |
| `tests\test_gamemap.c`, `test_native.lua`, `test_wmodule.c`, `test_windower.lua`, `lua51_check.lua` | the game's map pictures; the exports' declarations; Windower's build in its Lua; its entry; plain Lua 5.1 |
| `tests\fake_dat.h` | map pictures and a game folder made by the tests (no game file needed) |
| `docs\commands.md` | every command and setting |
| `ASSETS.md` | where every picture and sound comes from |
| `addon\ximap\LICENSE-minimapcontrol.txt` | minimapcontrol's licence (its rules and menu names are used) |

### Invariants

**Invariant:** hooks go in and come out, and textures are made and let go of, only on the thread that draws. Ashita runs an addon's load, unload and commands on the thread the command came on. So on Ashita ximap starts at its first `d3d_present`, and hands its unload to the DLL (`xm_uninstall_later`). Windower runs all of an addon's Lua on a thread of its own. So there `dll\windower\lua_module.c` makes `xm_install`, `xm_uninstall` and `xm_dat_load` at the next frame (`render_post`, `dll\render_call.h`), never on Windower's thread, and that thread never waits for it: Windower's render thread may be waiting for it to take an event (a packet, a key, the mouse), and a wait for the frame held both for 5 s (zone changes, 2026-12-01). The start (`windower\ximap\ximap.lua`) runs as a coroutine from the first frame after the load event: each such call suspends it until a later prerender finds it made (`collect`); commands that come meanwhile are made after it, and the packet and mouse events are not taken until it is done. It unloads through `xm_uninstall_later` as on Ashita. The map's picture is put into its texture at each Present (`gm_upload`).

**Invariant:** the game's code is called, and its memory written, only on the game's thread. On Ashita the addon asks from `d3d_present`, on it. Windower's build (`XM_WINDOWER`) does it at each Present (`game_present`): `xm_gm_player` answers what the last Present found (asked there while the addon has asked in the last two frames: not once it stops, as you zone), `xm_game_config` the value last read (each id asked, once a second), and `xm_map_follow` leaves an ask that the next Present carries out, once its map object's global still holds it. Reading the game's memory (`xm_mem_read`) is done from either thread.

**Invariant:** the game's code is found by its bytes, never at a fixed address. Every lookup goes through `xi_find` (`dll\xi_find.h`), in the DLL or through `xm_mem_find` from the Lua. A pattern that is missing, or found twice, leaves its feature off.

**Invariant:** the game's files are only read. The DLL opens them read-only (`dll\dat.h`, `dll\gamemap.h`). It writes only to paths the addon gives it, in the addon's folder or its config folder.

**Invariant:** the files Windower gets are plain Lua 5.1, with nothing of Ashita's. The shared logic (`xm_app.lua`) uses no ffi, no `struct` and no Ashita calls. Each loader's host gives it what only that loader can. `windower\MANIFEST` lists the files, and `tests\lua51_check.lua` checks them.

**Invariant:** every build's DLL has its own name (`ximap-<version>.dll`, `ximap-<version>-windower.dll`). A running game keeps a DLL of the same name loaded, so a reused name would run the old code. `tools\install.ps1` names it from `tools\xiver.py build`, and the addon removes the other versions' DLLs when it loads.

**Invariant:** the suite's shared files are changed only in xihdui. Its `tools/suite.py sync` copies them here. They are `dll\xi_find.h`, `dll\xi_chain.c`, `addon\ximap\xiupdate.lua`, `addon\ximap\xireport.lua`, `tests\lua51_check.lua`, `tests\test_xireport.lua`, `tools\xiver.py`, `tools\test_xiver.py`, `docs/ai.md` and the three workflows.

## How it works

The game draws its whole interface into a small render target (its menu canvas, 1010x568, for example): first a copy of the 3D scene, then every window; then it copies that onto the screen. The scene has a target of its own, the size of the game's background resolution, copied onto the screen first: one smaller than the screen would pass for the canvas by its size, so ximap looks for the canvas only after that copy (`settings.c`: `g_copies`). ximap's DLL (`dll\ximap.c`) hooks the game's Direct3D 8 device, on Ashita and on Windower alike (the same DLL; each loader's Lua entry calls it):

1. The map is the game's own by default: the picture its map screen shows for the zone's map you hold (read from the game's files, made off the game's thread and kept DXT), placed by the game's own mapping from the world to it, or a plain grid where you hold none (`empty_frame`, `g_gm_*`); the dots are ximap's own, from the game's entity list. In a zone whose map you lack, the grid is that map's squares from its record (`xm_empty_fit`: 32 of a 512-texel map's texels a square, the lines where the map's are), so the big map's band names them; with no map record, 20-yalm squares. With `map_source plugin` on Ashita, the Minimap plugin's map is drawn instead (the plugin is optional): its draws (from its map, a strip of two textures, to the end of that scene) are held instead of reaching the screen, and from its map draw ximap knows which part of the map the plugin shows (a mapping from the screen to the map texture, through any turn or scale the plugin applied).
2. In the next frame, right after the game copies the scene into its canvas, it draws the window, then the map in its own place and size, cropped to its own shape (a square, its corners rounded as far as you like, up to a circle) that never turns: with "turn the map with me" on, the map turns behind the crop and fills it. Then the vignette and border, the dots and arrow (moved with the map, keeping their size), the tracked target's and the current target's markers, and the window's lines and title over its edge.
3. It draws the window the way the game draws its windows in the window type it is set to. Each type has its own textures, colours and fades: the textures are read from the game's own files when the addon loads (read-only: each type's background, lines, corners and sides from `ROM\0\14` to `ROM\0\21`, the title letters, round buttons, menu font, menu cursor, compass pieces and day orbs from `ROM\119\51` (or another language's copy)), found by name, as the DXT bytes the game itself uploads; the files are only read, and nothing is copied or written beside them. A tracked target's name can come from the zone's entity list in the same files. xihdui knows textures by those bytes, so with xihdui they are in HD too. The way each type draws them (its fades, colours and blending: type 7 blends its frame over the background where the others add it) is measured from captures of the game's windows, all eight (`dll\typecol.h`).
4. It knows the window type the game is set to from the game's own windows: when the game draws in its interface with a 128x128 texture, its pixels (in whatever format the game keeps it) are compared with the eight types' backgrounds read from the files. The texture is only read, never copied. Until the game draws a window, it is type 1.
5. It hooks the device once, when it loads, and takes the hooks out when it unloads. If something hooked the device after it, that hook still calls it, so it stays in that chain as a hop: a single jump straight to the next, no work of its own. Its hops come out as soon as nothing is over them (when it loads again, or when a newer copy loads and asks the older ones), so reloads do not pile up in the draw path. Under a hook that speaks the suite's shared protocol (`xi_chain_next`, `xi_chain_relink`, which ximap answers too) it leaves the chain altogether, and such a hook unloading from under ximap leaves it the same way. What the game has set (its canvas, its textures) it asks of the device, not of the call that reached it, and it draws through the device like any other caller: so it works the same whether xihdui (or anything else) is hooked above or below it, and the order the addons load in does not matter. The hooks go in and come out, and the textures are made and let go, on the thread that draws (`dll/render_call.h`): the loaders run an addon's Lua elsewhere (Windower all of it; Ashita its load, unload and commands). On Windower the module posts those calls to the next frame and nothing waits for them: the start, a coroutine, goes on at a later prerender once each is made (with no frame, it just waits). On both loaders ximap starts at the first frame after its load (on Ashita a `/xm` command before then is kept and run just after), and its unload hands the hooks' removal to the DLL (`xm_uninstall_later`), made at the next frame with no one waiting: Ashita's frame runs the addon's `d3d_present` on the Lua a waiting thread would hold, and Windower may hold the game while it unloads an addon. Should that hand-off fail, ximap says so and stays hooked rather than unhook beside the game's drawing. The Present hook that makes these calls is put in only while it is in no chain: left under another addon's hook, it stays there and works from there (put in twice, it called round the chain for ever: 0.31.0.3).

The window is drawn the way the game draws its own (measured from frame captures of the game's windows): the background tiled 1:1 with the game's top-to-bottom fade, the corner pieces faded along the line, the top and bottom lines added on at the game's strength, the faint side lines, and for the title the game's three short pieces of line under it and its letters, each a texel into the one before.

## Each feature in detail

The game's own map screen keeps your marker where you were when it opened: the game sets it only then. With "Live
position on the game's map" (`/xm`, Map; `/xm follow on | off`; on by default), while that screen is open the DLL
sets it each frame as the game does (`xm_map_follow`; Windower: at the next Present, on the game's thread, if the map object's global still holds it): the code that sets it is found once (`B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 66 C7 86 74 06 00 00 9F 00`: the actors' object, the call for the player's actor; 0x48 on, the call for the player's map position), the map position written into the marker (+0x67A, +0x67C of the map object, for its map at +0xFC) and the facing into +0x688 (the actor's vtable 0x1C0, its +4). Nothing else of the screen's (its cursor, its view) is touched. Only on the player's own map: the map screen itself (not the region map or Wide Scan's list), opened from the menu (not from the region map, which can show another zone's), while it still shows the map (+0xFC) it showed as it opened, in the same zone; the DLL checks that index again before it calls the game.

The game's map points ("The game's map points" in `/xm`, Map, or `/xm points on | off`; on by default; "Point icon
size" beside it): the list the game's own map screen draws from, 640 records of 20 bytes in 20 blocks (word id, word type, word zone, byte map, byte: the point's bit in its type's registration mask, int x, int y, int height, in thousandths of a yalm). The DLL reads it from the game's own file (`xm_points_words`, `dll/gamemap.h`): file 55504 (found as the map pictures are, overlays first), item records of 0x400 bytes stored as the game's item files are (each byte rotated: read, rotated right 5), records 0xF600 to 0xF613 its 20 blocks, each 32 points from +4. So every zone's points are there from the start. Only if that file can't be read does it fall back to the game's memory, where the list is only while the game's map screen is open: its map object, a single one at a global found by the code that creates it (`A1 ?? ?? ?? ?? 33 DB 3B C3 75 25 68 54 0A 00 00`: the global, then its size, 0xA54), holds it at +0x6BC (+0x6B8: the blocks it has), each block copied as it is seen and kept in `mappoints.dat` (Ashita: `config\addons\ximap`; Windower: `addons\ximap\data`). `/xm points dump` writes what was found and where from.

The points shown are those of the zone you are in, on the map you are on (its number from the game's compass code, `xm_gm_player`): the game's map screen shows only its map's points, and another floor's lie where they are in the zone, over this map's picture. With the Minimap plugin's map (`map_source plugin`, or the game's own map switched off) the map isn't known, and every map's points of the zone are shown. Each is placed on the map as the tracked target is (the map's scale learned as you walk), inside the crop, on the small map and the big one.

Each type's icon number comes from the game's label table (found by `8B 3C D5 ?? ?? ?? ?? EB 08`; the same numbers are built in): 0x0C home point and telepoint, 0x0D survival guide, 0x0E zone change, 0x0F Atmos, 0x10 beginners' point, 0x11 up, 0x12 down, 0x13 waypoint, Eschan portal and Ethereal ingress. The DLL draws each as the map screen does (`dll/xm/pins.c`): the cells of its sprite in the game's sprite list `keytops3` (ROM\119\51: icon to sprite 516, 517, 522, 523, 524, 525, 526, 522), each a piece of a sheet with its corners and tint: `maphp`, `mapsg` and `mapat` whole, `photobut`'s lower-left piece tinted blue for zone changes and waypoints, a piece of `ustats` (ROM\0\13) for beginners' points, and two pieces of the menu cursor's `anc`, tinted, for the arrows. Those sheets are read from the game's files with the window's other pieces (xihdui's HD copies when its pack has them). Their sizes against each other are the game's; the home point keeps ximap's own turn and size. Seen on the test server, 2026-12-13: the map screen drew each of these, and only its map's.

A point the player hasn't registered flashes, as on the map screen. The registration bits the server sends are in a block the game's code hands out (`A0 ?? ?? ?? ?? 24 08 F6 D8 1B C0 25 ?? ?? ?? ?? C3`: a flag byte, bit 8 set once they've come, then the block's address), each kind's at its offset (home point +0x00, survival guide +0x10, waypoint +0x20, telepoint +0x30, Atmos (S) +0x34, Eschan portal +0x38; the other kinds are always registered), the record's own byte its bit; until the block has come every point of those kinds counts as unregistered, as the game's own check has it. The addon passes the icon with 0x100 added for such a point. The flash is the game's: its map entries' alpha (0 to 0x80) rises by 6 a 60th of a second, then for an unregistered one falls by 1.5 a 60th, and rises again (0.36 s in, 1.42 s out). The game counts at least a 60th a frame, so its own screen flashes faster above 60 FPS; ximap keeps real time.

Loading: `/addon unload minimapcontrol` (ximap replaces it), and `/addon load ximap`, before or after xihdui (either order works). To load it every time, put that line in your Ashita script in place of minimapcontrol's.

`/xm` opens the settings window (Ashita; on Windower every setting is a command), in tabs: **Window** (replacing the game's compass, where the map sits (or drag it while `/xm` is open), its size, square or a rectangle, the padding, all round or each side's own, the title and the window's opacity); **Contents** (the day, time and place, the zoom buttons and their sounds, the zone's name above the map, the text's size); **Map** (the zoom and its step, turning the map, its corners, vignette and border, the compass letters and the tracking marker, the dots, their colours and opacities); **Big map** (its opacity, turning, the squares round it, its dots' and arrow's sizes, its key or button); **Showing** (how the window opens and closes, and when the map shows); **Status**. Each setting says what it does when you hover over it. The plugin's theme does not matter: ximap crops the map itself and draws its own window.

Zoom buttons: a minus and a plus at the right of the window's bottom row, two of the game's round buttons (as on its config pages) drawn as the game draws them, lit orange when the mouse is over one and pressed down when clicked. Each press zooms the map a step (`zoom_step`, 0.1) for the zone you are in. The click they make is the game's own: once the game has played its button click (click any of its buttons), ximap plays a copy of that sound (click.wav until then, if there is one), at the game's volume. The hover is the game's se000001 at 48 kHz, made once from the game's files into the addon's folder and played at the volume the game gives its click (-10 dB until the game has played one, on a fresh install). The "Button sounds" slider takes them down from there; with the game's sound off (its configuration's 0007: Ashita's boot config, Windower the game's registry key, `xm_game_registry`) they make none.

With a controller (XInput): the zoom buttons are a stop in the game's own Y cycle (the chat log, the buffs, the menu when it is open), right after the buffs, while the map is shown. Left and right move between minus and plus, A zooms, and Y moves on (B gives the cursor back where it was); while the buttons have the cursor the game does not see those presses, and any other button goes to the game and gives it the cursor back. The sticks are left to the game.

The tracked target (the game's Wide Scan track) is on the map as the compass shows it: the compass's tracking arrow, pointing down, its tip at the target's place, or astride the map's edge (on the line toward it, over the window's frame) when it is further than the map shows. It and the menu cursor on the zoom buttons animate as the game's own do: in the frame the game shows, and when the game shows none, on in the order and at the pace learned from it. Where a place is on the map is learned as you walk (the Minimap plugin keeps you at its middle; your position against the map there gives the map's scale and place), and kept for each zone: in a zone not seen yet, walk a few yalms first.

The distance to the tracked target, beside its name ("Distance to the tracked target" in `/xm`, Map, or
`/xm trackdist on | off`; on by default): ximap's own, the same on both loaders, needing no other addon. While the
game draws the target (near enough), from where it draws it, each frame; otherwise from where its track packets (about every 0.4 s) say it is. The straight-line distance from you, height included, in yalms.

The compass's directions: its own N, E, S and W (N in red) astride the map's edge, each where its direction is on
the map, so they turn with it, or only N (`/xm compass on | north | off`, or in `/xm`), drawn with the game's
interface (in HD with xihdui). Their size and the tracked target's marker's are sliders in `/xm` (1: the game's compass's own).

The window's bottom row: what the line under the game's compass says (its day's orb and the time, and where you are,
each on or off: `/xm time on | off`, `/xm place on | off`, or in `/xm`), read from the game's own drawing of it (the
compass's line is left as it is) and drawn again in the game's font, at the left; the zoom buttons at the right; below them, while you track a target, its name. The text is the game's own size times "Text size", however wide the window: it never grows with a wider one, and shrinks only when the line does not fit (where it would be too small beside the buttons it takes a row of its own). The window is a row taller only while there is a name. Above the map, the zone's
name, if you want it (`/xm zone on | off`, or "Zone name" in `/xm`, Contents): in a row of its own, with its own
padding above it and below it (its "Padding" there, or `/xm zonepad <n>`; until set, the window's padding; at least 7
with a title). Too long for the window it is cut with "...", or, if you like ("Wrap a long name", `/xm zonewrap on |
off`), on up to three lines broken at its spaces or after a dash (one word too long is still cut). Left of it, the weather's icon when the game's compass shows one ("Weather", `/xm`, Contents; the game's own element icons, read from its files and recognised as the game draws them under its compass). Zoning, the old zone's place, time and weather are forgotten, not shown in the new zone until the game's compass shows them again.

Replacing the game's compass (`/xm compass replace | keep`, or "Replace the game's compass" in `/xm`, Window): the
compass and the line under it are not drawn, and the map's window takes their place, docked as the game docks its windows (at its left margin, two texels above the window below, the chat log), with the day, time and place in it; it shows whenever the game shows its compass, and never in cutscenes. It overrides the placement, the time and place options and "When the map shows". It comes and goes at once with the game's Window Effect off and with the Window Effect on, as set in "Opening and closing" (below).

With the game's Window Effect off (Config > Windows > Shared), the map shows and hides at once, as the game's windows do. With it on, the window opens and closes as the game's windows do (measured from the game's own drawing): it grows from its middle, empty, over about 0.4 s, with a faint copy of it growing past it and fading, and the map, buttons and text show once it is open; closing, the same backwards at half opacity, its contents gone at once. Its length is the game's own (read from the game, never written): 25 steps at the game's pace (60 a second, however fast frames are drawn), or with xihdui's "Window animation speed" the length xihdui sets, by real time, so the map's window keeps pace with the game's at any speed. Or it fades in and out (replacing the compass: as much as the compass shows), or comes and goes
at once (`/xm effect game | fade | instant`, or "Opening and closing" in `/xm`, Showing). With the window's
opacity at 0 there is no window to animate: the map comes and goes at once.

The window's own opacity (its background, frame and title) is apart from the map's, the buttons' and the text's: a slider in `/xm`, or `/xm frame <0..1>` (0: no window, only what is in it).

Commands (all of them, with every setting's name: [docs/commands.md](docs/commands.md); on Windower `//xm`): `/xm`,
`/xm status [all]`, `/xm on | off`, `/xm size <n>`, `/xm pad <n>`,
`/xm title <words> | none`, `/xm radius <n>`, `/xm vignette <0..1>`, `/xm border <RRGGBB> | off` (with its opacity:
`/xm set border_color AARRGGBB`),
`/xm turn north | me | camera`, `/xm buttons on | off`, `/xm compass on | north | off`, `/xm time on | off`,
`/xm place on | off`, `/xm zone on | off`, `/xm trackdist on | off`, `/xm points on | off`, `/xm compass replace | keep`, `/xm effect game | fade | instant`,
`/xm frame <0..1>`, `/xm big`, `/xm text <0.4..2>` (the window's text, time, place, zone and tracked name, smaller or larger
than the game's own), `/xm zonepad <n> | -1`, `/xm perf` (for ten seconds, ximap's time a
frame: the DLL's, less the game's below it, and the addon's). Sizes are in the game's interface units (a 95-unit map is about 360 pixels at 4K). The map is square, or with "Square (1:1)" off in `/xm` (or `/xm height <n>`, `/xm square`) a rectangle: its width the map size, its height its own; the plugin is told the larger side, so it draws all the rectangle shows, and the corner radius goes up to half the smaller side (a pill).

The map's size is ximap's: a larger map shows the same part of the map larger (the zoom shows more or less of it). The plugin is still told the size and place (`/minimap scale`, `/minimap pos`). The mouse wheel over the map itself (its shape, rounded corners and all; not the rest of the window) zooms a step by ximap's zoom step (`zoom_step`, "Zoom step" in `/xm`, Map), remembered for the zone like the buttons' zoom, and the game does not see it.

The big map (`/xm big`, or the controller's Start: the game does not see it, so its log-out window does not open; a toggle, and a key or another button instead, in `/xm`, Big map): a large square, 70% of the screen's shorter side, in its middle, north up (or turned with the camera: "Turned with the camera" in `/xm`, Big map), drawn after the game's interface so it is over everything, with no window and see-through by its "Opacity", so you can play on under it. Round it, a band split at the map's squares, each with its letter (A to O, above and below) or number (1 to 15, left and right), as the game's "(G-7)" counts them ("Squares round it"). It stays shown whatever hides the small map, and hides only while the game's own map screen is open. Its dots, their outline and its arrow have their own sizes.

The dots are the game's own map-screen orbs (on by default, "The game's map dots" in `/xm`, Map): red for monsters, green for NPCs, blue for players (`markred`, `markgree`, `markblue`, read from the game's files, so xihdui draws them in HD); with `map_source plugin`, which dot is which is told by the colour the plugin gives each. Your own marker can be the plugin's arrow or the game's map screen's ("My arrow" in `/xm`, Map): its red orb (`marker`) with the tracking arrow on its edge pointing as you face, on both maps. It is as long as the plugin's arrow, so "My arrow size" sizes it too. xihdui draws its HD art only in the game's interface canvas, and the maps are drawn on the screen: ximap reads xihdui's HD pictures of the orbs and markers from xihdui's own pack (`addons\xihdui\xh_textures.bin`; by the same hash it keys them by) and draws those, when xihdui has them (read again when xihdui rebuilds its pack). The small map stays as it is. Its zoom is its own, kept for each zone (until set, half the small map's); the mouse wheel over it changes it. While it is open the plugin draws at the zoom of the two that shows more, and each map is cropped and scaled from that. Its key is not seen by the game, except while the chat line is open (a button never is).

The Minimap plugin builds each zone's map bitmap a pixel at a time through GDI+ (`GdipBitmapSetPixel`): with the Remapster maps (2048x2048, through Pivot), about 350 ms on the game's thread at every zone-in. ximap patches only the plugin's own imports of three GDI+ calls (`dll\gdiphook.h`): its 32-bit map bitmaps get memory of ximap's, and each pixel is written straight into it (about 15 ms for a 2048x2048 map; `tests\test_gdip.exe` checks it pixel for pixel against GDI+'s own). `/xm status all` says whether it is on. The plugin unloaded and loaded again (`/unload minimap`, `/load minimap`), it is patched again within a few seconds.

### The game's own map

By default (`map_source game`), and wherever the Minimap plugin draws no map with `map_source plugin` (it is not loaded, as always on Windower; or it hides a map you have not found), ximap draws the game's own, as its map screen and compass line have it (`dll\gamemap.h`, all found in FFXiMain by pattern):

- **The map table:** 14-byte records (+0 zone, +2 map number, +4 kind: low nibble the set of files its picture is in, high the set of key items; +5 scale, +6 key item, +8 picture, +0x0A and +0x0C offsets in map pixels).
- **Which map you are on:** the compass line's own call (the zone's map regions decide it, floor by floor), and where on it: the game's map-pixel function, `px = round(0.2 scale x + 0.5) - offx`, `py = -round(0.2 scale y + 0.5) - offy`, a 512-pixel picture with 32-pixel squares (A = 16..47).
- **The picture:** file 5312, 53295 or 54295 plus the record's word, through `FTABLE.DAT`/`VTABLE.DAT`; DXT3, DXT1 or 8-bit with a palette, read by the chunk reader the window's pieces use (`dll\dat.h`: `dat_next`, `dat_image`, which read nothing past a chunk cut short). XIPivot's overlays are read first (Ashita's `pivot.ini`, Windower's `addons\XIPivot\data\settings.xml`), so Remapster's 2048-pixel maps. A thread of ours reads and decodes it and makes every level; DXT stays DXT, made opaque (its alpha is the game's half; a DXT1 block of three colours and a hole is made again without the hole). See-through texels (some of Remapster's DXT3 maps have dark ones) are mixed with the opaque ones round them by their alpha, and DXT3 blocks holding one encoded again (`gm_flatten`). An 8-bit map (flag 0xB1, the game's and Remapster's) has a word (10) before its palette (`dat_image`): read from 4 bytes early, every texel took a neighbouring palette entry's colour.
- **Putting it in:** at every Present (`hk_Present`, drawn or not), on the thread that draws: a frame makes its texture, then 512 KB a frame are copied in; it is drawn once all of it is in. One the addon no longer asks for is dropped. The addon asks for the picture as soon as you are in a zone (`xm_gm_load`), before the window shows, so it is in by then; while a picture is still being made the window waits (3 seconds at most, then the grid), or keeps the last picture drawn of the same zone (another floor's), you placed on it by its own fit. `xm_gm` names the picture its place is for, and the DLL draws only that one.
- **Two pictures kept:** the one drawn and the one before it (`g_gm_s`), so going back and forth over a floor's edge reads nothing again. The cost: up to 5.6 MB more (a second 2048-texel Remapster picture with its levels; 350 KB for the game's 512-texel ones), in system memory and the video card's.
- **When it cannot be read:** `xm_gm_load` answers -1 for none (no such picture, or not one ximap reads: not asked again until the overlays change) and -2 for not now (the file locked, or the memory or its texture not had: asked again every 10 seconds). `/xm status` says the map couldn't be read, and `/xm status all` names the file. The key item it needs is checked as the game's map screen does.
- **Its zoom:** 100 yalms across the map at zoom 1, as the plugin's (measured in zones of different scale).

### The game's sheets ximap draws, and xihdui's pictures of them

ximap draws pieces of the game's 64x64 sheets on the screen, from xihdui's HD picture of the sheet when its pack has one and xihdui is live with its HD art on (its shared state's `hdart`; an older xihdui's state without it, live alone); otherwise the game's own (`textures.c`: `tex_hd`, `hd_on`). A cell drawn for two things, in two tints, has to look right in both, in xihdui's picture too: check a new pack with `XM_HDPACK=<xh_textures.bin> python tests\test_layout.py` before it is installed.

| Sheet | Cell (texels: x0,y0-x1,y1) | Drawn for | Tint |
|---|---|---|---|
| The tracking arrow's (maparrow) | 1,41-21,64 | your arrow (`map.c` `draw_player`); from xihdui's extra picture of it (text set 102, after the sheet's) when there is one | `803141` |
| The tracking arrow's | six frames, in the game's order: 1,9-21,32; 22,9-42,32; 43,9-63,32; 1,41-21,64; 22,41-42,64; 43,41-63,64, about 100 ms each | the Wide Scan arrow (`pins.c` `draw_track`) | `c02080f0` (`track_color`) |
| The markers' | 32,16-48,32 | your ball (`marks.c` `ballx`, made into a picture of its own) | `808080` |
| The menu cursor's | six frames, in the game's order: 0,22-32,42; 0,43-32,63; 32,1-64,21; 32,22-64,42; 32,43-64,63; 0,1-32,21, about 65 ms each | the target's cursor (`pins.c`) | `808080` |
| The three orbs' (red, green, blue) | each whole | the dots (`marks.c` `orbx`); the party's: a grey copy, in the party's colour | white (the party's: its colour) |
| The days' balls | 16-texel cells, 4 a row | the day's orb under the map | `61808080` |

The cell 1,41-21,64 is both: the game's Wide Scan arrow shows it as its fourth frame in blue, and your arrow in red. The frame orders and times were read from the game (`/xm status all`, the menu open and Wide Scan tracking, 2026-12-01).

### The two loaders

The logic is `addon\ximap\xm_app.lua`, plain Lua 5.1 (Windower's): no ffi, struct or Ashita. Each loader gives it what only it can (`app.init(host)`): Ashita's `xm_host_ashita.lua`, Windower's `windower\ximap\xm_host_windower.lua` (events, settings, messages, paths, the DLL). The game is asked through `xm_game.lua`, its memory read through the DLL (`xm_mem_find`, `xm_mem_read`; Windower's addons cannot read it), packets with `xm_bytes.lua`. Windower's host keeps each answer of its API for the frame (`host.frame()` at each prerender): `get_party`, `get_player`, `get_info` and each `get_mob_by_index` build tables of Lua, and the logic asks the same ones many times a frame (`xm_game.lua`'s `mob(i)` gives a monster's kind, HP and claim from one lookup). Its `/xm perf` times with the module's `clock()` (QueryPerformanceCounter; Windower's `os.clock` is a millisecond's grain).

The DLL's exports are declared once, in `xm_cdef.lua`: Ashita's ffi reads the text; on Windower the DLL is a Lua C module (`ximap-<version>-windower.dll`, `dll\windower\lua_module.c`, linked against Windower's `LuaCore.dll` through an import library made from `luacore.def` at build time) whose one caller calls any export from a short signature made from its declaration (every argument four bytes, every result an int, an unsigned, a float or none). Buffers are its own, indexed from 0 as ffi's arrays. `tests\test_native.lua` checks each declaration against the C.

The addon calls `xm_alive` each frame: a DLL unheard for 30 frames (its addon stopped without its unload, as Ashita does on a Lua error) passes everything through until it is heard again.

## Build, install and release from source

```bash
powershell -File tools\install.ps1
```

builds the DLL (WSL with MinGW), runs the tests, and copies the addon to `ashita\addons\ximap` (a folder of its own). Then, in game: `/addon load ximap` (in place of minimapcontrol), before or after xihdui; either order works.

Settings for your machine go in `local.env` beside this README (not committed), one `KEY=value` a line:

| Key | For |
|---|---|
| `XM_ASHITA` | The Ashita folder (a Windows path): where `install.ps1` copies the addon, and whose `addons\xihdui\captures` the layout tests replay |
| `XM_FFXI` | The game's folder (where `ROM` is), for the DAT test and the replay tool; else the `SquareEnix\FINAL FANTASY XI` beside Ashita's |
| `XM_CAPTURES` | The captures to replay, if not under `XM_ASHITA` |
| `XM_WINDOWER` | The Windower folder: `install.ps1` then installs Windower's build too, from the same run (`-AshitaOnly`: Ashita's alone) |

`powershell -File tools\install.ps1 -Windower <Windower folder>` installs Windower's build (the files `windower\MANIFEST` lists) in `Windower\addons\ximap`; add `-Ashita <folder>` for both. Then `//lua load ximap`. The Ashita folder is needed either way (`-Ashita` or `XM_ASHITA`): the tests use it. Install both from one run (or set `XM_WINDOWER`), not two: the build's version comes from git, and a commit between two runs names the second's files with another.

### Versions and releases

Changes land on main one at a time, each tested; players get them in releases, made when the maintainer decides, on GitHub, from main.

- **The version in the repo is always a release's** (0.31.0): the last one, until the next is made. Only a release sets it, in both loaders' entries (`addon.version`, `_addon.version`); no change and no pull request touches them or CHANGELOG.md.
- **A build between releases** is the last release and a fourth number: how many commits it has since that release, merged branches' too (0.31.0.7). It is worked out from git when you build (`python tools/xiver.py build`), never committed: `tools/install.ps1` builds the DLL with it in its name (`-Version` to name it otherwise) and writes it into the entries it installs. Every build's DLL has its own name, since a running game keeps a DLL of the same name loaded, and the addon removes the other versions' and builds' DLLs from its folder when it loads. The update check compares the numbers (0.31.0 < 0.31.0.7 < 0.31.1), so a build is never told a release is out unless a newer one is.
- **Between releases**, each change says what it does for a player in a file of its own, `changes/<name>.md` ([changes/README.md](changes/README.md)); lines only contributors care about start `- For contributors: `. Two changes never touch the same file. `python tools/xiver.py pending` lists what the next release would hold.
- **Checks:** `.github/workflows/checks.yml` runs on every push to main and every pull request: `tools/ci.sh` (what needs no game: the DLL build, the Lua tests, the Python, nothing that must not be shared), `tools/xiver.py check` (the version and the change files follow these rules) and, on a pull request, `tools/xiver.py pr` (it leaves the version and CHANGELOG.md alone).
- **Making a release:** on GitHub, Actions, **prepare release**, Run workflow on main: patch (0.31.0 to 0.31.1), minor (0.32.0), major (1.0.0), or an exact version; "dry run" makes and tests it without pushing anything. `.github/workflows/prepare-release.yml` gathers the change files into CHANGELOG.md as `## X (date)`, in the order they came onto main, and deletes them, sets X in both entries (`tools/xiver.py release`), runs `tools/ci.sh` and `tools/release.sh` on that, commits `X: release`, tags `vX`, and pushes both at once (nothing is pushed if main moved on meanwhile: run it again). Pull main afterwards: the release commit is GitHub's. If main is protected so that GitHub Actions may not push to it: a repository secret `RELEASE_TOKEN` (a token that may), or let GitHub Actions bypass the rule.
- **The GitHub release** follows: `.github/workflows/release.yml` packs the zips from the tag with `tools/release.sh` on GitHub's Ubuntu runner, checks every zip is version X's, writes `SHA256SUMS.txt`, and creates the release "ximap X": its notes the `## X (date)` section of CHANGELOG.md and the SHA-256s, the zips and `SHA256SUMS.txt` attached; a pre-release while the workflow's `PRERELEASE` is `'true'`. A run that failed after the tag was pushed: Actions, **release**, Run workflow with the tag (a tag already released is left alone).
- **A fix for a released version** that can't wait: a branch from its tag, the fix and its `changes/` file, then `python tools/xiver.py release X` there, a commit `X: release` and its tag `vX`, the tag pushed on its own (`release.yml` publishes it), and the branch merged back into main.
- **Packing:** `bash tools/release.sh` (in WSL) packs `build/release/ximap-<version>.zip` (Ashita) and `ximap-<version>-windower.zip`. It packs only a release as made (`tools/xiver.py packable`: nothing waiting in `changes/`, the changelog's newest section the version's).
- The three workflows and `tools/xiver.py` (with `tools/test_xiver.py`) are the same files in every xirefined repo: changed in xihdui, copied by its `tools/suite.py sync`.

## Testing without the game

### On each Direct3D 8

`python tools\wrappers.py [dll]` runs the whole layout test (below) once per Direct3D 8 that players use, each in `build\wrappers\<name>` with a copy of `replay.exe` (a `d3d8.dll` beside the program wins the DLL search): Windows' own; DXVK (its `d3d8.dll` and `d3d9.dll` from the game's folder, `XM_FFXI`, if it has them); crosire's d3d8to9 (on Direct3D 9); dgVoodoo2 with its output on Direct3D 11 and on Direct3D 12. The wrappers are downloaded by hand into `build\wrappers\dl` (not committed): `d3d8to9.dll`, `dgv_D3D8.dll` (dgVoodoo2's `MS\x86\D3D8.dll`) and `dgVoodoo.conf` (set windowed, no watermark, its output API per run). A setup whose files are missing is skipped. `replay.exe` says which `d3d8.dll` it ran on and which APIs that brought in (`d3d8: <path>; loaded: ...`), so each run shows it used the one it should; the test prints that line once. All five pass the same checks.

### The replay tool and the tests

`dll\replay.exe` plays a frame captured with xihdui's `/xh capture` through the DLL (and optionally xihdui) and saves it as a BMP:

```bash
dll\replay.exe <capture.txt> out.bmp dll\ximap-<version>.dll radius=47 forcemap xihdui=<dll>,<sheet>,<glyphs>,<textures>
```

`forcemap` makes the plugin's draws opaque (captures are often taken with a menu open, when the map is faded out); `dat=<the game's folder>` is where the window's pieces are read from (the installed game by default) and `type=1..8` the window type drawn; `x= y= size= radius= border= bw= vignette=` set the map's place and look. Every option (xihdui's load order, the time and place line, a tracked name, replacing the compass, the Window Effect at a step, ...) is listed at the top of `dll\replay.c`; `bench=<n> prof` times it (the frame played n times: the replay's time a frame, and ximap's own). `tests\test_addon.lua` runs the addon under LuaJIT with a stand-in Ashita; `tests\test_dat.exe <dll> <the game's folder>` checks the pieces read from the game's files; `python tests\test_layout.py [dll] [capture.txt]` plays xihdui's in-game captures (the newest with the map and the compass in it) through `replay.exe` with different options and checks the window's layout and drawing: the padding, the rows, the text size, the zone's name, round corners, the window's opacity, docking in the compass's place. `--only <group>[,<group>...]` runs only those groups (their functions' names), after the few checks they share: xihdui's install runs `XM_HDPACK=<its new pack> python tests\test_layout.py --only point_red` before it installs a pack. It exits 0 when they pass, 1 on a failure, and 0 with a message when there is no DLL, capture or xihdui to try. `tests\test_gamemap.exe <the game's folder>` reads every picture of the three sets of map files (any it cannot read fails), and pictures it makes (a file cut short, DXT1's 3-colour blocks); `tests\test_native.lua` checks the exports' declarations against the C; `tests\test_wmodule.exe <Windower folder> <dll>` runs Windower's build in Windower's own Lua (its `LuaCore.dll`); `tests\test_windower.lua` runs Windower's entry on stand-ins for its API; `tests\lua51_check.lua` checks every file Windower gets is plain Lua 5.1 with nothing of Ashita's. `tools\install.ps1` runs all of them before it installs.

### Measuring a window type (how `typecol.h` was made)

Done for all eight types. With the game set to the window type and a titled window on screen, `/xh capture`. ximap 0.8's learner (the build before 0.9, with the replay tool of commit 030bba0) replayed on that capture with `cache=<folder>` writes the recipe it learned to `<folder>\window.bin`; then

```bash
python tools\typecol.py <type>=<folder>\window.bin
```

writes that type's colours into `dll\typecol.h` (only numbers; it refuses a type whose geometry differs from the DLL's). Rebuild, and replay the capture with `type=<type>` to compare with the game's own window.
