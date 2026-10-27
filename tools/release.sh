#!/bin/bash
# Builds minimapnative (dll/build.sh) and packs build/release/minimapnative-<version>.zip for a GitHub release:
#   addons/minimapnative/*.lua, LICENSE-minimapcontrol.txt, minimapnative-<version>.dll, LICENSE, README.md
# Extracted into an Ashita v4 folder, it lands in addons\minimapnative. Nothing of the game's is packed (the window's
# pieces and sounds are read from the player's own game files when the addon loads).
#   bash tools/release.sh            (run tools/install.ps1 first: it builds and runs the tests)
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
ver="$(sed -n "s/^addon.version *= *'\([^']*\)'.*/\1/p" "$root/addon/minimapnative/minimapnative.lua")"
bash "$root/dll/build.sh" "$ver" >/dev/null
mkdir -p "$root/build/release"
zip="$root/build/release/minimapnative-$ver.zip"
python3 - "$root" "$ver" "$zip" <<'EOF'
import glob, os, sys, zipfile
root, ver, out = sys.argv[1:]
files = [(f, os.path.basename(f)) for f in sorted(glob.glob(f'{root}/addon/minimapnative/*.lua'))]
files += [(f'{root}/addon/minimapnative/LICENSE-minimapcontrol.txt', 'LICENSE-minimapcontrol.txt'),
          (f'{root}/dll/minimapnative-{ver}.dll', f'minimapnative-{ver}.dll'),
          (f'{root}/LICENSE', 'LICENSE'), (f'{root}/README.md', 'README.md')]
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for src, name in files:
        z.write(src, f'addons/minimapnative/{name}')
EOF
echo "packed build/release/minimapnative-$ver.zip"
