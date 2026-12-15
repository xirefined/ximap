#!/bin/bash
# Builds ximap-<version>.dll (32-bit, for FFXI), replay.exe (a captured frame through it, to a BMP) and
# tests/test_dat.exe (the DAT reader against the game's files), tests/test_gdip.exe (gdiphook.h against GDI+) and
# tests/test_gamemap.exe (the game's map pictures read and decoded), tests/test_render_call.exe (Windower's calls made
# on the render thread, under another addon's Present hook), tests/test_gmupload.exe (the game's map picture put into its
# texture over frames, on a real Direct3D 8 device).
# Run in WSL (MinGW): ./build.sh <version>
set -e
here="$(cd "$(dirname "$0")" && pwd)"
v="${1:-0.0.0}"
i686-w64-mingw32-gcc -O2 -msse2 -mfpmath=sse -Wall -shared -static-libgcc -s -Wl,--no-insert-timestamp,--image-base=0x6c400000 -o "$here/ximap-$v.dll" "$here/ximap.c"
# Windower 4's: the same code as a Lua C module (windower/lua_module.c, which includes ximap.c) calling Lua through
# Windower's LuaCore.dll, by an import library made from windower/luacore.def
i686-w64-mingw32-dlltool -d "$here/windower/luacore.def" -l "$here/windower/libluacore.a" -D LuaCore.dll
i686-w64-mingw32-gcc -O2 -msse2 -mfpmath=sse -Wall -shared -static-libgcc -s -Wl,--no-insert-timestamp,--image-base=0x6c800000 -o "$here/ximap-$v-windower.dll" "$here/windower/lua_module.c" "$here/windower/libluacore.a" -Wl,--kill-at
i686-w64-mingw32-gcc -O1 -Wall -o "$here/replay.exe" "$here/replay.c" -ld3d8 -lgdi32 -lm
i686-w64-mingw32-gcc -O1 -Wall -o "$here/../tests/test_dat.exe" "$here/../tests/test_dat.c"
i686-w64-mingw32-gcc -O2 -Wall -Wno-unused-function -o "$here/../tests/test_gdip.exe" "$here/../tests/test_gdip.c"
i686-w64-mingw32-gcc -O1 -Wall -Wno-unused-function -o "$here/../tests/test_gamemap.exe" "$here/../tests/test_gamemap.c" -lm
i686-w64-mingw32-gcc -O1 -Wall -o "$here/../tests/test_wmodule.exe" "$here/../tests/test_wmodule.c"
i686-w64-mingw32-gcc -O1 -Wall -I"$here" -o "$here/../tests/test_render_call.exe" "$here/../tests/test_render_call.c"
i686-w64-mingw32-gcc -O1 -Wall -o "$here/../tests/test_gmupload.exe" "$here/../tests/test_gmupload.c" -ld3d8
echo "built $here/ximap-$v.dll and replay.exe"
