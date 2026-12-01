- For contributors: releases are made on GitHub (Actions, "prepare release"), from main, when the maintainer decides:
  the `changes/` files are gathered into the changelog then, and the version set then. A change or a pull request no
  longer touches the version or CHANGELOG.md (a pull request that does is refused), and `bash tools/release.sh
  --release` is gone; a test build's fourth number (0.31.0.7) comes from git when it is built (`tools/xiver.py build`),
  and `tools/install.ps1` names the DLL with it and writes it into the copies it installs.
- For contributors: what GitHub checks without the game is `tools/ci.sh` (run it in WSL or on Linux).
