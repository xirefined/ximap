# ximap

A minimap that looks like it belongs in FINAL FANTASY XI: the game's own maps, in a window just like the game's, for
Ashita v4 and Windower 4.

<!-- screenshots: the maintainer adds them here (taken by hand; none generated) -->

## What you get

- The map in a real game-style window, with the background, silver lines and title letters of the window type you
  chose in the game's config.
- The game's own maps, the ones its map screen shows, for the maps you hold; a plain grid where you hold none. With
  Remapster installed (through Pivot on Ashita, XIPivot on Windower), its sharper maps.
- Menus and game windows open over the map, as game windows cover each other.
- Optionally, the map in the compass's place, with the day, time, moon and place under it.
- The map hides in menus, fights, cutscenes and more, as you choose, and keeps your zoom in each zone.
- Home points, survival guides and zone changes on the map, with the game's own map icons.
- Monster, NPC and player dots in the game's own orbs, your party in a colour of its own.
- Your target marked with the cursor the game shows over it, and the Wide Scan tracking arrow, both on the map's edge
  when further than it shows.
- Zoom buttons with the game's click, compass letters, and a big map with its squares (A-O, 1-15) for a quick look.
- Your marker moves on the game's own map screen while it's open.
- In HD with [xihdui](https://github.com/xirefined/xihdui) (Ashita and Windower), like the rest of the interface.

## Requirements

- [Ashita v4](https://www.ashitaxi.com/) or [Windower 4](https://www.windower.net/). Nothing else is needed.
- Works with the game's own Direct3D 8 and with the common replacements for it (DXVK, d3d8to9, dgVoodoo2).

## Install

1. Download from [Releases](https://github.com/xirefined/ximap/releases) (not the green Code button):
   `ximap-<version>.zip` for Ashita, `ximap-<version>-windower.zip` for Windower.
2. Extract it as below. It lands in `addons\ximap`.

### Ashita

Extract it into your Ashita folder (the one with `ashita-cli.exe`, `addons` and `scripts` in it; on HorizonXI:
`HorizonXI\Game`). In game: `/addon load ximap`, and add that line to your Ashita script to load it every time.

### Windower

Extract it into your Windower folder (the one with `Windower.exe`). In game: `//lua load ximap`, and add
`lua load ximap` to `Windower\scripts\init.txt` to load it every time.

## Update

Extract the new zip where you extracted the first one (the Ashita or Windower folder: it replaces the files in
`addons\ximap`), then `/addon reload ximap` (Ashita) or `//lua reload ximap`
(Windower). Your settings are kept. On Ashita ximap tells you in the chat when a newer release is out (it checks
GitHub once a day); `/xm update off` turns the check off.

## Commands

| Command (Ashita `/ximap` or `/xm`, Windower `//xm`) | What it does |
|---|---|
| `/xm` | Open or close the settings (Ashita; hover over a setting to see what it does) |
| `/xm compass replace` / `keep` | Put the map in the compass's place, or keep the compass |
| `/xm big` | Open or close the big map (or the controller's Start button on Ashita; on Windower bind a key: `//bind ^m xm big`) |
| `/xm zoom <n>` / `in` / `out` | The zoom in this zone |
| `/xm target on` / `off` | Your target marked on the map |
| `/xm set <name> <value>` | Any setting by its name (`/xm list` shows them all, `/xm reset <name>` puts one back) |
| `/xm status` | What ximap is doing, and why the map last hid |
| `/xm report` | A bug report: on the clipboard (Ashita) and in `addons\ximap\report.txt` |

The mouse wheel over the map zooms it. Every command: [docs/commands.md](docs/commands.md).

## Settings

- On Ashita, `/xm` opens the settings window; on Windower, every setting is set by command (`//xm list`, `//xm set`).
- Kept for each character: on Ashita in `ashita\config\addons\ximap`, on Windower in `Windower\addons\ximap\data`.
- Notable ones, and their defaults: `map_source` `game` (the game's own maps; `plugin`: on Ashita, the Minimap
  plugin's map while it is loaded), `replace_compass` off, `show_motion` `game` (opens and closes as the game's
  windows do), `target_mark` on, `map_points` on, `zoom_step` 0.1.

## Works with

<!-- xirefined:load (the same in every xirefined README; xihdui's tools/suite.py checks it) -->
- Works on its own, and with the rest of the suite: xihdui, ximap, xirange, xiperf, xiwide, imguiscale, xikeys. To load
  them all on Ashita, put these lines in your Ashita script in this order, xihdui first, right after `/load addons`
  (so the title screen never flickers):

  ```
  /addon load xihdui
  /addon load imguiscale
  /addon load xiperf
  /addon load xiwide
  /addon load xirange
  /addon load ximap
  /addon load xikeys
  ```

  On Windower, add `lua load xihdui`, `lua load xiperf`, `lua load xiwide`, `lua load xirange`, `lua load ximap` and
  `lua load xikeys` to `Windower\scripts\init.txt`, in that order. imguiscale is Ashita only.
<!-- /xirefined:load -->
- The **Minimap** plugin (Ashita): not needed, and ximap can draw its map instead (`/xm set map_source plugin`).
  Not with **minimapcontrol**: ximap does its job, and the two would fight over the map.
- Like every addon that changes the game, it's outside Square Enix's terms of service. Use at your own risk.

## Compared with other addons

| | ximap | [Minimap plugin](https://github.com/AshitaXI/Ashita-v4beta/tree/main/docs/Minimap) (+ [minimapcontrol](https://github.com/onimitch/ffxi-ashita-minimapcontrol)) | [FFXIDB](https://docs.windower.net/plugins/ffxidb/) |
|---|---|---|---|
| Runs on | Ashita v4, Windower 4 | Ashita | Windower |
| Drawn | as a game window, in the window type you chose | its own frame, from its theme's pictures | its own frame |
| The map | the game's own, for the maps you hold | the game's own (unknown maps can be hidden) | its own map files |
| Replaces the compass (day, time, moon, place) | yes, optional | no | no |
| Hides in menus, combat, cutscenes | yes, your choice | with minimapcontrol (menus, combat, events, moving, ...) | no |
| Home points and survival guides | yes, the game's own icons | no | its own markers |
| Your target | marked with the game's cursor | marked with its theme's picture | a line to it |
| Wide Scan tracking arrow | yes | no | no |
| Big map with the A-O / 1-15 squares | yes | no | no |
| Your marker on the game's own map screen | yes | no | no |
| Monster, NPC and player dots | yes, each in its colour; your party in its own | yes, each in its colour | yes, shown or not |
| HD | with xihdui (Ashita, Windower), like the rest of the interface | through its theme's pictures | no (Remapster's maps too large for it) |
| Settings | a window on Ashita; commands on Windower | a window | commands |
| Licence | MIT | bundled with Ashita (minimapcontrol: MIT) | closed source (a Windower plugin) |

FFXIDB draws range rings and a line to your target, which ximap doesn't.

## Troubleshooting

- **Nothing happens after loading it:** check the folder is `addons\ximap` (not `addons\ximap\ximap` or
  `addons\ximap-main`).
- **"ximap could not start: ximap-<version>.dll is not in its folder"** (`ximap-<version>-windower.dll` on
  Windower): extract the whole zip again, into the Ashita or Windower folder. If it goes missing again, your
  antivirus may be removing it: restore it and add an exception for `addons\ximap`.
- **"ximap could not start: Windows would not load ..."**: your antivirus blocked the DLL. Allow it, then reload.
- **A grid instead of the map:** you don't hold that zone's map (the game's map screen shows none either).
- **No home points or survival guides:** open the game's map screen (Commands > Map) once; they show from then on.
- **Ashita: no cursor over your target on the map, even with one selected (or over the wrong one):** update Ashita
  to its latest version. After a game update in November 2026, older copies read the current target from the wrong
  place (fixed in Ashita's `config\ashita\ashita.offsets.ini` on 11 November 2026).
- **Linux/Wine:** untested.
- **A problem to report:** type `/xm report`, open a [new issue](https://github.com/xirefined/ximap/issues/new/choose)
  and paste it (on Windower, attach `addons\ximap\report.txt`). It holds the versions, your graphics setup and
  ximap's state, and no paths or names.

## Uninstall

`/addon unload ximap` (or `//lua unload ximap`), delete `addons\ximap`, and remove the line from your script. On
Ashita, the settings and `mappoints.dat` are kept apart, in `config\addons\ximap`: delete that folder too for a clean
removal (on Windower they are in `addons\ximap\data`, deleted with the rest).

## Build it yourself

In Linux or WSL (Ubuntu: `sudo apt install gcc-mingw-w64-i686 luajit python3`), from a clone at a release tag (main
carries a build number between releases, and the packer refuses it):

```bash
git checkout v<version>
bash tools/release.sh       # builds the DLL, packs build/release/ximap-<version>.zip and ximap-<version>-windower.zip
```

`bash tests/run.sh` runs the Lua tests, which need no game. The rest are Windows programs that
`powershell -File tools\install.ps1` runs before it installs; some read the installed game's files or replay xihdui's
captures, found through `local.env` (`XM_ASHITA`, `XM_FFXI`). GitHub builds each release's zips the same way from
its tag (`.github/workflows/release.yml`). More: [TECHNICAL.md](TECHNICAL.md#build-install-and-release-from-source).

## Contributing

Reports, ideas and fixes are welcome: see CONTRIBUTING.md in the [repository](https://github.com/xirefined/ximap/blob/main/CONTRIBUTING.md).

## Credits and licence

MIT ([LICENSE](LICENSE)). The code is written with AI (Claude, by Anthropic) and tested in game;
no art is AI-generated. The Minimap plugin is by atom0s; when the map shows, and the game's menu names, come from
minimapcontrol by onimitch (MIT, `addons\ximap\LICENSE-minimapcontrol.txt`); where every picture comes from:
[ASSETS.md](ASSETS.md). FINAL FANTASY XI and its art belong to Square Enix. How it works and how to build it:
[TECHNICAL.md](TECHNICAL.md). Changes: [CHANGELOG.md](CHANGELOG.md).
