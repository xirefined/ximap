#!/bin/bash
# Builds ximap (dll/build.sh) and packs build/release/ximap-<version>.zip for a GitHub release:
#   addons/ximap/*.lua, LICENSE-minimapcontrol.txt, ximap-<version>.dll, LICENSE, README.md, TECHNICAL.md
# Extracted into an Ashita v4 folder, it lands in addons\ximap. Nothing of the game's is packed (the window's
# pieces and sounds are read from the player's own game files when the addon loads).
#   bash tools/release.sh            (run tools/install.ps1 first: it builds and runs the tests)
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
ver="$(sed -n "s/^addon.version *= *'\([^']*\)'.*/\1/p" "$root/addon/ximap/ximap.lua")"
bash "$root/dll/build.sh" "$ver" >/dev/null
mkdir -p "$root/build/release"
zip="$root/build/release/ximap-$ver.zip"
python3 - "$root" "$ver" "$zip" <<'EOF'
import glob, os, sys, zipfile
root, ver, out = sys.argv[1:]
files = [(f, os.path.basename(f)) for f in sorted(glob.glob(f'{root}/addon/ximap/*.lua'))]
files += [(f'{root}/addon/ximap/LICENSE-minimapcontrol.txt', 'LICENSE-minimapcontrol.txt'),
          (f'{root}/dll/ximap-{ver}.dll', f'ximap-{ver}.dll'),
          (f'{root}/LICENSE', 'LICENSE'), (f'{root}/README.md', 'README.md'), (f'{root}/TECHNICAL.md', 'TECHNICAL.md')]
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for src, name in files:
        z.write(src, f'addons/ximap/{name}')
EOF
echo "packed build/release/ximap-$ver.zip"
