#!/bin/bash
# Builds ximap (dll/build.sh) and packs build/release/ximap-<version>.zip for a GitHub release:
#   addons/ximap/*.lua, LICENSE-minimapcontrol.txt, ximap-<version>.dll, LICENSE, README.md, TECHNICAL.md,
#   CHANGELOG.md, ASSETS.md, docs/*.md (every file README.md links: it refuses to pack if one is missing)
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
import glob, os, re, sys, zipfile
root, ver, out = sys.argv[1:]
files = [(f, os.path.basename(f)) for f in sorted(glob.glob(f'{root}/addon/ximap/*.lua'))]
files += [(f'{root}/addon/ximap/LICENSE-minimapcontrol.txt', 'LICENSE-minimapcontrol.txt'),
          (f'{root}/dll/ximap-{ver}.dll', f'ximap-{ver}.dll')]
files += [(f'{root}/{n}', n) for n in ('LICENSE', 'README.md', 'TECHNICAL.md', 'CHANGELOG.md', 'ASSETS.md')]
files += [(f, 'docs/' + os.path.basename(f)) for f in sorted(glob.glob(f'{root}/docs/*.md'))]
# (the README's links work in the unzipped folder too: each file it links is packed)
packed = {name for _, name in files}
links = re.findall(r'\]\(([^)#]+)(?:#[^)]*)?\)', open(f'{root}/README.md', encoding='utf-8').read())
missing = [l for l in links if '://' not in l and l not in packed]
if missing: sys.exit('README.md links what the zip would not hold: ' + ', '.join(missing))
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for src, name in files:
        z.write(src, f'addons/ximap/{name}')
EOF
echo "packed build/release/ximap-$ver.zip"
