# ximap

A minimap that looks like it belongs in FINAL FANTASY XI: the game's own maps, in a window just like the game's. For
Ashita v4 and Windower 4; nothing else needed.

## What you get

- The map in a real game-style window, with the background, silver lines and title letters of the window type you
  chose in the game's config.
- The game's own maps, the ones its map screen shows, for the maps you hold; a plain grid where you hold none. On
  Ashita with Remapster installed (through Pivot), its sharper maps.
- Menus and game windows open over the map, as game windows cover each other.
- Optionally, the map in the compass's place, with the day, time, moon and place under it.
- The map hides in menus, fights, cutscenes and more, as you choose, and keeps your zoom in each zone.
- Home points, survival guides and zone changes on the map, with the game's own map icons.
- Zoom buttons with the game's click, compass letters, the Wide Scan tracking arrow, your target marked with the game's own cursor, and a big map with its squares
  (A-O, 1-15) for a quick look.
- Your marker moves on the game's own map screen while it's open.
- On Ashita, in HD with [xihdui](https://github.com/petreman/xihdui), like the rest of the interface.

## Requirements

- [Ashita v4](https://www.ashitaxi.com/) or [Windower 4](https://www.windower.net/).
- No plugin needed. On Ashita, ximap can draw the **Minimap** plugin's map instead (`/xm set map_source plugin`,
  the plugin loaded), but it does not need it. Not with **minimapcontrol**: ximap does its job, and the two would
  fight over the map.
- Optional on Ashita: [xihdui](https://github.com/petreman/xihdui) for HD, [xirange](https://github.com/petreman/xirange)
  for the distance to your tracked target.
- Works with the game's own Direct3D 8 and with the common replacements for it (DXVK, d3d8to9, dgVoodoo2).

## Install

1. Download from [Releases](https://github.com/petreman/ximap/releases) (not the green Code button):
   `ximap-<version>.zip` for Ashita, `ximap-<version>-windower.zip` for Windower.
2. Extract it into your Ashita folder (the one with `ashita-cli.exe`, `addons` and `scripts` in it; on HorizonXI:
   `HorizonXI\Game`) or your Windower folder (the one with `Windower.exe`). It lands in `addons\ximap`.
3. In game: `/addon load ximap` on Ashita (add that line to your Ashita script to load it every time), or
   `//lua load ximap` on Windower (add `lua load ximap` to `scripts\init.txt`).

## Update

Extract the new zip over your `addons\ximap` folder, then `/addon reload ximap` (Ashita) or `//lua reload ximap`
(Windower). Your settings are kept: on Ashita in `ashita\config\addons\ximap`, on Windower in
`Windower\addons\ximap\data`. On Ashita ximap tells you in the chat when a newer release is out (it checks GitHub
once a day); `/xm update off` turns the check off.

## Use

| Command (Ashita `/xm`, Windower `//xm`) | What it does |
|---|---|
| `/xm` | Open or close the settings (Ashita; hover over a setting to see what it does) |
| `/xm compass replace` / `keep` | Put the map in the compass's place, or keep the compass |
| `/xm big` | Open or close the big map (or the controller's Start button on Ashita; on Windower bind a key: `//bind ^m xm big`) |
| `/xm zoom <n>` / `in` / `out` | The zoom in this zone |
| `/xm set <name> <value>` | Any setting by its name (`/xm list` shows them all) |
| `/xm status` | What ximap is doing, and why the map last hid |
| `/xm report` | A bug report: on the clipboard (Ashita) and in `addons\ximap\report.txt` |

The mouse wheel over the map zooms it. Every setting and command: [docs/commands.md](docs/commands.md).

`/ximap` works as `/xm` too. `/mmn` and `/minimapnative`, ximap's old names (it was minimapnative), still work.

## Troubleshooting

- **Nothing happens after loading it:** check the folder is `addons\ximap` (not `addons\ximap\ximap` or
  `addons\ximap-main`).
- **"ximap-<version>.dll is missing" (or it won't load):** your antivirus may have removed it. Restore it and add
  an exception for `addons\ximap`.
- **A grid instead of the map:** you don't hold that zone's map (the game's map screen shows none either).
- **No home points or survival guides:** open the game's map screen (Commands > Map) once; they show from then on.
- **A problem to report:** type `/xm report`, open a [new issue](https://github.com/petreman/ximap/issues/new/choose)
  and paste it (on Windower, attach `addons\ximap\report.txt`). It holds the versions, your graphics setup and
  ximap's state, and no paths or names.

## Uninstall

`/addon unload ximap` (or `//lua unload ximap`), delete `addons\ximap`, and remove the line from your script.

## Notes

<!-- xirefined:load (the same in every xirefined README; xihdui's tools/suite.py checks it) -->
- Works on its own, and with the rest of the suite: xihdui, ximap, xirange, xiperf, imguiscale, xikeys. To load them
  all on Ashita, put these lines in your Ashita script in this order, xihdui first, right after `/load addons` (so the
  title screen never flickers):

  ```
  /addon load xihdui
  /addon load imguiscale
  /addon load xiperf
  /addon load xirange
  /addon load ximap
  /addon load xikeys
  ```

  On Windower, add `lua load xiperf`, `lua load xirange`, `lua load ximap` and `lua load xikeys` to
  `Windower\scripts\init.txt`. xihdui and imguiscale are Ashita only.
<!-- /xirefined:load -->
- Like every addon that changes the game, it's outside Square Enix's terms of service. Use at your own risk.
- Linux/Wine: untested.

## Contributing

Reports, ideas and fixes are welcome: see CONTRIBUTING.md in the [repository](https://github.com/petreman/ximap/blob/main/CONTRIBUTING.md).

## Credits and licence

MIT ([LICENSE](LICENSE)). The code is written with AI (Claude, by Anthropic) and tested in game;
no art is AI-generated. The Minimap plugin is by atom0s; when the map shows, and the game's menu names, come from
minimapcontrol by onimitch (MIT, `addon\ximap\LICENSE-minimapcontrol.txt`); where every picture comes from:
[ASSETS.md](ASSETS.md). FINAL FANTASY XI and its art belong to Square Enix. How it works and how to build it:
[TECHNICAL.md](TECHNICAL.md). Changes: [CHANGELOG.md](CHANGELOG.md).
