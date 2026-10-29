"""The DLL's window, laid out and drawn: in-game captures (hdui's /hdui capture, with the Minimap plugin's map in
them) played through dll\\replay.exe with different options, and what it reports (the window's place, the map's,
the buttons') and draws (pixels of the saved BMP) checked. Run: python tests\\test_layout.py [dll] [capture.txt]
(defaults: the newest dll\\ximap-*.dll, and the newest capture in Ashita's hdui captures with the map).
The captures' folder: MMN_CAPTURES, else MMN_ASHITA's addons\\xihdui\\captures and addons\\hdui\\captures (the environment, or local.env beside
README.md; not committed)."""
import glob, os, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DLLDIR = os.path.join(os.path.dirname(HERE), 'dll')
def local_env():
    """local.env's MMN_ settings (KEY=value lines) into the environment, where it has none of its own"""
    p = os.path.join(os.path.dirname(HERE), 'local.env')
    if os.path.exists(p):
        for line in open(p, encoding='utf-8'):
            k, _, v = line.strip().partition('=')
            if k.startswith('MMN_') and v and not os.environ.get(k): os.environ[k] = v.strip()
local_env()
def capture_dirs():   # (xihdui's captures, and hdui's from before it was renamed: both, the newest first)
    if os.environ.get('MMN_CAPTURES'): return [os.environ['MMN_CAPTURES']]
    if not os.environ.get('MMN_ASHITA'): return []
    return [d for d in (os.path.join(os.environ['MMN_ASHITA'], 'addons', n, 'captures') for n in ('xihdui', 'hdui')) if os.path.isdir(d)]
CAPTURE_DIRS = capture_dirs()
def all_captures():   # (every capture, the newest first: their folders are named by date and time)
    caps = [c for d in CAPTURE_DIRS for c in glob.glob(os.path.join(d, '*', 'capture.txt'))]
    return sorted(caps, key=lambda c: os.path.basename(os.path.dirname(c)), reverse=True)
def named_capture(name):   # (a capture named by its folder, in whichever folder has it)
    for d in CAPTURE_DIRS:
        c = os.path.join(d, name, 'capture.txt')
        if os.path.exists(c): return c
    return os.path.join(CAPTURE_DIRS[0] if CAPTURE_DIRS else '', name, 'capture.txt')
# the replay tool: MMN_REPLAY (a copy beside another Direct3D 8, tools\wrappers.py), else dll\replay.exe
REPLAY = os.environ.get('MMN_REPLAY') or os.path.join(DLLDIR, 'replay.exe')
OUT = tempfile.mkdtemp(prefix='mmn_layout_')
# the map placed by ximap, away from the canvas's edges (canvas texels), as the addon does
PLACE = ['x=400', 'y=150', 'size=107', 'pad=8', 'forcemap']
LABEL = 'label=Firesday_12:34_(K-7),2'
fails = 0
WHICH = None                                   # (the replays' d3d8.dll, said once)

def newest_dll():
    def ver(p): return tuple(int(x) for x in re.search(r'(\d+)\.(\d+)\.(\d+)\.dll$', p).groups())
    return max(glob.glob(os.path.join(DLLDIR, 'ximap-*.dll')), key=ver)

def run(dll, cap, opts, name='x'):
    bmp = os.path.join(OUT, name + '.bmp')
    r = subprocess.run([REPLAY, cap, bmp, dll] + opts, capture_output=True, text=True, timeout=120, cwd=os.path.dirname(REPLAY))
    global WHICH
    w = re.search(r'(?m)^d3d8: .*$', r.stdout)   # (the Direct3D 8 the replays run on, said once)
    if w and not WHICH: WHICH = w.group(0); print(WHICH)
    m = re.search(r'LAYOUT window (\S+) (\S+) (\S+) (\S+) map (\S+) (\S+) (\S+) buttons (\S+) (\S+) (\S+) (\S+) shown (\d+) windows (\S+)', r.stdout)
    c = re.search(r'canvas (\d+)x(\d+)', r.stdout)
    if not m or not c: return None
    v = [float(x) for x in m.groups()]
    return {'win': v[0:4], 'map': v[4:7], 'btn': v[7:11], 'shown': int(v[11]), 'windows': v[12],
            'canvas': (int(c.group(1)), int(c.group(2))), 'bmp': bmp, 'compass': 'the line under the compass: ""' not in r.stdout}

def pixel(L, x, y):
    """the saved BMP's pixel at canvas texel (x, y), as (b, g, r)"""
    with open(L['bmp'], 'rb') as f: d = f.read()
    off, w, h, bpp = struct.unpack_from('<I', d, 10)[0], *struct.unpack_from('<iiH', d, 18)[0:2], struct.unpack_from('<H', d, 28)[0]
    sx, sy = int(x * w / L['canvas'][0]), int(y * abs(h) / L['canvas'][1])
    row = (w * bpp // 8 + 3) & ~3
    yy = abs(h) - 1 - sy if h > 0 else sy
    p = off + yy * row + sx * bpp // 8
    return tuple(d[p:p + 3])

def check(what, ok, detail=''):
    global fails
    if not ok: fails += 1
    print(('ok   ' if ok else 'FAIL ') + what + ('' if ok else '  (' + detail + ')'))

def near(a, b, t=0.6): return abs(a - b) <= t

def find_capture(dll):
    for d in all_captures():
        L = run(dll, d, PLACE)                   # (the map shown, and the compass with its line: as in play)
        if L and L['windows'] > 0 and L['compass']: return d
    return None

def main():
    dll = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else newest_dll()
    cap = sys.argv[2] if len(sys.argv) > 2 else find_capture(dll)
    if not cap: print('no capture with the map in it: skipped'); return 0
    print('dll', os.path.basename(dll), 'capture', cap)

    base = run(dll, cap, PLACE + [LABEL], 'base')
    check('the window is drawn around the map', base and base['windows'] > 0)
    if not base: return 1
    X0, Y0, X1, Y1 = base['win']; mx, my, ms = base['map']
    check('the map is where it was put', near(mx, 400, 1) and near(my, 150, 1) and near(ms, 107, 0.5), str(base['map']))
    check('padding left, top, right: the window padding', near(mx - X0, 8, 1) and near(my - Y0, 8, 1) and near(X1 - (mx + ms), 8, 1), str(base['win']))
    check('the buttons below the map, at the right', base['btn'][1] > my + ms and near(X1 - base['btn'][2], 8, 1.5), str(base['btn']))
    plain = run(dll, cap, PLACE + ['nolabel'])
    check('below the buttons\' row (no line): the window padding', plain and near(plain['win'][3] - plain['btn'][3], 8, 0.6), plain and '%.2f' % (plain['win'][3] - plain['btn'][3]))

    for pad in (2, 20):
        L = run(dll, cap, [o if not o.startswith('pad=') else 'pad=%d' % pad for o in PLACE] + ['nolabel'])
        check('pad %d: around the map and below the bottom row' % pad, L and near(L['map'][0] - L['win'][0], pad, 1) and near(L['win'][3] - L['btn'][3], max(pad, 2), 1),
              L and str(L['win']) + ' ' + str(L['btn']))

    L = run(dll, cap, PLACE + [LABEL, 'nobuttons'])
    check('no buttons: none shown, the window no taller', L and L['shown'] == 0 and L['win'][3] <= Y1, L and str(L['win']))


    L0 = run(dll, cap, PLACE + ['nolabel'])
    check('no line, no name: the window shorter than with the line beside the buttons or the same', L0 and L0['win'][3] <= Y1 + 0.01, L0 and str(L0['win']))

    named = run(dll, cap, PLACE + [LABEL, 'track=0.1,0.1', 'name=Goblin_Smithy'])
    check('a tracked name: a row more', named and named['win'][3] > Y1 + 5, named and str(named['win']))
    # (a short line: a long one is made to fit the window's width, whatever the size asked for)
    small, mid, big = (run(dll, cap, PLACE + ['label=12:34,2', 'track=0.1,0.1', 'name=Goblin', 'text=%g' % k]) for k in (0.5, 1, 1.5))
    check('text size: smaller text, a shorter window; larger, a taller one', small and mid and big and small['win'][3] < mid['win'][3] < big['win'][3],
          small and mid and big and '%.1f %.1f %.1f' % (small['win'][3], mid['win'][3], big['win'][3]))
    check('text size: the map and the window\'s width as they were', small and big and small['map'] == mid['map'] == big['map'] and small['win'][2] == big['win'][2])
    long_big = run(dll, cap, PLACE + [LABEL, 'text=2'])
    check('text size: a long line still inside the window', long_big and long_big['win'][2] == X1, long_big and str(long_big['win']))

    z = run(dll, cap, PLACE + [LABEL, 'zone=Port_Bastok'])
    check('the zone\'s name: a row above the map, the map and the bottom as they were', z and z['win'][1] < Y0 - 10 and z['map'] == base['map'] and z['win'][3] == Y1,
          z and str(z['win']))
    LONG = 'zone=Ru\'Lude_Gardens_of_the_Long_Name_Test'
    zc, zw = run(dll, cap, PLACE + ['label=12:34,2', LONG]), run(dll, cap, PLACE + ['label=12:34,2', LONG, 'zonewrap'])
    check('a long zone name wrapped: more lines, the window taller at the top, the map as it was', zc and zw and zw['win'][1] < zc['win'][1] - 8 and zw['map'] == zc['map'],
          zc and zw and '%s %s' % (zc['win'], zw['win']))
    zs, zsw = run(dll, cap, PLACE + ['label=12:34,2', 'zone=Port_Bastok']), run(dll, cap, PLACE + ['label=12:34,2', 'zone=Port_Bastok', 'zonewrap'])
    check('a short zone name, wrapping on: one line as before', zs and zsw and zs['win'] == zsw['win'])
    one = run(dll, cap, PLACE + ['label=12:34,2', 'zone=Aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa', 'zonewrap'])
    check('one word too long, wrapping on: cut, one line', one and zs and one['win'] == zs['win'])
    for pad, zpad in ((8, None), (16, None), (8, 20)):   # (the zone's padding, or the window's, above its name and below it)
        zz = run(dll, cap, [o if not o.startswith('pad=') else 'pad=%d' % pad for o in PLACE] + ['label=12:34,2', 'zone=Port_Bastok'] + (['zonepad=%d' % zpad] if zpad else []))
        zp = zpad or pad
        th = zz and (zz['map'][1] - zz['win'][1]) - 2 * zp    # (what is left for the text: its 11 texels at the text's size)
        check('pad %d, zone pad %s: the zone\'s name as far from the window\'s top as from the map' % (pad, zpad), zz and 8 <= th <= 16, zz and '%s %.1f' % (zz['win'], th))

    wide = run(dll, cap, [o if not o.startswith('size=') else 'size=160' for o in PLACE] + ['height=90'], 'wide')
    r = subprocess.run([REPLAY, cap, os.path.join(OUT, 'w2.bmp'), dll] + [o if not o.startswith('size=') else 'size=160' for o in PLACE] + ['height=90'],
                       capture_output=True, text=True, timeout=120, cwd=os.path.dirname(REPLAY))
    mh = re.search(r'mapheight (\S+)', r.stdout)
    check('a rectangle (160 x 90): the map that wide and tall, the window around it', wide and mh and near(wide['map'][2], 160, 0.5) and near(float(mh.group(1)), 90, 0.5)
          and near(wide['win'][2] - wide['win'][0], 160 + 16, 1.5), wide and '%s %s' % (wide['win'], mh and mh.group(1)))
    below = (400 + 80, 150 + 90 + 4)             # (just below the map's bottom edge, where a square's map would be)
    check('a rectangle: no map below its height', wide and pixel(wide, *below) != pixel(run(dll, cap, [o if not o.startswith('size=') else 'size=160' for o in PLACE], 'wsq'), *below))

    pd = run(dll, cap, PLACE + ['nolabel', 'pads=2,4,20,12,0'])
    check('each side\'s padding: left 2, top 4, right 20, under the map 0, below the buttons 12',
          pd and near(pd['map'][0] - pd['win'][0], 2, 1) and near(pd['map'][1] - pd['win'][1], 4, 1) and near(pd['win'][2] - (pd['map'][0] + pd['map'][2]), 20, 1)
          and near(pd['btn'][1] - (pd['map'][1] + pd['map'][2]), 0, 1) and near(pd['win'][3] - pd['btn'][3], 12, 1), pd and '%s %s' % (pd['win'], pd['btn']))

    sq = run(dll, cap, PLACE + ['radius=0'], 'square')
    rd = run(dll, cap, PLACE + ['radius=53.5'], 'round')
    corner, middle = (mx + 2, my + 2), (mx + ms / 2, my + ms / 2)
    check('corner radius at half the size: the map\'s corner is cut (round)', sq and rd and pixel(sq, *corner) != pixel(rd, *corner),
          sq and rd and '%s %s' % (pixel(sq, *corner), pixel(rd, *corner)))
    check('corner radius: the map\'s middle is the same', sq and rd and pixel(sq, *middle) == pixel(rd, *middle))
    check('round: the window still square, with its buttons', rd and rd['win'] == sq['win'] and rd['shown'] == 1)

    nf = run(dll, cap, PLACE + [LABEL, 'frame=0'], 'noframe')
    check('window opacity 0: no window pieces drawn, the map and buttons still placed', nf and nf['windows'] == 0 and nf['shown'] == 1 and nf['map'] == base['map'])
    edge = (X0 + 3, Y1 - 3)
    check('window opacity 0: the window\'s corner is the game behind it', nf and pixel(nf, *edge) != pixel(run(dll, cap, PLACE + [LABEL], 'base2'), *edge))

    # the game's Window Effect: the window grows from its middle, empty, and its contents show once it is open
    mid = (mx + ms / 2, my + ms / 2); wc = (X0 + 3, Y0 + 3)
    full = run(dll, cap, PLACE + [LABEL], 'full')
    e12 = run(dll, cap, PLACE + [LABEL, 'effect=12,1'], 'e12')
    e25 = run(dll, cap, PLACE + [LABEL, 'effect=25,1'], 'e25')
    c20, o20 = run(dll, cap, PLACE + [LABEL, 'effect=20,0'], 'c20'), run(dll, cap, PLACE + [LABEL, 'effect=20,1'], 'o20')
    check('Window Effect, opening: no buttons and no map in it yet', e12 and e12['shown'] == 0 and pixel(e12, *mid) != pixel(full, *mid))
    check('Window Effect, opening: not yet out to its corners', e12 and pixel(e12, *wc) == pixel(nf, *wc), e12 and '%s %s' % (pixel(e12, *wc), pixel(nf, *wc)))
    check('Window Effect, open: as without it', e25 and e25['shown'] == 1 and pixel(e25, *mid) == pixel(full, *mid) and pixel(e25, *wc) == pixel(full, *wc))
    check('Window Effect, closing: fainter than opening at the same step', c20 and o20 and pixel(c20, *mid) != pixel(o20, *mid))

    r12, r25 = run(dll, cap, ['replace', 'effect=12,1'], 'r12'), run(dll, cap, ['replace', 'effect=25,1'], 'r25')
    rmid = r25 and (r25['map'][0] + r25['map'][2] / 2, r25['map'][1] + r25['map'][2] / 2)
    check('Window Effect replacing the compass: opening in its place, empty', r12 and r25 and r12['shown'] == 0 and r25['shown'] == 1 and pixel(r12, *rmid) != pixel(r25, *rmid))

    # hdui's shared state (hdui 0.12.3): when live and timing the Window Effect, its length and pace are used
    def effect(opts):
        r = subprocess.run([REPLAY, cap, os.path.join(OUT, 'e.bmp'), dll] + opts, capture_output=True, text=True, timeout=120, cwd=os.path.dirname(REPLAY))
        m = re.search(r'EFFECT n (\S+) timed (\S+) hdui (\S+) rate (\S+)', r.stdout)
        return m and [float(x) for x in m.groups()]
    e0, e50, e2 = effect([]), effect(['hduistate=50,4']), effect(['hduistate=50,2'])
    check('hdui\'s shared state: none, the game\'s 25 steps a frame', e0 == [25, 0, -1, 240], str(e0))
    check('hdui\'s shared state: live and timing, its length at 240 steps a second', e50 == [50, 1, 2, 240], str(e50))
    check('hdui\'s shared state: its steps a tick followed', e2 and e2[3] == 120, str(e2))
    eg = effect(['hduistate=50,0'])
    check('hdui\'s shared state: live but not timing it, the game\'s pace (a step a frame) over its length', eg == [50, 0, 1, 240], str(eg))

    rp0 = run(dll, cap, ['replace'])
    rp = run(dll, cap, PLACE + [LABEL, 'replace', 'compass=1840,600'])
    check('replacing the compass: docked at the left margin (15.5)', rp and near(rp['win'][0], 15.5, 0.01), rp and str(rp['win']))
    check('replacing the compass: the same size as placed by hand', rp and near(rp['win'][2] - rp['win'][0], X1 - X0, 0.01) and near(rp['win'][3] - rp['win'][1], Y1 - Y0, 0.01))

    # with hdui installed, before ximap (as loaded in order) and after it (hdui reloaded): its larger canvas
    # scales the game's draws before they reach ximap, and its text replaces the game's
    hd, H = [], ''
    for d in CAPTURE_DIRS:   # (xihdui's DLL (xihdui-*.dll), else hdui's older one; their .bin files keep hdui's names)
        H = os.path.dirname(d)
        hd = sorted(glob.glob(os.path.join(H, 'xihdui-*.dll')) + glob.glob(os.path.join(H, 'hdui-*.dll')), key=lambda p: tuple(int(x) for x in re.findall(r'\d+', os.path.basename(p))))
        if hd: break
    if hd:
        HD = 'hdui=%s,%s,%s,%s' % (hd[-1], os.path.join(H, 'hdui_sheet.bin'), os.path.join(H, 'hdui_glyphs.bin'), os.path.join(H, 'hdui_textures.bin'))
        for opts, what in (([HD], 'hdui loaded first'), ([HD, 'hduiafter'], 'hdui loaded after'), ([HD, 'hduiafter', 'restack'], 'hdui loaded after, ximap back above it')):
            L = run(dll, cap, ['replace'] + opts)
            check('replacing the compass, %s: docked where it is without hdui' % what, L and L['win'] == rp0['win'], L and str(L['win']) + ' ' + str(rp0['win']))
        r = subprocess.run([REPLAY, cap, os.path.join(OUT, 'h.bmp'), dll, 'replace', HD, 'hduiafter', 'restack'], capture_output=True, text=True, timeout=180, cwd=os.path.dirname(REPLAY))
        check('hdui loaded after, ximap back above it: the line under the compass read', 'the line under the compass: ""' not in r.stdout)

    # replacing the compass, the compass not drawn (a menu over it): the small map gone with it, the big map still shown
    nc = named_capture('20261025_212403')
    if os.path.exists(nc):
        A = run(dll, nc, ['replace', 'bigview=320,90,380,1,0.9'], 'nobig')
        B = run(dll, nc, ['replace'], 'nobig0')
        check('replacing the compass, no compass drawn: the big map shown all the same (its band at its left edge)',
              A and B and A['shown'] == 0 and pixel(A, 316, 280) != pixel(B, 316, 280), A and B and str((pixel(A, 316, 280), pixel(B, 316, 280))))

    # just after a zone change, replacing the compass: the zoning's hide must let the dial through (it ends the zoning),
    # else the compass was never seen and the window not drawn till the hide's minute ran out (0.19.11 to 0.21.4)
    zc = named_capture('20261026_105201')
    if os.path.exists(zc):
        r = subprocess.run([REPLAY, zc, os.path.join(OUT, 'z.bmp'), dll, 'replace', 'zoning=87.5,343.86'], capture_output=True, text=True, timeout=180, cwd=os.path.dirname(REPLAY))
        check("just after a zone change: the dial seen, the window drawn in the compass's place", 'shown 1 windows 2' in r.stdout, r.stdout[-200:])

    # zoning in, the compass last seen where the chat log stands now (the game slides it up at zone-in): the zoning's
    # hide leaves the chat log whole, its trim and its rows' first letters (0.19.11 to 0.25.1 hid them till the zone loaded)
    kc = named_capture('20261029_095037')
    if os.path.exists(kc):
        A = run(dll, kc, ['replace'], 'chat0')
        B = run(dll, kc, ['replace', 'zoning=87.5,540'], 'chat1')
        diff = sum(1 for x in range(16, 400, 3) for y in range(492, 556, 2) if pixel(A, x, y) != pixel(B, x, y)) if A and B else -1
        check('zoning in, the compass last seen inside the chat log: the chat log drawn whole', diff == 0, 'pixels changed: %d' % diff)

    # the big map opening: the plugin takes its new zoom frames after it is told; the small map's zoom held till then
    r = subprocess.run([REPLAY, cap, os.path.join(OUT, 'z.bmp'), dll, 'zoomlag'], capture_output=True, text=True, timeout=180, cwd=os.path.dirname(REPLAY))
    check('zoom told, not yet taken: the small map unchanged (no flicker), then both as asked once taken',
          'ZOOMLAG closed 1.000; told, not taken 1.000 2.000 / 1.000 2.000; taken 0.500 1.000' in r.stdout, r.stdout[-200:])

    # reloads with another hook over ours: none of ours left in the draw path once that hook is gone; while it stays,
    # one hop each (a jump to the next), and the map still drawn through them
    for opt, want in (('churn=30', (6, 0)), ('churnstay=20', (26, 20)), ('churnproto=20', (6, 0))):
        r = subprocess.run([REPLAY, cap, os.path.join(OUT, 'c.bmp'), dll, opt], capture_output=True, text=True, timeout=180, cwd=os.path.dirname(REPLAY))
        m = re.search(r'install failed (\d+), ours in the chains (\d+), of them hops (\d+)', r.stdout)
        check('%s: every install worked, %d of ours in the chains, %d of them hops; the map drawn' % (opt, want[0], want[1]),
              m and int(m.group(1)) == 0 and (int(m.group(2)), int(m.group(3))) == want and 'shown 1' in r.stdout, m and m.group(0))
        if opt.startswith('churnproto'):         # (the shared protocol: hooks under ours leave through our exports too)
            check('churnproto: the 20 hooks under ours left through our xi_chain exports, ours the only one left', "spliced out: 20, hooks answering in DrawPrimitiveUP's chain: 1" in r.stdout)

    # every capture with the map and the compass: replacing it, the window drawn in its place (its run of draws can be
    # broken by another draw between the dial's quads, which once left the window hidden)
    if len(sys.argv) <= 2:
        n = 0
        for d in all_captures()[:30]:
            L0 = run(dll, d, [])                     # (the plugin's map in it, drawn where the plugin has it)
            if not L0 or not L0['compass'] or L0['windows'] == 0: continue
            L = run(dll, d, ['replace'])
            n += 1
            check('replacing the compass, %s: the window drawn, docked' % os.path.basename(os.path.dirname(d)),
                  L['windows'] > 0 and near(L['win'][0], 15.5, 0.01), str(L['win']))

    print('all passed' if fails == 0 else '%d failed' % fails)
    return 1 if fails else 0

if __name__ == '__main__':
    try:
        r = main()
    finally:
        shutil.rmtree(OUT, ignore_errors=True)   # (its renders: some 24 MB each, a run's worth was left behind every time)
    sys.exit(r)
