#!/bin/bash
# Builds minimapnative-<version>.dll (32-bit, for FFXI), replay.exe (a captured frame through it, to a BMP) and
# tests/test_dat.exe (the DAT reader against the game's files) and tests/test_gdip.exe (gdiphook.h against GDI+).
# Run in WSL (MinGW): ./build.sh <version>
set -e
here="$(cd "$(dirname "$0")" && pwd)"
v="${1:-0.0.0}"
i686-w64-mingw32-gcc -O2 -Wall -shared -static-libgcc -s -o "$here/minimapnative-$v.dll" "$here/minimapnative.c"
i686-w64-mingw32-gcc -O1 -Wall -o "$here/replay.exe" "$here/replay.c" -ld3d8 -lgdi32 -lm
i686-w64-mingw32-gcc -O1 -Wall -o "$here/../tests/test_dat.exe" "$here/../tests/test_dat.c"
i686-w64-mingw32-gcc -O2 -Wall -Wno-unused-function -o "$here/../tests/test_gdip.exe" "$here/../tests/test_gdip.c"
echo "built $here/minimapnative-$v.dll and replay.exe"
