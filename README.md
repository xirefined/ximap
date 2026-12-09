# ximap

A minimap drawn as a real FINAL FANTASY XI window, with the game's own maps, for Ashita v4 and Windower 4.

Ashita v4 and Windower 4 · pre-release · MIT · changes no game files · on Ashita, checks GitHub once a day for a newer
version

<!-- screenshots: the maintainer adds them here (taken by hand; none generated) -->

## What you get

- **A real game window.** The map sits in the window type you chose in the game's config, with its background,
  silver lines and title letters.
- **The game's maps.** The same maps as the game's map screen, for the maps you hold, and a plain grid where you hold
  none. Where the zone has a map you don't hold, the grid is that map's own squares, the ones the game names (A-O, 1-15). With Remapster installed (a fan redraw of the game's maps, loaded through Pivot on Ashita or XIPivot on
  Windower), ximap shows its sharper maps.
- **Out of the way when it should be.** Menus and game windows open over the map. It can hide in menus, fights,
  cutscenes and more, as you choose, and it remembers your zoom in each zone.
- **In the compass's place, if you like.** The map can replace the compass, with the day, time, moon and place under
  it.
- **The game's icons and dots.** Home points, survival guides and zone exits in the game's map icons. Monsters, NPCs
  and players in the game's coloured orbs, and your party in a colour of its own.
- **Your target and Wide Scan.** Your target gets the cursor the game shows over it, and Wide Scan's tracking arrow
  shows too. When either is off the map, it waits on the map's edge.
- **Zoom and a big map.** Zoom buttons with the game's click, compass letters, and a big map with its grid squares
  (A-O, 1-15) for a quick look, also round the grid of a map you don't hold.
- **Your marker on the game's map screen**, moving while the screen is open.
- **HD with [xihdui](https://github.com/xirefined/xihdui)**, like the rest of the interface.

## Requirements

- [Ashita v4](https://www.ashitaxi.com/) or [Windower 4](https://www.windower.net/). Nothing else.
- Tested with the game's own graphics (Direct3D 8) and with the replacements players use for it: DXVK, d3d8to9 and
  dgVoodoo2.
- Windows. Linux and Wine: untested.
- The English game client. The Japanese client isn't tested.
- Like every addon that changes the game, it's outside Square Enix's terms of service: use it at your own risk.
  Private servers have their own rules for addons, so check yours first.

## Install

### Ashita

1. Download `ximap-<version>.zip` from [Releases](https://github.com/xirefined/ximap/releases). Take the zip under
   Assets, not the green Code button.
2. Extract it into your Ashita folder, the one with `ashita-cli.exe` in it (on HorizonXI: `HorizonXI\Game`). The files
   land in `addons\ximap`.
3. In game, type `/addon load ximap`.
4. Check it works: `/xm status` says in the chat log what ximap is doing.

Optional: to load it every time, add `/addon load ximap` to your Ashita script. That's the `.txt` file in Ashita's
`scripts` folder that your launcher profile runs (often `default.txt`). To load the whole suite, see
[Works with](#works-with).

### Windower

1. Download `ximap-<version>-windower.zip` from [Releases](https://github.com/xirefined/ximap/releases).
2. Extract it into your Windower folder, the one with `Windower.exe` in it. The files land in `addons\ximap`.
3. In game, type `//lua load ximap`.
4. Check it works: `//xm status` says in the chat log what ximap is doing.

Optional: to load it every time, add `lua load ximap` to `Windower\scripts\init.txt`.

## Update

1. Download the new zip.
2. Extract it where you extracted the first one, over the old files.
3. Type `/addon reload ximap` (Windower: `//lua reload ximap`).

Your settings are kept. On Ashita, ximap says in the chat log when a newer release is out. It checks GitHub at most
once a day and reads only the version number. `/xm update off` turns the check off. Windower has no update check.

## Commands

Type `/ximap` or `/xm` on Ashita, `//ximap` or `//xm` on Windower.

| Command | What it does |
|---|---|
| `/xm` | Opens or closes the settings window (Ashita). Hover over a setting to see what it does |
| `/xm compass replace` / `keep` | Puts the map in the compass's place, or keeps the compass |
| `/xm big` | Opens or closes the big map. On Ashita, the controller's Start button does too |
| `/xm zoom <n>` / `in` / `out` | Sets the zoom in this zone. The mouse wheel over the map zooms too |
| `/xm target on` / `off` | Shows or hides your target on the map |
| `/xm set <name> <value>` | Changes any setting. `/xm list` shows them all, `/xm reset <name>` puts one back |
| `/xm status` | Says what ximap is doing: on or off, the map here, and what isn't working and why |
| `/xm status all` | The same, then every detail for a bug report |
| `/xm report` | Makes a bug report (see [Troubleshooting](#troubleshooting)) |

On Windower there's no settings window: use `//xm list` and `//xm set`. To open the big map with a key, bind one:
`//bind ^m xm big` (Ctrl+M). Every command: [docs/commands.md](docs/commands.md).

## Settings

- **Where they're kept:** for each character, in `config\addons\ximap` in your Ashita folder, or in `addons\ximap\data`
  in your Windower folder.
- **How to change them:** on Ashita, `/xm` opens the settings window. On Windower, use `//xm list` and
  `//xm set <name> <value>`.

| Setting | Default | What it does |
|---|---|---|
| `map_source` | `game` | Draws the game's maps. `plugin` draws the Minimap plugin's map instead, while it's loaded (Ashita) |
| `replace_compass` | off | Puts the map in the compass's place |
| `show_motion` | `game` | Opens and closes the map the way the game's windows open and close |
| `target_mark` | on | Marks your target on the map |
| `map_points` | on | Shows the game's map points: home points, survival guides and more |
| `zoom_step` | 0.1 | How much one zoom step changes |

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
- **Minimap plugin** (Ashita): not needed. ximap can draw that plugin's map in its own window:
  `/xm set map_source plugin`.
- **minimapcontrol** (Ashita): don't load both. ximap does the same job, and the two would fight over the map.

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

- **Nothing happens after loading it:** the folder must be `addons\ximap`, not `addons\ximap\ximap` or
  `addons\ximap-main`. Move the files so `ximap.lua` is directly in `addons\ximap`.
- **"Couldn't start: `ximap-<version>.dll` is missing"** (on Windower,
  `ximap-<version>-windower.dll`): extract the whole zip into your Ashita or Windower folder again. If the file goes missing again, your antivirus is
  removing it. Restore it and add an exception for `addons\ximap`.
- **"Couldn't start: Windows won't load `ximap-<version>.dll`"**: your antivirus blocked the DLL. Allow it,
  then reload ximap. `/xm status all` shows what Windows said.
- **"Couldn't start (error 1)"**: the game hadn't made its graphics yet (Windower, loading ximap before the
  game's window is up). Reload ximap once the title screen shows.
- **"Couldn't start (error 2)"**: ximap was reloaded many times while other addons were hooked after it.
  Restart the game.
- **"minimapcontrol is loaded too"**: unload minimapcontrol (`/addon unload minimapcontrol`) and take it out of your
  Ashita script. ximap does what it did.
- **"Unloaded. A small part stays ..."** (after unloading ximap): nothing to do. Another addon was loaded after
  ximap, so a small part of ximap stays, doing no work, until that addon is gone or ximap loads again.
- **A grid instead of the map:** you don't hold that zone's map. The game's map screen shows none either. If it stays a
  grid where the game's map screen shows a map, `/xm status` says why, and `/xm status all` names the map's file.
- **No home points or survival guides:** open the game's map screen once (Commands > Map). They show from then on.
- **Ashita: no cursor over your target, or over the wrong one:** update Ashita. Copies from before 11 November 2026
  read the target from the wrong place after that month's game update.
- **To report a problem:** type `/xm report`, open a [new issue](https://github.com/xirefined/ximap/issues/new/choose)
  and paste it: on Ashita it's on the clipboard. On Windower, attach `addons\ximap\report.txt` instead. The report holds the versions, your graphics
  setup and ximap's state, and no paths or names.

## Uninstall

1. Type `/addon unload ximap` (Windower: `//lua unload ximap`).
2. Close the game, then delete `addons\ximap`: its DLL stays in use until the game closes.
3. Remove its line from your Ashita script (Windower: `scripts\init.txt`).
4. Optional, on Ashita: delete `config\addons\ximap` too. It holds your settings and the map points ximap has kept (`mappoints.dat`).
   On Windower they were in `addons\ximap\data`, already gone.

## Build it yourself

In Linux or WSL (Ubuntu: `sudo apt install gcc-mingw-w64-i686 luajit python3`), from a clone at a release tag (between releases,
main holds changes waiting for the next one, and the packer refuses it):

```bash
git checkout v<version>
bash tools/release.sh       # builds the DLL, packs build/release/ximap-<version>.zip and ximap-<version>-windower.zip
```

`bash tools/ci.sh` runs the checks that need no game (the Lua tests, the DLL build). The rest are Windows programs that
`powershell -File tools\install.ps1` runs before it installs; some read the installed game's files or replay xihdui's
captures, found through `local.env` (`XM_ASHITA`, `XM_FFXI`). GitHub builds each release's zips the same way from
its tag (`.github/workflows/release.yml`). More: [TECHNICAL.md](TECHNICAL.md#build-install-and-release-from-source).

## Contributing

Reports, ideas and fixes are welcome: see CONTRIBUTING.md in the [repository](https://github.com/xirefined/ximap/blob/main/CONTRIBUTING.md).

## Credits and licence

MIT ([LICENSE](LICENSE)). The code is written with AI (Claude, by Anthropic) and tested in game. No art is
AI-generated. The Minimap plugin is by atom0s. When the map shows, and the game's menu names, come from
minimapcontrol by onimitch (MIT, `addons\ximap\LICENSE-minimapcontrol.txt`). Where every picture comes from:
[ASSETS.md](ASSETS.md). FINAL FANTASY XI and its art belong to Square Enix. How it works and how to build it:
[TECHNICAL.md](TECHNICAL.md). Changes: [CHANGELOG.md](CHANGELOG.md).
