# Contributing to ximap

Bug reports, screenshots of something wrong, fixes and ideas are accepted.

## How things work here

- **The code is written with AI (Claude) and tested in game.** How it works and where its numbers come from: [TECHNICAL.md](TECHNICAL.md).
- **Nothing of Square Enix's is added**, and no file of the game's is changed.
- One of seven: xihdui, ximap, xirange, xiperf, xiwide, imguiscale, xikeys. A change that another one sees (a shared file, what they say to each other)
  is made in both.

## Bugs and ideas

`/xm report` copies what a bug report needs; paste it into a [new issue](https://github.com/xirefined/ximap/issues/new/choose). Ideas have a
form there too.

## Code

**Using an AI assistant?** It reads [AGENTS.md](AGENTS.md) (Claude Code through CLAUDE.md; most others by themselves; else point it there).

- **The addon** is Lua: edit it in Ashita's folder or copy it there, then `/addon reload ximap`.
- **The DLL:** `bash dll/build.sh 0.0.0` on Linux or WSL (needs gcc-mingw-w64-i686). TECHNICAL.md says what else a full build takes.
- **Tests:** `bash tools/ci.sh` (LuaJIT, MinGW, Python: the Lua tests, the DLL build and the rest that needs no game).
  GitHub runs it on every pull request.
- A pull request says what it fixes or does better and how it was checked, and describes it in a small file of its own,
  `changes/<name>.md` ([how](changes/README.md)). Leave CHANGELOG.md and the version alone: a release writes them, and
  a pull request that touches either is refused. Releases are made by the maintainer now and then ([how](TECHNICAL.md#versions-and-releases)).
- AI-written code is accepted if it is stated
  and has been run.

## Licence

Code you contribute is MIT, as the project.
