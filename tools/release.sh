#!/bin/bash
# Releases (run in WSL: it needs MinGW and luajit, as dll/build.sh and tests/run.sh do):
#   bash tools/release.sh --release [--minor | --major | --version X]
#       makes a release of main: 0.30.15 after 0.30.14.n (--minor 0.31.0, --major 1.0.0). It stops if CHANGELOG.md's
#       "## Unreleased" is empty or the tree has changes; renames that heading "## X (date)", sets X in both loaders'
#       entries, runs the Lua tests and the build, commits "X: release" and tags vX (annotated) here. Nothing is pushed.
#   bash tools/release.sh
#       builds ximap (dll/build.sh) and packs build/release/ximap-<version>.zip (Ashita) and
#       ximap-<version>-windower.zip (Windower 4: the files windower/MANIFEST lists, and the same documents) for a
#       GitHub release. It refuses a build's version (four numbers: 0.30.14.1) and lines left under "## Unreleased".
# Ashita's zip: addons/ximap/*.lua, LICENSE-minimapcontrol.txt, ximap-<version>.dll, LICENSE, README.md, TECHNICAL.md,
# CHANGELOG.md, ASSETS.md, docs/*.md (every file README.md links: it refuses to pack if one is missing). Extracted into
# an Ashita v4 folder, it lands in addons\ximap. Nothing of the game's is packed (the window's pieces and sounds are read
# from the player's own game files when the addon loads). Run tools/install.ps1 first: it builds and runs every test,
# the Windows-only ones too.
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
ver="$(sed -n "s/^addon.version *= *'\([^']*\)'.*/\1/p" "$root/addon/ximap/ximap.lua")"
unreleased() {   # (exit 0 when CHANGELOG.md's "## Unreleased" has lines under it)
    python3 - "$root" <<'EOF'
import re, sys
log = open(f'{sys.argv[1]}/CHANGELOG.md', encoding='utf-8').read()
m = re.search(r'^## Unreleased[ \t]*\r?\n(.*?)(?=^## |\Z)', log, re.M | re.S)
sys.exit(0 if m and m.group(1).strip() else 1)
EOF
}

if [ "$1" = "--release" ]; then
    shift
    cd "$root"
    # (a Windows checkout read from WSL: its files end lines \r\n, as Windows' git (core.autocrlf) wrote them; WSL's git
    # is told the same when that makes the tree clean, or it sees every file changed)
    if [ -n "$(git status --porcelain --untracked-files=no)" ] &&
       [ -z "$(GIT_CONFIG_PARAMETERS="'core.autocrlf=true'" git status --porcelain --untracked-files=no)" ]; then
        export GIT_CONFIG_PARAMETERS="'core.autocrlf=true'"
    fi
    if [ -n "$(git status --porcelain --untracked-files=no)" ]; then echo "the tree has changes: commit or set them aside first" >&2; exit 1; fi
    if ! unreleased; then echo "CHANGELOG.md's \"## Unreleased\" is empty (or missing): nothing to release" >&2; exit 1; fi
    new="$(python3 - "$ver" "$@" <<'EOF'
import sys
cur, args = sys.argv[1], sys.argv[2:]
p = [int(x) for x in cur.split('.')]
if '--version' in args:
    q = [int(x) for x in args[args.index('--version') + 1].split('.')]
    if len(q) != 3: sys.exit('a release is three numbers')
elif '--major' in args: q = [p[0] + 1, 0, 0]
elif '--minor' in args: q = [p[0], p[1] + 1, 0]
else: q = [p[0], p[1], p[2] + 1]
if q <= p: sys.exit(f'{".".join(map(str, q))} is not after {cur}')
print('.'.join(map(str, q)))
EOF
)"
    day="$(date -u +%Y-%m-%d)"   # (the day in UTC: the same on every machine)
    python3 - "$root" "$new" "$day" <<'EOF'
import re, sys
root, new, day = sys.argv[1:]
def rw(path, pat, rep):
    s = open(path, encoding='utf-8', newline='').read(); t = re.sub(pat, rep, s, count=1, flags=re.M)
    if t == s: sys.exit(f'nothing changed in {path}')
    open(path, 'w', encoding='utf-8', newline='').write(t)
rw(f'{root}/CHANGELOG.md', r'^## Unreleased[ \t]*(?=\r?$)', f'## {new} ({day})')   # (a Windows checkout's lines end \r\n)
rw(f'{root}/addon/ximap/ximap.lua', r"^(addon\.version\s*=\s*')[^']*'", rf"\g<1>{new}'")
rw(f'{root}/windower/ximap/ximap.lua', r"^(_addon\.version\s*=\s*')[^']*'", rf"\g<1>{new}'")
EOF
    if ! { bash tests/run.sh >/dev/null && bash dll/build.sh "$new" >/dev/null; }; then
        git checkout -- CHANGELOG.md addon/ximap/ximap.lua windower/ximap/ximap.lua
        echo "the tests or the build failed: nothing released (bash tests/run.sh, bash dll/build.sh $new)" >&2; exit 1
    fi
    git commit -q -m "$new: release" -- CHANGELOG.md addon/ximap/ximap.lua windower/ximap/ximap.lua
    git tag -a "v$new" -m "ximap $new"
    echo "released $new (commit $(git rev-parse --short HEAD), tag v$new), nothing pushed; pack it: bash tools/release.sh"
    exit 0
fi

case "$ver" in *.*.*.*) echo "$ver is a build, not a release: make one first (bash tools/release.sh --release)" >&2; exit 1;; esac
if unreleased; then echo "lines are left under \"## Unreleased\" in CHANGELOG.md: they belong in a release" >&2; exit 1; fi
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
