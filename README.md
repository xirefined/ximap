<div align="center">

# <img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/name-ximap.png" alt="ximap" height="84">

**A minimap for FINAL FANTASY XI, drawn as one of the game's windows, with the game's maps.**

<a href="https://www.playonline.com/ff11us/"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/badge-ffxi.svg" alt="FINAL FANTASY XI"></a>
<a href="https://www.ashitaxi.com/"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/badge-ashita.svg" alt="Ashita v4"></a>
<a href="https://www.windower.net/"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/badge-windower.svg" alt="Windower 4"></a>
<a href="LICENSE"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/badge-mit.svg" alt="License: MIT"></a>

<a href="https://github.com/xirefined/ximap/releases/latest"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/button-download.svg" alt="Download"></a>
<a href="https://xirefined.com/#mod-ximap"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/button-website.svg" alt="Website"></a>
<a href="CHANGELOG.md"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/button-changelog.svg" alt="Changelog"></a>
<a href="https://github.com/xirefined/ximap/issues/new/choose"><img src="https://raw.githubusercontent.com/xirefined/xirefined-site/main/site/art/readme/button-bug.svg" alt="Report a bug"></a>

</div>

---

<!-- screenshots: the maintainer adds them here (taken by hand; none generated) -->

FFXI shows its maps only on the map screen, a menu you open and close. ximap keeps a map on screen while you play. It reads the maps and the window's pieces from your game's files and never changes them, so it needs no plugin and no map download.

It has been tested on Windows with Ashita and with Windower, at 16:9, and in a window at 4:3 and 21:9. Its drawing has also been checked on the game's Direct3D 8, DXVK, d3d8to9 and dgVoodoo2, from recorded game frames. Not tested yet: 16:10 and 32:9, full screen at other shapes, Linux or Wine, and the Japanese client.

The code is written by AI (Claude, by Anthropic). The maintainer decides what gets made and what ships. Changes are tested before they ship, and what hasn't been tested yet is listed above. [How AI is used and tested](docs/ai.md)

## What you get

- The map is drawn in the window type you chose in the game's config, and menus and game windows open over it.
- Where you hold a zone's map, ximap shows the one the map screen shows. Elsewhere it shows a grid of that map's squares (A-O, 1-15). With Remapster, a fan redraw of the maps loaded through Pivot on Ashita or XIPivot on Windower, it shows Remapster's maps.
- A map can get in the way. ximap can hide in menus, fights, cutscenes and more, as you choose.
- It can take the compass's place, with the day, time, moon and place under the map.
- Home points, survival guides, zone exits, waypoints, beginners' points and the arrows to other floors show in the map screen's own icons, from the moment you log in, and only those of the map you're on, as the map screen shows them. Those you haven't registered yet (a home point you haven't touched, a survival guide or waypoint you haven't used) flash, as they do there. Monsters, NPCs and players show as its coloured orbs, and your party in pale blue.
- Your target gets the cursor the game shows over it. A Wide Scan track gets the compass's arrow, with its name and distance. Off the map, they wait at its edge.
- The zoom buttons and the mouse wheel zoom the map, and each zone keeps its zoom. A big map opens for a quick look.
- The game's map screen leaves your marker where you were when it opened. ximap keeps it moving.
- With [xihdui](https://github.com/xirefined/xihdui), it is in HD like the rest of the interface.

## Requirements

- [Ashita v4](https://www.ashitaxi.com/) or [Windower 4](https://www.windower.net/).
- Like every addon that changes the game, it's outside Square Enix's terms of service: use it at your own risk. Private servers have their own rules for addons, so check yours first.

## Install

### Ashita

1. Download `ximap-<version>.zip` from [Releases](https://github.com/xirefined/ximap/releases). Take the zip under Assets, not the green Code button.
2. Extract it into your Ashita folder, the one with `ashita-cli.exe` in it (on HorizonXI: `HorizonXI\Game`). The files land in `addons\ximap`.
3. Add `/addon load ximap` to your Ashita script, so it loads every time. That's the `.txt` file in Ashita's `scripts` folder that your launcher profile runs (often `default.txt`). If the game is already running, also type `/addon load ximap`.
4. Check it works: `/xm status` says **"<version>, loaded at <time>."** and which map it draws. If it says nothing, or **"Not running."**, see [Troubleshooting](#troubleshooting).

If you use the minimapcontrol addon, take its line out of your Ashita script. ximap does what it did, and takes its settings the first time it loads. The Minimap plugin isn't needed. Keep it only if you want its map in ximap's window: `/xm set map_source plugin`.

### Windower

1. Download `ximap-<version>-windower.zip` from [Releases](https://github.com/xirefined/ximap/releases).
2. Extract it into your Windower folder, the one with `Windower.exe` in it. The files land in `addons\ximap`.
3. Add `lua load ximap` to `Windower\scripts\init.txt`, so it loads every time. If the game is already running, also type `//lua load ximap`.
4. Check it works: `//xm status` says **"<version>, loaded at <time>."** and which map it draws. If it says nothing, or **"Not running."**, see [Troubleshooting](#troubleshooting).

### VanaCore

[VanaCore](https://github.com/CatsAndBoats/VanaCore) runs Ashita addons from its own `addons\ashita` folder.

1. Download `ximap-<version>.zip` (the Ashita one) from [Releases](https://github.com/xirefined/ximap/releases).
2. Extract it anywhere, then move its `addons\ximap` folder into VanaCore's `addons\ashita` folder, so you have `VanaCore\addons\ashita\ximap`.
3. Add `/addon load ximap` to `VanaCore\scripts\boot.txt`, after xihdui's line if you use it.
4. Check it works: `/xm status`, as above.

VanaCore keeps addons' settings in its own `config\addons` folder, so settings you made under Ashita start over there (`/xm compass replace` puts the map in the compass's place again). Map overlays (Remapster) come from VanaCore's own Pivot settings (`[pivot]` in `vanacore.ini`).

## Update

1. Download the new zip.
2. Extract it where you extracted the first one, over the old files.
3. If the game is running, type `/addon reload ximap` (Windower: `//lua reload ximap`). Otherwise the new version loads the next time you start the game.

Your settings are kept. On Ashita, ximap tells you in the chat log when a newer release is out. It checks GitHub at most once a day and reads only the version number. `/xm update off` turns the check off. Windower has no update check.

## Commands

Type `/ximap` or `/xm` on Ashita, `//ximap` or `//xm` on Windower.

| Command | What it does |
|---|---|
| `/xm` | Opens or closes the settings window. Hover over a setting to see what it does. On Windower, `//xm` alone gives the status |
| `/xm compass replace` / `keep` | Puts the map in the compass's place, or keeps the compass |
| `/xm big` | Opens or closes the big map. On Ashita, the controller's Start button does too |
| `/xm zoom <n>` / `in` / `out` | Sets the zoom in this zone. The mouse wheel over the map zooms too |
| `/xm target on` / `off` | Shows or hides your target on the map |
| `/xm set <name> <value>` | Changes any setting. `/xm list` shows them all, and `/xm reset <name>` puts one back |
| `/xm status` | The build, whether it's on, the map here, and what isn't working and why |
| `/xm status all` | The same, then every detail for a bug report |
| `/xm report` | Makes a bug report (see [Troubleshooting](#troubleshooting)) |

On Windower, to open the big map with a key, bind one: `//bind ^m xm big` (Ctrl+M). Every command is in [docs/commands.md](docs/commands.md).

## Settings

Settings are kept for each character. On Ashita they are in `config\addons\ximap` in your Ashita folder, and `/xm` opens the settings window. On Windower they are in `addons\ximap\data`, and you change them with `//xm set`.

| Setting | Default | What it does |
|---|---|---|
| `map_source` | `game` | Draws the game's maps. `plugin` draws the Minimap plugin's map instead, while it's loaded (Ashita) |
| `replace_compass` | off | Puts the map in the compass's place |
| `show_motion` | `game` | Opens and closes the map the way the game's windows open and close |
| `target_mark` | on | Marks your target on the map |
| `map_points` | on | Shows home points, survival guides, zone exits, waypoints and the game's other map points |
| `zoom_step` | 0.1 | How much one zoom step changes |

## Works with

ximap is part of [xirefined](https://github.com/xirefined), a set of FFXI addons.

<!-- xirefined:load (the same in every xirefined README; xihdui's tools/suite.py checks it) -->
The xirefined addons all work together. If you use several, load them in this order.

On Ashita, in your Ashita script, right after `/load addons` (xihdui first, so the title screen doesn't flicker):

```
/addon load xihdui
/addon load imguiscale
/addon load xiperf
/addon load xiwide
/addon load xirange
/addon load ximap
/addon load xikeys
```

On Windower, in `Windower\scripts\init.txt` (imguiscale is Ashita only):

```
lua load xihdui
lua load xiperf
lua load xiwide
lua load xirange
lua load ximap
lua load xikeys
```
<!-- /xirefined:load -->

## Compared with other addons

| | ximap | [Minimap plugin](https://github.com/AshitaXI/Ashita-v4beta/tree/main/docs/Minimap) (+ [minimapcontrol](https://github.com/onimitch/ffxi-ashita-minimapcontrol)) | [FFXIDB](https://docs.windower.net/plugins/ffxidb/) |
|---|---|---|---|
| Runs on | Ashita v4, Windower 4 | Ashita | Windower |
| Drawn | as a game window, in your window type | its frame, from its theme's pictures | its frame |
| The map | the game's, for the maps you hold | the game's (unknown maps can be hidden) | its map files |
| Replaces the compass | yes, optional | no | no |
| Hides in menus, fights, cutscenes | yes, your choice | with minimapcontrol | no |
| Home points, survival guides, zone exits, waypoints | yes, in the game's icons | no | its markers |
| Your target | the game's cursor | its theme's picture | a line to it |
| Wide Scan tracking arrow | yes | no | no |
| Big map with the A-O / 1-15 squares | yes | no | no |
| Your marker on the game's map screen | kept moving | no | no |
| Monster, NPC and player dots | yes, each in its colour, your party in pale blue | yes, each in its colour | yes |
| HD | with xihdui | through its theme's pictures | no |
| Settings | a window on Ashita, commands on Windower | a window | commands |
| Licence | MIT | bundled with Ashita (minimapcontrol: MIT) | closed source |

FFXIDB draws range rings and a line to your target, which ximap doesn't.

## Troubleshooting

| What you see | What to do |
|---|---|
| Nothing happens after loading it | The folder must be `addons\ximap`, not `addons\ximap\ximap` or `addons\ximap-main`. Move the files so `ximap.lua` is directly in `addons\ximap`. |
| **"Couldn't start: `ximap-<version>.dll` is missing"** (Windower: `ximap-<version>-windower.dll`) | Extract the whole zip into your Ashita or Windower folder again. If the file goes missing again, your antivirus is removing it: restore it and add an exception for `addons\ximap`. |
| **"Couldn't start: Windows won't load `ximap-<version>.dll`"** | Your antivirus blocked the DLL. Allow it, then reload ximap. `/xm status all` shows what Windows said. |
| **"Couldn't start (error 1)"** | The game hadn't set up its graphics yet, which can happen on Windower. Reload ximap once the title screen shows. |
| **"Couldn't start (error 2)"** | ximap was reloaded many times while other addons were hooked after it. Restart the game. |
| **"minimapcontrol is loaded too"** | Unload it (`/addon unload minimapcontrol`) and take it out of your Ashita script. ximap does what it did. |
| **"Unloaded. A small part stays ..."** after unloading ximap | Nothing to do. An addon loaded after ximap still holds a small part of it, which does no work. |
| A grid instead of the map | You don't hold that zone's map, so the map screen has none either. If the map screen has one, `/xm status` says why, and `/xm status all` names the map's file. |
| No home points or survival guides | They come from the game's own files. Type `/xm points dump` and look at `pointsdump.txt` in the addon's folder: its "from the game's file" line says whether they were read. |

To report a problem, type `/xm report` and open a [new issue](https://github.com/xirefined/ximap/issues/new/choose). On Ashita the report is on your clipboard, so paste it in. On Windower, attach `addons\ximap\report.txt`. The report holds the versions, your graphics setup and ximap's state, and no paths or names.

## Uninstall

1. With the game closed, delete `addons\ximap`. While the game runs, its DLL is in use.
2. Remove its line from your Ashita script (Windower: `scripts\init.txt`).
3. Optional, on Ashita: delete `config\addons\ximap` too. It holds your settings, and the map points older versions kept (`mappoints.dat`). On Windower they were in `addons\ximap\data`, so they are already gone.

## Build it yourself

In Linux or WSL (Ubuntu: `sudo apt install gcc-mingw-w64-i686 luajit python3`), from a clone at a release tag. The packer refuses main between releases, as it holds changes waiting for the next one.

```bash
git checkout v<version>
bash tools/release.sh       # builds the DLL, packs build/release/ximap-<version>.zip and ximap-<version>-windower.zip
```

`bash tools/ci.sh` runs the checks that need no game: the Lua tests and the DLL build. The rest are Windows programs that `powershell -File tools\install.ps1` runs before it installs. Some read the installed game's files or replay xihdui's captures, found through `XM_ASHITA` and `XM_FFXI` in `local.env`. GitHub builds each release's zips the same way from its tag. More in [TECHNICAL.md](TECHNICAL.md#build-install-and-release-from-source).

## Contributing

Bug reports and pull requests go to the [repository](https://github.com/xirefined/ximap). How to set up and send a change is in [CONTRIBUTING.md](https://github.com/xirefined/ximap/blob/main/CONTRIBUTING.md).

## Credits and licence

MIT ([LICENSE](LICENSE)). The code is written by AI (Claude, by Anthropic). No art is AI-generated. The Minimap plugin is by atom0s. When the map shows, and the game's menu names, come from minimapcontrol by onimitch (MIT, `addons\ximap\LICENSE-minimapcontrol.txt`). Where every picture comes from: [ASSETS.md](ASSETS.md). FINAL FANTASY XI and its art belong to Square Enix. How it works: [TECHNICAL.md](TECHNICAL.md). Changes: [CHANGELOG.md](CHANGELOG.md).
