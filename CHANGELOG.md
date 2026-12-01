# Changelog

## Unreleased

- With xihdui and the window's opacity below full, the vignette no longer darkens a band above the map (between the zone's name and the map): xihdui took the top of its square higher.
- The update check costs a frame almost nothing once it is done: whether the release it found is newer than yours is worked out once, when it is read or found, not every frame, and whether you are in game is asked only while there is something to say (about 2 microseconds less a frame, in each of the suite's addons).

## 0.31.0 (2026-11-30)

- The addon's folder is kept clear of builds' DLLs too (their names carry a fourth number between releases: `ximap-0.30.14.1.dll`), as it is of older versions' DLLs.
- For contributors: changes add their lines here and raise the build number; `bash tools/release.sh --release` makes a release (TECHNICAL.md, "Versions and releases"), and packing refuses a build or lines left here.
- For contributors: `.github/workflows/release.yml` (the suite's, unchanged) makes the GitHub release from a pushed `v*` tag with `tools/release.sh`; the DLLs build to the same bytes wherever they're built (no link time stamp, a fixed image base).
- On Windower, what a command takes, and the list of commands, are said with `//xm` (the update check, Ashita's only, left out of it); `//xm` alone says there is no settings window and how to change settings.
- A missing DLL's message says where to extract the zip: into the Ashita or Windower folder (it holds `addons\ximap`).
- For contributors: the docs checked against the code: every setting with its default in docs/commands.md, the settings window's Big map tab, the default map (the game's own) in TECHNICAL.md and ASSETS.md, the update steps and troubleshooting messages as the code says them, the bug form for Windower, AGENTS.md's checks and `local.env`.
- `/xm status` and `/xm perf` also say how long making the game's map's pictures into textures took since ximap loaded (the longest and the last; once a zone, in one frame).
- For contributors: `tools/release.sh --release` works on a Windows checkout too (run from WSL: its lines end \r\n).
- On Windower, ximap no longer crashes the game at start-up when an addon loaded just after it hooks the same frame
  call (portfix): ximap's one-frame hook for work done on the game's drawing thread, once left under the other
  addon's, was put in a second time and the two called each other for ever. It now stays where it was left and does
  that work from there.
- On Ashita, ximap hooks the game's graphics, makes its textures and lets them go on the thread that draws the game, as
  on Windower: Ashita loads and unloads addons on another thread while the game draws, which could crash it now and
  then at `/addon load`, `reload` or `unload ximap`. ximap now starts at the first frame after it is loaded (a `/xm`
  command typed in between runs just after), and its unload takes its hooks out at the next frame.

## 0.30.14 (2026-11-29)

- Links, the update check and the bug report point at the xirefined organisation on GitHub (github.com/xirefined/ximap).

## 0.30.13 (2026-11-29)

- A hook of ximap's is not relinked into a loop: another addon's DLL asking it to call a hook that leads back to it, or round any loop, is refused (a loop of hooks that only pass through stops the game drawing).

## 0.30.12 (2026-11-29)

- On Windower, what ximap does with the game's graphics device is done on the thread that draws: its install and uninstall and the game's files read into textures, handed to the next frame; the game's map's picture made into its texture as it is drawn. Windower runs its addons on a thread of their own, and the device is not made for two (DXVK broke that way).

## 0.30.11 (2026-11-29)

- The game's code and its device found, and the hook chain walked, by the suite's shared code (`xi_find.h`, `xi_chain.c`): a pattern is taken only where it is once, in the game's code. Every pattern was checked on the game's code: each is there once, where it was found before (the one for the game's options made longer: the same function is there twice).

## 0.30.10 (2026-11-29)

- On Windower, with xihdui there, the map's markers, orbs and arrows on the screen are xihdui's HD pictures, as on Ashita (its pack, `addons\xihdui\xh_textures.bin`, was looked for on Ashita only).

## 0.30.9 (2026-11-29)

- xihdui's exports, its shared state and its pack by their names (`xh_`, `xh_textures.bin`): needs xihdui with them.

## 0.30.8 (2026-11-29)

- The commands are `/xm` and `/ximap`.
- Its modules, exports and settings' ids are named `xm_`.

## 0.30.7 (2026-11-29)

- Without xihdui, the map's border is as thick on every side: the right and bottom were thicker (the sharp map on the screen was not moved where the game's copy of its interface puts it, half a texel right and down).

## 0.30.6 (2026-11-29)

- The window's title is no longer covered by the compass's N: with the title and the compass's letters shown, the window's top leaves room for the letters (and, with the zone's name shown, the room under the name).

## 0.30.5 (2026-11-29)

- The tracked target's distance is shown to two decimal places, as xirange shows it.

## 0.30.4 (2026-11-29)

- The distance to the tracked target is ximap's own on both loaders: live while the game draws the target, else from its track. ximap no longer asks xirange for it (on Windower, xirange's answers lagged and stuck for a far target).

## 0.30.2 (2026-11-29)

- A tracked target that is also your target is marked by the target's cursor alone: the Wide Scan arrow was drawn under it. Its name and distance stay in the window; the arrow comes back once you target something else.

## 0.30.1 (2026-11-29)

- The target's cursor and the Wide Scan arrow slide onto the map's edge as their target leaves the map: they jumped down by half their height there, and were cut off under the window's frame just before.

## 0.30.0 (2026-11-29)

- Your current target is marked on the maps with the cursor the game shows over it in the field (its menu cursor, turned to point down, animated as the game's): its tip on the target, or on the map's edge toward it when it is further than the map shows. `/xm target on | off`, its size `/xm set target_size <0.5..3>`; with xihdui, its HD cursor.

## 0.29.6 (2026-11-29)

- **Windower 4:** ximap runs on Windower too (`ximap-<version>-windower.zip`), the same map and window, every setting
  by command (`//xm`).
- **No Minimap plugin needed:** ximap draws the game's own maps, those its map screen shows, for the maps you hold
  (a grid where you hold none), placed as the game places you; on Ashita with Remapster (through Pivot), its sharper
  maps. On Ashita the plugin's map can still be chosen (`/xm set map_source plugin`).
- The dots' colours, opacity and visibility and the zoom step are ximap's own settings now (taken once from the
  plugin's), sent to the plugin while it is loaded.
- New commands: `zoom`, `zoomstep`, `dots`, `gamemap`, and every setting by name: `list`, `get`, `set`, `reset`, `help`.
- The big map's squares (A-O, 1-15) on the game's own map.
- An addon stopped by an error no longer leaves its map drawn and the game's compass hidden until the game closes.
- A map picture loads off the game's thread (no hitch on zoning or changing floors) and takes a quarter of the memory.
- Every number setting by command keeps to its range.
- The buttons' sounds: the game's muted background volume is no longer kept as its volume (silent buttons), and the
  game's click is kept as click.wav once heard (on Windower there was no click).
- Replacing the compass, the window no longer jumps to the top left for a frame.
- On ximap's own map the arrow takes the arrow opacity, and with the game's map off it shows the grid.

## 0.27.16 (2026-11-28)

- The player's ball on the maps is round: drawn from a picture of its own, its rim no longer cut off at the sides.

## 0.27.15 (2026-11-28)

- The small map keeps its arrow while the big map is open zoomed far out (the small map zoomed in many times past it took the arrow for the Minimap plugin's frame).

## 0.27.14 (2026-11-28)

- No map points in the Mog House: it keeps its town's zone, and the town's home points and guides were drawn over its empty map.

## 0.27.12 (2026-11-25)

- minimapcontrol's settings are read at a character's first login with ximap; they were read at a later reload, over choices made since.
- The big map's button and key reach the game while ximap is off and on the title and character screens.
- `update` says why a check failed (no connection, timed out), not "none published", and switched on it checks the same session.
- `report` lists xikeys.

## 0.27.11 (2026-11-25)

- Loaded or reloaded while a zone is still loading, the map waits for the game's compass there too (8 seconds at most).

## Earlier versions

Earlier changes are in the git history.
