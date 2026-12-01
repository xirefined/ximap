#!/bin/bash
# Packs a release (in WSL, or on Linux: it needs MinGW, as dll/build.sh does):
#   bash tools/release.sh
# builds ximap (dll/build.sh) and packs build/release/ximap-<version>.zip (Ashita) and ximap-<version>-windower.zip
# (Windower 4: the files windower/MANIFEST lists, and the same documents) for a GitHub release. It packs only a release
# as made by "prepare release" on GitHub (TECHNICAL.md, "Versions and releases"): tools/xiver.py packable, nothing
# waiting in changes/ and the changelog's newest section this version's.
# Ashita's zip: addons/ximap/*.lua, LICENSE-minimapcontrol.txt, ximap-<version>.dll, LICENSE, README.md, TECHNICAL.md,
# CHANGELOG.md, ASSETS.md, docs/*.md (every file README.md links: it refuses to pack if one is missing). Extracted into
# an Ashita v4 folder, it lands in addons\ximap. Nothing of the game's is packed (the window's pieces and sounds are read
# from the player's own game files when the addon loads), so nothing is skipped with XIREFINED_CI set (GitHub's
# runner). Run tools/install.ps1 first: it builds and runs every test, the Windows-only ones too.
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
ver="$(python3 "$root/tools/xiver.py" current)"
python3 "$root/tools/xiver.py" packable || exit 1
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
# Windower 4's: the files windower/MANIFEST lists (its entry, its host, the shared logic, its DLL), the same documents;
# extracted into the Windower folder, it lands in addons\ximap
docs = [(f, n) for f, n in files if n.endswith('.md') or n == 'LICENSE']
wfiles = []
for line in open(f'{root}/windower/MANIFEST', encoding='utf-8'):
    p = line.strip().replace('{ver}', ver)
    if p: wfiles.append((f'{root}/{p}', os.path.basename(p)))
with zipfile.ZipFile(out.replace('.zip', '-windower.zip'), 'w', zipfile.ZIP_DEFLATED) as z:
    for src, name in wfiles + docs:
        z.write(src, f'addons/ximap/{name}')
EOF
echo "packed build/release/ximap-$ver.zip and ximap-$ver-windower.zip"
