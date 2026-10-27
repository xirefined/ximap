# minimapnative

An Ashita v4 addon that makes the **Minimap** plugin (by atom0s) part of FINAL FANTASY XI's own interface instead of
something drawn on top of it.

- The map sits in a window of the game's own kind, in whichever window type the game is set to (the background,
  the lines, the corners and a title in the game's window-title letters), drawn with the game's own textures, states
  and colours, and following the game when its window type changes.
- The window and the map are drawn **into the game's interface layer**, under every game window: open a menu and it
  goes over the map, as game windows go over each other.
- A larger map makes a larger window; the lines, stripes and title stay the size of the game's interface.
- With **hdui** loaded, hdui draws all of it in HD like the rest of the interface (it sees the window as the game's
  own). Without hdui it looks exactly like the game's own windows, at the game's interface resolution. minimapnative
  does not need hdui.
- It also does what the **minimapcontrol** addon did (by onimitch, MIT): hides the map in menus, fights, cutscenes,
  while the chat log is expanded..., as you choose, and remembers its zoom in each zone. It reads minimapcontrol's
  settings for your character the first time it runs. Use one or the other.

## How it works

The game draws its whole interface into a small render target (its menu canvas, 1010x568 here): first a copy of the
3D scene, then every window; then it copies that onto the screen. The Minimap plugin draws its map, dots and arrow
afterwards, straight onto the screen. minimapnative's DLL (`dll\minimapnative.c`) hooks the game's Direct3D 8 device:

1. It holds the plugin's draws (from its map, a strip of two textures, to the end of that scene) instead of letting
   them reach the screen.
2. From the plugin's map draw it knows which part of the map the plugin shows (a mapping from the screen to the map
   texture, through any turn or scale the plugin applied). In the next frame, right after the game copies the scene
   into its canvas, it draws the window, then that map again in its own place and size, cropped to its own shape (a
   square, its corners rounded as far as you like, up to a circle) that never turns: with "turn the map with me" on,
   the map turns behind the crop and fills it. Then the vignette and border, the plugin's dots and arrow (moved with the
   map, keeping their size), and the window's lines and title over its edge.
3. It draws the window the way the game draws its windows in the window type it is set to. Each type has its own
   textures, colours and fades: the textures are read from the game's own files when the addon loads (read-only: each
   type's background, lines, corners and sides from `ROM\0\14` to `ROM\0\21`, the title letters, round buttons, menu
   font, menu cursor, compass pieces and day orbs from `ROM\119\51` (or another language's copy)), found by name, as the
   DXT bytes the game itself uploads; the files are only read, and nothing is copied or written beside them. A tracked
   target's name can come from the zone's entity list in the same files. hdui knows textures by those bytes, so with
   hdui they are in HD too. The way each type draws them (its fades, colours and blending: type 7 blends its frame over
   the background where the others add it) is measured from captures of the game's windows, all eight (`dll\typecol.h`).
4. It knows the window type the game is set to from the game's own windows: when the game draws in its interface
   with a 128x128 texture, its pixels (in whatever format the game keeps it) are compared with the eight types'
   backgrounds read from the files. The texture is only read, never copied. Until the game draws a window, it is
   type 1.
5. It hooks the device once, when it loads, and takes the hooks out when it unloads. If something hooked the device
   after it, that hook still calls it, so it stays in that chain as a hop: a single jump straight to the next, no work
   of its own. Its hops come out as soon as nothing is over them (when it loads again, or when a newer copy loads and
   asks the older ones, 0.18.5 on), so reloads do not pile up in the draw path. Under a hook that speaks our addons'
   shared protocol (hdui 0.12.8 on: `xi_chain_next`, `xi_chain_relink`, which minimapnative answers too) it leaves the
   chain altogether, and such a hook unloading from under minimapnative leaves it the same way. What the game has set (its canvas, its textures) it
   asks of the device, not of the call that reached it, and it draws through the device like any other caller: so it
   works the same whether hdui (or anything else) is hooked above or below it, and the order the addons load in does
   not matter.

The window is drawn the way the game draws its own (measured from frame captures of the game's windows): the
background tiled 1:1 with the game's top-to-bottom fade, the corner pieces faded along the line, the top and bottom
lines added on at the game's strength, the faint side lines, and for the title the game's three short pieces of line
under it and its letters, each a texel into the one before.

## Install and use

From a release: extract `minimapnative-<version>.zip` into your Ashita v4 folder (it lands in
`addons\minimapnative`), then `/addon load minimapnative` in game.

From source:

```bash
powershell -File tools\install.ps1
```

Settings for your machine go in `local.env` beside this README (not committed), one `KEY=value` a line:

| Key | For |
|---|---|
| `MMN_ASHITA` | The Ashita folder (a Windows path): where `install.ps1` copies the addon, and whose `addons\hdui\captures` the layout tests replay |
| `MMN_FFXI` | The game's folder (where `ROM` is), for the DAT test and the replay tool; else the `SquareEnix\FINAL FANTASY XI` beside Ashita's |
| `MMN_CAPTURES` | The captures to replay, if not under `MMN_ASHITA` |

`bash tools/release.sh` (in WSL) packs `build/release/minimapnative-<version>.zip` for a release.

builds the DLL (WSL with MinGW), runs the tests, and copies the addon to `ashita\addons\minimapnative` (a folder of
its own). Then, in game (your steps):

1. `/addon unload minimapcontrol` (minimapnative replaces it), and `/addon load minimapnative`, before or after hdui
   (either order works). To load it every time, put that line in your Ashita script in place of minimapcontrol's.
2. `/mmn` opens the settings window, in tabs: **Window** (replacing the game's compass, where the map sits (or drag
   it while `/mmn` is open), its size, square or a rectangle, the padding, all round or each side's own, the title and
   the window's opacity); **Contents** (the day, time and place, the zoom buttons and their sounds, the zone's name
   above the map, the text's size); **Map** (the zoom and its step, turning the map, its corners, vignette and
   border, the compass letters and the tracking marker, the dots, their colours and opacities: the plugin's own
   settings); **Showing** (how the window opens and closes, and when the map shows); **Status**. Each setting says
   what it does when you hover over it. The plugin's theme does not matter: minimapnative crops the map itself and
   draws its own window.

Zoom buttons: a minus and a plus at the right of the window's bottom row, two of the game's
round buttons (as on its config pages) drawn as the game draws them, lit orange when the mouse is over one and pressed
down when clicked. Each press zooms the map a step (`zoom_step`, 0.25) for the zone you are in. The click they make is
the game's own: once the game has played its button click (click any of its buttons), minimapnative plays a copy of that
sound (click.wav until then, if there is one), at the game's volume. The hover is the game's se000001 at 48 kHz, made
once from the game's files into the addon's folder and played at the volume the game gives its click. The "Button
sounds" slider takes them down from there; with the game's sound off (its configuration) they make none.

With a controller (XInput): the zoom buttons are a stop in the game's own Y cycle (the chat log, the buffs, the menu
when it is open), right after the buffs, while the map is shown. Left and right move between minus and plus, A zooms,
and Y moves on (B gives the cursor back where it was); while the buttons have the cursor the game does not see those
presses, and any other button goes to the game and gives it the cursor back. The sticks are left to the game.

The tracked target (the game's Wide Scan track) is on the map as the compass shows it: the compass's tracking arrow,
pointing down, its tip at the target's place, or astride the map's edge (on the line toward it, over the window's frame)
when it is further than the map shows. It and the menu cursor on the zoom buttons animate as the game's own do: in the
frame the game shows, and when the game shows none, on in the order and at the pace learned from it. Where a place is on
the map is learned as you walk (the Minimap plugin keeps you at its middle; your position against the map there gives
the map's scale and place), and kept for each zone: in a zone not seen yet, walk a few yalms first.

The compass's directions: its own N, E, S and W (N in red) astride the map's edge, each where its direction is on
the map, so they turn with it, or only N (`/mmn compass on | north | off`, or in `/mmn`), drawn with the game's
interface (in HD with hdui). Their size and the tracked target's marker's
are sliders in `/mmn` (1: the game's compass's own).

The window's bottom row: what the line under the game's compass says (its day's orb and the time, and where you are,
each on or off: `/mmn time on | off`, `/mmn place on | off`, or in `/mmn`), read from the game's own drawing of it (the
compass's line is left as it is) and drawn again in the game's font, at the left; the zoom buttons at the right; below
them, while you track a target, its name. The text is the game's own size times "Text size", however wide the window: it
never grows with a wider one, and shrinks only when the line does not fit (where it would be too small beside the
buttons it takes a row of its own). The window is a row taller only while there is a name. Above the map, the zone's
name, if you want it (`/mmn zone on | off`, or "Zone name" in `/mmn`, Contents): in a row of its own, with its own
padding above it and below it (its "Padding" there, or `/mmn zonepad <n>`; until set, the window's padding; at least 7
with a title). Too long for the window it is cut with "...", or, if you like ("Wrap a long name", `/mmn zonewrap on |
off`), on up to three lines broken at its spaces or after a dash (one word too long is still cut). Left of it, the
weather's icon when the game's compass shows one ("Weather", `/mmn`, Contents; the game's own element icons, read from
its files and recognised as the game draws them under its compass). Zoning, the old zone's place, time and weather are
forgotten, not shown in the new zone until the game's compass shows them again.

Replacing the game's compass (`/mmn compass replace | keep`, or "Replace the game's compass" in `/mmn`, Window): the
compass and the line under it are not drawn, and the map's window takes their place, docked as the game docks
its windows (at its left margin, two texels above the window below, the chat log), with the day, time and place in
it; it shows whenever the game shows its compass, and never in cutscenes. It overrides the placement, the time and
place options and "When the map shows". It comes and goes at once with the game's Window Effect off and
with the Window Effect on, as set in "Opening and closing" (below).

With the game's Window Effect off (Config > Windows > Shared), the map shows and hides at once, as the game's windows
do. With it on, the window opens and closes as the game's windows do (measured from the game's own drawing): it grows
from its middle, empty, over about 0.4 s, with a faint copy of it growing past it and fading, and the map, buttons and
text show once it is open; closing, the same backwards at half opacity, its contents gone at once. Its length is the
game's own (read from the game, never written): 25 steps at the game's pace (60 a second, however fast frames are
drawn), or with hdui's "Window animation speed" the length hdui sets, by real time, so the map's window keeps pace with
the game's at any speed. Or it fades in and out (replacing the compass: as much as the compass shows), or comes and goes
at once (`/mmn effect game | fade | instant`, or "Opening and closing" in `/mmn`, Showing). With the window's
opacity at 0 there is no window to animate: the map comes and goes at once.

The window's own opacity (its background, frame and title) is apart from the map's, the buttons' and the text's: a
slider in `/mmn`, or `/mmn frame <0..1>` (0: no window, only what is in it).

Commands: `/mmn`, `/mmn status`, `/mmn on | off`, `/mmn size <n>`, `/mmn pad <n>`,
`/mmn title <word> | none`, `/mmn radius <n>`, `/mmn vignette <0..1>`, `/mmn border <RRGGBB | AARRGGBB | off>`,
`/mmn turn north | me | camera`, `/mmn buttons on | off`, `/mmn compass on | north | off`, `/mmn time on | off`,
`/mmn place on | off`, `/mmn zone on | off`, `/mmn compass replace | keep`, `/mmn effect game | fade | instant`,
`/mmn frame <0..1>`, `/mmn big`, `/mmn text <0.4..2>` (the window's text, time, place, zone and tracked name, smaller or larger
than the game's own), `/mmn zonepad <n> | -1`, `/mmn perf` (for ten seconds, minimapnative's time a
frame: the DLL's, less the game's below it, and the addon's).
Sizes are in the game's interface units (a 95-unit map is about 360 pixels at 4K). The map is square, or with "Square
(1:1)" off in `/mmn` (or `/mmn height <n>`, `/mmn square`) a rectangle: its width the map size, its height its own;
the plugin is told the larger side, so it draws all the rectangle shows, and the corner radius goes up to half the
smaller side (a pill).

The map's size is minimapnative's: a larger map shows the same part of the map larger (the zoom shows more or less of
it). The plugin is still told the size and place (`/minimap scale`, `/minimap pos`). The mouse wheel over the map itself
(its shape, rounded corners and all; not the rest of the window) zooms a step by the plugin's zoom step ("Zoom step" in
`/mmn`, Map), remembered for the zone like the buttons' zoom, and the game does not see it.

The big map (`/mmn big`, or the controller's Start: the game does not see it, so its log-out window does not open; a
toggle, and a key or another button instead, in `/mmn`, Big map): a large square, 70% of the screen's
shorter side, in its middle, north up (or turned with the camera: "Turned with the camera" in `/mmn`, Big map), drawn after the game's interface so it is over everything, with no window and
see-through by its "Opacity", so you can play on under it. Round it, a band split at the map's squares, each with its
letter (A to O, above and below) or number (1 to 15, left and right), as the game's "(G-7)" counts them ("Squares
round it"). It stays shown whatever hides the small map, and hides only while the game's own map screen is open. Its
dots, their outline and its arrow have their own sizes.

The dots are the game's own map-screen orbs (on by default, "The game's map dots" in `/mmn`, Map): red for
monsters, green for NPCs, blue for players (`markred`, `markgree`, `markblue`, read from the game's files, so hdui
draws them in HD); which dot is which is told by the colour the plugin gives each. Your own marker can be the plugin's arrow
or the game's map screen's ("My arrow" in `/mmn`, Map): its red orb (`marker`) with the tracking arrow on its edge
pointing as you face, on both maps. It is as long as the plugin's arrow, so "My arrow size" sizes it too. hdui draws its HD art only in
the game's interface canvas, and the maps are drawn on the screen: minimapnative reads hdui's HD pictures of the orbs
and markers from hdui's own pack (`addons\hdui\hdui_textures.bin`, by the same hash hdui keys them by) and draws
those, when hdui has them. The small map stays as it is. Its zoom is its own, kept for
each zone (until set, half the small map's); the mouse wheel over it changes it. While it is open the plugin draws at the
zoom of the two that shows more, and each map is cropped and scaled from that. Its key is not seen by the game, except
while the chat line is open (a button never is).

The Minimap plugin builds each zone's map bitmap a pixel at a time through GDI+ (`GdipBitmapSetPixel`): with
the Remapster maps (2048x2048, through Pivot), about 350 ms on the game's thread at every zone-in. minimapnative
patches only the plugin's own imports of three GDI+ calls (`dll\gdiphook.h`): its 32-bit map bitmaps get memory of
minimapnative's, and each pixel is written straight into it (about 15 ms for a 2048x2048 map; `tests\test_gdip.exe`
checks it pixel for pixel against GDI+'s own). `/mmn status` says whether it is on.

## Testing without the game

`dll\replay.exe` plays a frame captured with hdui's `/hdui capture` through the DLL (and optionally hdui) and saves
it as a BMP:

```bash
dll\replay.exe <capture.txt> out.bmp dll\minimapnative-<version>.dll radius=47 forcemap hdui=<dll>,<sheet>,<glyphs>,<textures>
```

`forcemap` makes the plugin's draws opaque (captures are often taken with a menu open, when the map is faded out);
`dat=<the game's folder>` is where the window's pieces are read from (the game's folder on this PC by default) and
`type=1..8` the window type drawn; `x= y= size= radius= border= bw= vignette=` set the map's place and look. Every
option (hdui's load order, the time and place line, a tracked name, replacing the compass, the Window Effect at a
step, ...) is listed at the top of `dll\replay.c`; `bench=<n> prof` times it (the frame played n times: the replay's
time a frame, and minimapnative's own). `tests\test_addon.lua` runs the addon under LuaJIT with a
stand-in Ashita; `tests\test_dat.exe <dll> <the game's folder>` checks the pieces read from the game's files;
`python tests\test_layout.py [dll] [capture.txt]` plays hdui's in-game captures (the newest with the map and the
compass in it) through `replay.exe` with different options and checks the window's layout and drawing: the padding,
the rows, the text size, the zone's name, round corners, the window's opacity, docking in the compass's place.
`tools\install.ps1` runs all of them before it installs.

### Measuring a window type (how `typecol.h` was made)

Done once, for all eight types: kept for the record. With the game set to the window type and a titled window on
screen, `/hdui capture`. minimapnative 0.8's learner
(the build before 0.9, with the replay tool of commit 030bba0) replayed on that capture with `cache=<folder>` writes
the recipe it learned to `<folder>\window.bin`; then

```bash
python tools\typecol.py <type>=<folder>\window.bin
```

writes that type's colours into `dll\typecol.h` (only numbers; it refuses a type whose geometry differs from the
DLL's). Rebuild, and replay the capture with `type=<type>` to compare with the game's own window.

## Layout

| Path | What |
|---|---|
| `dll\minimapnative.c` | the DLL: the device hooks, holding the plugin's draws, drawing the window and the map in the canvas, the compass (its line, replacing it), the Window Effect |
| `dll\dat.h` | reading the window pieces and sheets from the game's DAT files |
| `dll\buttons.h` | the zoom buttons and the controller's cursor on them |
| `dll\soundwatch.h` | the buttons' sounds: the game's click seen and copied, its volume followed |
| `dll\typecol.h` | each window type's colours and blending (numbers, made by `tools\typecol.py`) |
| `dll\font0.h`, `dll\letters.h` | where each menu-font glyph and title letter is on the game's sheets (numbers) |
| `dll\replay.c`, `dll\build.sh` | the capture replay tool; the build |
| `addon\minimapnative\` | the addon: `minimapnative.lua` (loading, commands, each frame), `mmn_ui.lua` (settings window), `mmn_control.lua` (when the map shows: minimapcontrol's rules), `mmn_buttons.lua` (the zoom buttons: mouse and controller), `mmn_track.lua` (the tracked target), `mmn_plugin.lua` (the plugin's settings and commands) |
| `tools\install.ps1` | build, run the tests, install |
| `tools\typecol.py`, `tools\font0.py`, `tools\spw2wav.py` | made `typecol.h` and `font0.h`; a game sound to WAV |
| `tests\test_addon.lua` | the addon under a stand-in Ashita |
| `tests\test_dat.c` | the DAT reader against the game's files |
| `tests\test_layout.py` | the window's layout and drawing on in-game captures |
| `ASSETS.md` | where every picture and sound comes from |
| `addon\minimapnative\LICENSE-minimapcontrol.txt` | minimapcontrol's licence (its rules and menu names are used) |

See [ASSETS.md](ASSETS.md) for where every picture comes from.
