"""The layout test (tests\\test_layout.py: in-game captures replayed through a real Direct3D 8 device) on the Direct3D 8s
players use, each in a folder of its own with a copy of replay.exe (a d3d8.dll beside the program wins the DLL search):
  native     Windows' own Direct3D 8
  dxvk       DXVK's d3d8.dll and d3d9.dll (Direct3D 8 on Vulkan), from the game's folder (XM_FFXI) if it has them
  d3d8to9    crosire's d3d8to9 (Direct3D 8 on Windows' Direct3D 9)
  dgv-d3d11  dgVoodoo2's D3D8.dll, its output on Direct3D 11
  dgv-d3d12  dgVoodoo2's D3D8.dll, its output on Direct3D 12
The wrappers' files are downloaded by hand into build\\wrappers\\dl (not committed): d3d8to9.dll (d3d8to9's d3d8.dll),
dgv_D3D8.dll and dgVoodoo.conf (dgVoodoo2's MS\\x86\\D3D8.dll and dgVoodoo.conf). A setup whose files are missing is
skipped. Each replay says which d3d8.dll ran and what it loaded, to show it was that one.
Run after tools\\install.ps1 (it builds replay.exe and the DLL): python tools\\wrappers.py [dll]"""
import glob, os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DLLDIR, OUT = os.path.join(ROOT, 'dll'), os.path.join(ROOT, 'build', 'wrappers')
DL = os.path.join(OUT, 'dl')
p = os.path.join(ROOT, 'local.env')
if os.path.exists(p):
    for line in open(p, encoding='utf-8'):
        k, _, v = line.strip().partition('=')
        if k.startswith('XM_') and v and not os.environ.get(k): os.environ[k] = v.strip()

def newest_dll():
    def ver(q): m = re.search(r'ximap-(\d+(?:\.\d+){2,})\.dll$', q); return m and tuple(int(x) for x in m.group(1).split('.'))
    return max((q for q in glob.glob(os.path.join(DLLDIR, 'ximap-*.dll')) if ver(q)), key=ver)

def conf(api):   # dgVoodoo.conf with its output API set, windowed, no watermark
    s = open(os.path.join(DL, 'dgVoodoo.conf'), encoding='utf-8', errors='replace').read()
    s = re.sub(r'(?m)^OutputAPI\s*=.*$', 'OutputAPI                            = ' + api, s)
    s = re.sub(r'(?m)^FullScreenMode\s*=.*$', 'FullScreenMode                       = false', s)
    s = re.sub(r'(?m)^dgVoodooWatermark\s*=.*$', 'dgVoodooWatermark                   = false', s)
    out = os.path.join(OUT, 'dgVoodoo-%s.conf' % api)
    open(out, 'w', encoding='utf-8').write(s)
    return out

def main():
    dll = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else newest_dll()
    game = os.environ.get('XM_FFXI', '')
    setups = [('native', {})]
    if game and os.path.exists(os.path.join(game, 'd3d8.dll')) and os.path.exists(os.path.join(game, 'd3d9.dll')):
        setups.append(('dxvk', {'d3d8.dll': os.path.join(game, 'd3d8.dll'), 'd3d9.dll': os.path.join(game, 'd3d9.dll')}))
    setups.append(('d3d8to9', {'d3d8.dll': os.path.join(DL, 'd3d8to9.dll')}))
    if os.path.exists(os.path.join(DL, 'dgVoodoo.conf')):
        setups.append(('dgv-d3d11', {'D3D8.dll': os.path.join(DL, 'dgv_D3D8.dll'), 'dgVoodoo.conf': conf('d3d11_fl11_0')}))
        setups.append(('dgv-d3d12', {'D3D8.dll': os.path.join(DL, 'dgv_D3D8.dll'), 'dgVoodoo.conf': conf('d3d12_fl11_0')}))
    fails = 0
    for name, files in setups:
        d = os.path.join(OUT, name)
        shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
        missing = [src for src in files.values() if not os.path.exists(src)]
        if missing: print('%s: skipped (missing %s)' % (name, ', '.join(missing))); continue
        for dst, src in files.items(): shutil.copy(src, os.path.join(d, dst))
        shutil.copy(os.path.join(DLLDIR, 'replay.exe'), d)
        env = dict(os.environ, XM_REPLAY=os.path.join(d, 'replay.exe'))
        r = subprocess.run([sys.executable, os.path.join(ROOT, 'tests', 'test_layout.py'), dll], capture_output=True, text=True, env=env, cwd=os.path.join(ROOT, 'tests'))
        open(os.path.join(d, 'test.log'), 'w', encoding='utf-8').write(r.stdout + r.stderr)
        which = re.search(r'(?m)^d3d8: .*$', r.stdout)   # (which Direct3D 8 it was: the first replay's own word)
        ok = r.returncode == 0 and 'all passed' in r.stdout
        n = len(re.findall(r'(?m)^ok ', r.stdout))
        print('%s: %s (%d checks)%s' % (name, 'all passed' if ok else 'FAILED', n, ('; ' + which.group(0)) if which else ''))
        if not ok:
            fails += 1
            for l in (r.stdout + r.stderr).splitlines():
                if l.startswith('FAIL') or 'rror' in l: print('  ' + l[:200])
    print('wrappers: all passed' if not fails else 'wrappers: %d failed' % fails)
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
