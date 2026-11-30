# ximap: guide for AI coding assistants

The guide for people is [CONTRIBUTING.md](CONTRIBUTING.md).

## What it is

An addon for [Ashita v4](https://www.ashitaxi.com/) and Windower 4: a minimap for FINAL FANTASY XI that looks like part of the game: the game's own maps (those its map screen shows, for the maps the player holds) in a window drawn from the game's own pieces, in the game's own interface layer. Ashita's Minimap plugin is optional: with `map_source plugin`, its map is drawn in the window instead. A Lua addon loads a 32-bit DLL that hooks the game's Direct3D 8 device. **No game file is changed.** Details:
[TECHNICAL.md](TECHNICAL.md). One of a suite of seven that work alone or together: xihdui, ximap, xirange, xiperf, xiwide, imguiscale, xikeys.

| Folder | Contents |
|---|---|
| `addon/ximap/` | Lua: `xm_app.lua` the logic both loaders share (plain Lua 5.1), `xm_commands.lua` its commands, `ximap.lua` Ashita's entry, `xm_host_ashita.lua` Ashita's side; settings, window, buttons, tracking; `xm_plugin.lua` talks to the Minimap plugin (optional) |
| `windower/` | Windower's entry (`windower/ximap/ximap.lua`, `xm_host_windower.lua`) and `MANIFEST`, the files its build gets |
| `dll/` | C: `ximap.c` draws and hooks, in pieces (`dll/xm/*.c`, included by it in order: one unit); `dat.h` reads pieces from the game's files; `replay.c` plays a recorded frame offline; `buttons.h` draws the zoom buttons; `font0.h`, `letters.h` and `typecol.h` are measurements (numbers only); `xi_find.h` and `xi_chain.c` are the suite's shared code (from xihdui by its `tools/suite.py sync`) |
| `tests/`, `tools/` | tests, installing, the release zip, the Direct3D 8 wrappers check |
| `xireport.lua`, `xiupdate.lua`, `tests/test_xireport.lua`, `.github/workflows/release.yml` | shared by the seven, the same file in each: change them in xihdui, then run `python tools/suite.py sync` there |

## Making a change

1. Work on a branch. Check `git status` first, and leave uncommitted work that is not yours alone.
2. Follow the style of the code around it (comment density, names, idiom). Comments say why.
3. Check it (below), and in the game where it can be seen. State what was checked and what could not be.
4. Add the change's lines at the end of `## Unreleased` in `CHANGELOG.md`, adding the heading at its top when a
   release has just renamed it (what it does for a player; `- For contributors:`
   for lines only contributors care about) and raise the build number: the fourth number of `addon.version` in
   `addon/ximap/ximap.lua` and `_addon.version` in `windower/ximap/ximap.lua` (0.30.14.1 to 0.30.14.2), both the same.
   Releases are the maintainer's (`bash tools/release.sh --release`, TECHNICAL.md's "Versions and releases").

## Checks

| Check | Command | Who |
|---|---|---|
| Lua tests | `bash tests/run.sh` (needs luajit; WSL on Windows) | anyone |
| The DLL compiles | `bash dll/build.sh 0.0.0` (needs gcc-mingw-w64-i686) | anyone |
| The Python tools compile | `python3 -m compileall -q tools tests` | anyone |
| The layout tests: recorded `/xh capture` frames through `dll/replay.exe` (built by `dll/build.sh`) | `python tests\test_layout.py` (the captures under `XM_ASHITA`'s `addons\xihdui\captures`, or `XM_CAPTURES`) | anyone with the game |

GitHub runs the checks marked anyone (`.github/workflows/checks.yml`), and refuses game files and built files.

Installing: `tools\install.ps1` builds, runs every check above that the machine can (the DLL ones against the game's
files too), then installs into Ashita; `-Windower <folder>` installs Windower's build (add `-Ashita` for both). It
always needs the Ashita folder (`-Ashita`, or `XM_ASHITA`): set it, and the game's folder `XM_FFXI` if it isn't beside
Ashita's, in `local.env` beside README.md (not committed; TECHNICAL.md has the table).

## Rules specific to ximap

- The map is shown wherever the game shows its compass, and hidden where it doesn't; no per-zone rules.
- It draws in the game's interface layer, so game windows cover it. Loading before or after xihdui must both work: hooks are kept in
  order by asking to be first (`xi_chain_first`), not by going back above others.
- Saved window places, the UI scale and every window type (1 to 8) have to work; the replay tool takes `type=`, `x=`, `y=`.
- Exports, modules and settings' ids use the prefix `xm_`.
- **No AI-generated or AI-upscaled art, and no pictures of its own:** it draws the game's pieces, read on the player's PC. A
  change there is recorded in [ASSETS.md](ASSETS.md).
- `addon/ximap/LICENSE-minimapcontrol.txt` covers code that came from minimapcontrol: keep it, and say where code came from.

## Never

- Commit or share anything of Square Enix's, a capture, or a built file.
- Write to the game's files, or automate play on the live servers. Game input is for a private test server only.
- Put anyone's name, e-mail, path or chat in the repo. `/xm report` strips them.
- Rewrite history, push, publish or make releases.
- Say something works that was not run.

## Pitfalls

- Backslashes in shell heredocs get eaten. Write scripts to a file.
- Line endings are mixed: keep each file's own. Windows PowerShell 5.1's `Get-Content`/`Set-Content` corrupt UTF-8.
- Every command says what it did, or what it takes; a mistyped one is refused, not ignored.

## Committing

Use your own name, and say in the pull request if AI wrote the code and that it was run. A commit made by an assistant names the
assistant as author and committer.
