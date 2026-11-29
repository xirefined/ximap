#!/bin/bash
# The Lua tests (Windower's entry too) and a syntax check of every addon file, Ashita's and Windower's (Linux and WSL: needs luajit)
cd "$(dirname "$0")/.."
fail=0
for f in $(git ls-files 'addon/*.lua' 'windower/*.lua'); do luajit -e "assert(loadfile([[$f]]))" || fail=1; done
cd tests && for t in test_addon test_windower lua51_check test_xireport test_native; do luajit $t.lua || fail=1; done
exit $fail
