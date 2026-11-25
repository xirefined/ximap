# ximap, for an AI working on it

For any coding assistant (Claude, Codex, Copilot, ...) and the person using it. People's version: [CONTRIBUTING.md](CONTRIBUTING.md).

## What it is

An [Ashita v4](https://www.ashitaxi.com/) addon: a minimap for FINAL FANTASY XI that looks like part of the game: the Minimap plugin's map in a window drawn from the game's own pieces, in the game's own interface layer. A Lua addon loads a 32-bit DLL that hooks the game's Direct3D 8 device. **No game file is ever changed.** How it works in detail:
[TECHNICAL.md](TECHNICAL.md). One of a suite of six that work alone or together: xihdui, ximap, xirange, xiperf, imguiscale, xikeys.

| Folder | What |
|---|---|
| `addon/ximap/` | Lua (LuaJIT): settings, window, buttons, tracking; `mmn_plugin.lua` talks to the Minimap plugin |
| `dll/` | C: `ximap.c` draws and hooks; `dat.h` reads pieces from the game's files; `replay.c` plays a recorded frame offline; `buttons.h`, `font0.h`, `letters.h` and `typecol.h` are measurements (numbers only) |
| `tests/`, `tools/` | tests, installing, the release zip, the Direct3D 8 wrappers check |
| `xireport.lua`, `xiupdate.lua`, `tests/test_xireport.lua` | shared by the six, the same file in each: changed in xihdui first, then copied to all (`python tools/suite.py sync` there). Don't change them only here |

## Making a change

1. A branch in your fork (the author: a clean folder; other sessions may be working in it, so look at `git status` first and leave
   anyone's uncommitted work alone).
2. Read like the code around it: comment density, names, idiom. Comments say why.
3. Check it (below), and in the game where it can be seen. Say what you checked and what you couldn't.
4. `CHANGELOG.md` and the version are the author's to set as it lands: put the lines in the pull request.

## Checks

| Check | Command | Who |
|---|---|---|
| Lua tests | `bash tests/run.sh` (needs luajit; WSL on Windows) | anyone |
| The DLL compiles | `bash dll/build.sh 0.0.0` (needs gcc-mingw-w64-i686) | anyone |
| The layout tests: your own `/xh capture` frames through `replay.exe` | `python tests\test_layout.py` | anyone with the game |

GitHub runs what anyone can, and refuses game files and built files. Installing: `tools\install.ps1` (everything, then installs).

## What to know here

- The map is shown wherever the game shows its compass, and hidden where it doesn't; no per-zone rules (one was made and taken back).
- It draws in the game's interface layer, so game windows cover it. Loading before or after xihdui must both work: hooks are kept in
  order by asking to be first (`xi_chain_first`), not by going back above others.
- Saved window places, the UI scale and every window type (1 to 8) have to work; the replay tool takes `type=`, `x=`, `y=`.
- Old names: it was minimapnative (`mmn_`, `/mmn`); exports and settings keep the prefix on purpose.
- **No AI-generated or AI-upscaled art, and no picture of ximap's own at all:** it draws the game's pieces, read on the player's PC. A
  change there is recorded in [ASSETS.md](ASSETS.md).
- `addon/ximap/LICENSE-minimapcontrol.txt` covers code that came from minimapcontrol: keep it, and say where code came from.

## Never

- Commit or share anything of Square Enix's, a capture, or a built file.
- Write to the game's files, or automate play on the live servers. Game input is for a private test server only.
- Put anyone's name, e-mail, path or chat in the repo. `/xm report` strips them: keep it so.
- Rewrite history, push, publish or release: the author does that.
- Say something works that you didn't run.

## Things that cost us a day

- Backslashes in shell heredocs get eaten. Write scripts to a file.
- Line endings are mixed: keep each file's own. Windows PowerShell 5.1's `Get-Content`/`Set-Content` corrupt UTF-8.
- Every command says what it did, or what it takes; a mistyped one is refused, not ignored.

## Committing

The author's sessions: author and committer both `Claude <noreply@anthropic.com>` (`GIT_AUTHOR_*`, `GIT_COMMITTER_*`). Contributors: your
own name; say in the pull request if AI wrote the code and that you ran it. AI-written code is welcome, and this project says openly that
its own is.
