# ximap

A minimap that looks like it belongs in FINAL FANTASY XI. ximap is an Ashita v4 addon that takes the **Minimap**
plugin's map (by atom0s) and puts it inside the game's own interface, in a window just like the game's.

(Formerly minimapnative: its old commands, `/mmn` and `/minimapnative`, still work for now.)

## Why you'd want it

- **It looks like part of the game.** The map sits in a real game-style window: the same background, silver lines,
  corners and title letters as the game's own windows, in whichever window type you've chosen in the game's config.
- **Menus go over it.** It's drawn into the game's interface layer, so opening a menu covers the map the way game
  windows cover each other, instead of the map floating on top of everything.
- **It can replace the compass.** Optionally, the map takes the compass's place, with the day, time and place shown
  in its bottom row, and appears and disappears whenever the game would show its compass.
- **It knows when to get out of the way.** It hides in menus, fights, cutscenes and more, as you choose, and remembers
  your zoom in each zone. This is what the minimapcontrol addon did; ximap does it built in (and reads your
  minimapcontrol settings the first time).
- **The game's map points:** home points, survival guides and zone changes show on the map with the same icons as
  the game's map screen. Open the game's map screen (Commands > Map) once for them to appear.
- **A live marker on the game's own map:** with the map screen open (Commands > Map), your marker moves as you do.
- **Extras in the game's style:** zoom buttons with the game's own click, compass letters on the map's edge, the
  Wide Scan tracking arrow (with the distance to it, if you also use xirange), the zone's name and weather, a big map for a quick look, and controller support.
- **Sharp with xihdui.** With [xihdui](https://github.com/petreman/xihdui) loaded, the window is drawn in HD like the
  rest of the interface. Without it, it matches the game's own windows exactly.

## Requirements

- [Ashita v4](https://www.ashitaxi.com/).
- The **Minimap** plugin, which comes with Ashita (`/load minimap`).
- Optional: [xihdui](https://github.com/petreman/xihdui) for HD, and [xirange](https://github.com/petreman/xirange)
  for the distance to your tracked target.
- Not together with **minimapcontrol**: ximap does its job, and the two would fight over the map.

It works with the game's own Direct3D 8, and with the common ways players run it on newer graphics (DXVK, d3d8to9,
dgVoodoo2): its tests pass on each of them.

**Linux, Steam Deck and macOS:** it uses nothing Windows-only beyond what Ashita itself needs, so it should work
wherever Ashita v4 runs, including under Wine, Proton or CrossOver. It hasn't been tested there yet; if you try it,
please say how it went in an [issue](https://github.com/petreman/ximap/issues).

## Install

1. Download `ximap-<version>.zip` from the [releases](https://github.com/petreman/ximap/releases).
2. Extract it into your Ashita folder. It lands in `addons\ximap`.
3. In game: `/addon load ximap`. To load it every time, add `/addon load ximap` to your Ashita startup script
   (in place of minimapcontrol's line, if you had one).

ximap reads the window's pictures and sounds from your own game files when it loads. Nothing from the game is
included in the download, and no game files are changed.

## Using it

Type `/xm` (or `/ximap`) to open the settings window. Hover over any setting to see what it does. The tabs:

- **Window**: replace the compass, where the map sits (or drag it while the settings are open), its size and shape,
  padding, title and opacity.
- **Contents**: the day, time and place, the zoom buttons and their sounds, the zone's name, text size.
- **Map**: zoom, turning the map, rounded corners, border and edge shading, compass letters, the tracking marker,
  and the dots.
- **Showing**: how the window opens and closes, and when the map is shown.
- **Big map**: a large see-through map in the middle of the screen (`/xm big`, or the controller's Start button).
- **Status**: what ximap is doing right now.

The mouse wheel over the map zooms it. With a controller, the zoom buttons are part of the game's own Y-button
cycle.

### Commands

| Command | What it does |
|---|---|
| `/xm` | Open or close the settings |
| `/xm status` | What ximap is doing, and why the map last hid |
| `/xm on`, `/xm off` | Turn ximap on or off (off: the plugin draws its map itself) |
| `/xm compass replace`, `/xm compass keep` | Replace the game's compass with the map, or keep it |
| `/xm big` | Open or close the big map |
| `/xm size <n>` | The map's size |

Every setting has a command too; the full list is in [TECHNICAL.md](TECHNICAL.md#each-feature-in-detail).

## Good to know

**Game updates.** ximap finds what it needs in the game's code and files when it loads. If a game update changes
something it relies on, parts of it may stop working until a new version.

**Square Enix's terms.** Like every Ashita addon that changes how the game draws, this is outside what Square Enix's
terms of service allow. Use it at your own risk.

## How AI was used

- **Code: AI-written.** All of ximap's code was written by Claude (Anthropic's Claude Code), directed, checked in
  game and approved by the project's author.
- **Art: none generated or upscaled by AI.** Everything ximap draws is the game's own art (read from your game files,
  never shipped), the Minimap plugin's map and dots, or plain shapes. Where every piece comes from:
  [ASSETS.md](ASSETS.md).

## Licence and credits

MIT licence (see [LICENSE](LICENSE)), by petreman.

- The **Minimap** plugin is by atom0s.
- The rules for when the map shows, and the game's menu names, come from **minimapcontrol** by onimitch (MIT;
  `addon\ximap\LICENSE-minimapcontrol.txt`).
- FINAL FANTASY XI and its art belong to Square Enix.

How it works, building from source and testing: [TECHNICAL.md](TECHNICAL.md). What changed: [CHANGELOG.md](CHANGELOG.md).
