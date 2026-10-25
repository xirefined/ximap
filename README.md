# minimapnative

An Ashita v4 addon that makes the **Minimap** plugin (by atom0s) part of FINAL FANTASY XI's own interface instead of
something drawn on top of it.

- The map sits in a window of the game's own kind (window type 1: the striped background, the silver lines, the
  corners and a title in the game's window-title letters), drawn with the game's own textures, states and colours.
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
2. In the next frame, right after the game copies the scene into its canvas, it draws the window there, the held
   map draws in it (moved from screen pixels to canvas units), and the window's lines and title over its edge.
3. It finds the game's window textures by a hash of their pixels when the game binds them, so a window has to have
   been drawn once (any menu, the chat log) before the map gets its window.

The window is drawn the way the game draws its own (measured from frame captures of the game's windows): the
background tiled 1:1 with the game's top-to-bottom fade, the corner pieces faded along the line, the top and bottom
lines added on at the game's strength, the faint side lines, and for the title the game's three short pieces of line
under it and its letters, each a texel into the one before.

## Install and use

```bash
powershell -File tools\install.ps1
```

builds the DLL (WSL with MinGW), runs the tests, and copies the addon to `ashita\addons\minimapnative` (a folder of
its own). Then, in game (your steps):

1. `/addon unload minimapcontrol` (minimapnative replaces it), and `/addon load minimapnative` **after hdui** if you
   use hdui (so it sees the game's own drawing). To load it every time, put that line after hdui's in your Ashita
   script, in place of minimapcontrol's.
2. `/mmn` opens the settings window. The first time, it offers to switch the Minimap plugin to the
   `minimapnative_square` (or `_circle`) theme: those are the plugin's masks for each shape, with an empty frame.
   (The button unloads the plugin, sets its theme in `minimap.ini`, and loads it again.)
3. Set the map's size, the padding, the title and where it sits; tick "Drag the map to move it" to move it with the
   mouse. The plugin's own settings (zoom, wheel step, turning the map, which dots, their colours) are there too.

Commands: `/mmn`, `/mmn status`, `/mmn on | off`, `/mmn shape square | circle`, `/mmn size <n>`, `/mmn pad <n>`,
`/mmn title <word> | none`. Sizes are in the game's interface units (a 95-unit map is about 360 pixels at 4K).

The plugin's own scale setting is driven by minimapnative (it sets it from the map size); its arrow and dots grow
with the map, as the plugin draws them.

## Testing without the game

`dll\replay.exe` plays a frame captured with hdui's `/hdui capture` through the DLL (and optionally hdui) and saves
it as a BMP:

```bash
dll\replay.exe <capture.txt> out.bmp dll\minimapnative-0.1.0.dll shape=circle forcemap hdui=<dll>,<sheet>,<glyphs>,<textures>
```

`forcemap` makes the plugin's draws opaque (captures are often taken with a menu open, when the map is faded out);
`squaremask` gives the plugin's mask a square shape. `tests\test_addon.lua` runs the addon under LuaJIT with a
stand-in Ashita.

## Layout

| Path | What |
|---|---|
| `dll\minimapnative.c` | the DLL: holding the plugin's draws, drawing the window and the map in the canvas |
| `dll\letters.h` | where each title letter is on the game's title sheet (coordinates measured from captures) |
| `dll\replay.c`, `dll\build.sh` | the capture replay tool; the build |
| `addon\minimapnative\` | the addon: `minimapnative.lua` (loading, commands), `mmn_ui.lua` (settings window), `mmn_plugin.lua` (the plugin's settings and themes), `mmn_control.lua` (minimapcontrol's rules) |
| `addon\minimapnative\themes\` | the themes' masks and empty frame (drawn by `tools\make_masks.py`) |
| `tools\install.ps1` | build, test, install |
| `tests\test_addon.lua` | the addon under a stand-in Ashita |

See [ASSETS.md](ASSETS.md) for where every picture comes from.
