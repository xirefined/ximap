#!/bin/bash
# What can be checked without the game, on Linux or in WSL (luajit, gcc-mingw-w64-i686, python3): the DLL and its test
# programs compile, the Lua tests pass, the Python parses, and nothing that must not be shared was added.
# .github/workflows/checks.yml runs it on every push and pull request, and "prepare release" on the release it makes.
# The tests that need the game's files or Windows run in tools/install.ps1.
#   bash tools/ci.sh
set -e
cd "$(dirname "$0")/.."
step() { echo "== $1"; }
step 'The DLL compiles'; bash dll/build.sh 0.0.0
step 'Lua tests'; bash tests/run.sh
step 'Python parses'; python3 -m compileall -q tools tests
step 'The docs agree with the repo'; python3 -I tools/docscheck.py
step 'Nothing that must not be shared'
# (what is committed, as git lists it. A working copy made by Windows' git (a worktree) read from WSL: its .git names a
# Windows path and git can't read it. Said and skipped there, never passed in silence; on GitHub it fails)
skipped=''
if files=$(git ls-files 2>/dev/null); then
    bad=$(echo "$files" | grep -iE '\.(tex|bin|dat|dll|exe|npz|bmp|log|ttf|otf|ttc)$' || true)
    if [ -n "$bad" ]; then echo "$bad"; exit 1; fi
elif [ -n "$GITHUB_ACTIONS" ]; then
    echo "not a git checkout: what is committed could not be read"; exit 1
else
    echo "skipped: git cannot read this checkout here (run it in the main folder, or in a clone made in WSL)"
    skipped=' (but one skipped: nothing that must not be shared)'
fi
echo "ci: every check passed$skipped"
