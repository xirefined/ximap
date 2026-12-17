"""The DLL's window, laid out and drawn: in-game captures (xihdui's /xh capture, with the Minimap plugin's map in
them) played through dll\\replay.exe with different options, and what it reports (the window's place, the map's,
the buttons') and draws (pixels of the saved BMP) checked. Run: python tests\\test_layout.py [dll] [capture.txt]
(defaults: the newest dll\\ximap-*.dll, and the newest capture in Ashita's xihdui captures with the map).
The captures' folder: XM_CAPTURES, else XM_ASHITA's addons\\xihdui\\captures (the environment, or local.env beside
README.md; not committed).
The checks are in groups that need nothing of each other, run at once (their replays are processes of their own, each
writing its own files), and printed in their order: the same replays and lines as one after another (XM_JOBS: how
many at once, 8 if not set; 1, one after another)."""
import glob, itertools, os, re, shutil, struct, subprocess, sys, tempfile, threading, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
DLLDIR = os.path.join(os.path.dirname(HERE), 'dll')
def local_env():
    """local.env's XM_ settings (KEY=value lines) into the environment, where it has none of its own"""
    p = os.path.join(os.path.dirname(HERE), 'local.env')
    if os.path.exists(p):
        for line in open(p, encoding='utf-8'):
            k, _, v = line.strip().partition('=')
            if k.startswith('XM_') and v and not os.environ.get(k): os.environ[k] = v.strip()
local_env()
def capture_dirs():   # (xihdui's captures, and xihdui's from before it was renamed: both, the newest first)
    if os.environ.get('XM_CAPTURES'): return [os.environ['XM_CAPTURES']]
    if not os.environ.get('XM_ASHITA'): return []
    return [d for d in (os.path.join(os.environ['XM_ASHITA'], 'addons', n, 'captures') for n in ('xihdui',)) if os.path.isdir(d)]
CAPTURE_DIRS = capture_dirs()
def all_captures():   # (every capture, the newest first: their folders are named by date and time)
    caps = [c for d in CAPTURE_DIRS for c in glob.glob(os.path.join(d, '*', 'capture.txt'))]
    return sorted(caps, key=lambda c: os.path.basename(os.path.dirname(c)), reverse=True)
def named_capture(name):   # (a capture named by its folder, in whichever folder has it)
    for d in CAPTURE_DIRS:
        c = os.path.join(d, name, 'capture.txt')
        if os.path.exists(c): return c
    return os.path.join(CAPTURE_DIRS[0] if CAPTURE_DIRS else '', name, 'capture.txt')
# the replay tool: XM_REPLAY (a copy beside another Direct3D 8, tools\wrappers.py), else dll\replay.exe
REPLAY = os.environ.get('XM_REPLAY') or os.path.join(DLLDIR, 'replay.exe')
OUT = tempfile.mkdtemp(prefix='xm_layout_')
def clear_old():   # (a killed run can't delete its folder: the ones a day old go at the next start, a run still going keeps its own)
    for d in glob.glob(os.path.join(glob.escape(tempfile.gettempdir()), 'xm_layout_*')):
        try: old = time.time() - os.path.getmtime(d) > 24 * 3600
        except OSError: continue
        if old and os.path.isdir(d): shutil.rmtree(d, ignore_errors=True)
# the map placed by ximap, away from the canvas's edges (canvas texels), as the addon does
PLACE = ['x=400', 'y=150', 'size=107', 'pad=8', 'forcemap']
LABEL = 'label=Firesday_12:34_(K-7),2'
fails = 0
WHICH = None                                   # (the replays' d3d8.dll, said once)
JOBS = max(1, int(os.environ.get('XM_JOBS') or 8))
LOCK = threading.Lock()
SEQ = itertools.count()
OUTPUT = threading.local()                     # (a group's lines, kept till its turn to be printed)

def newest_dll():   # (Ashita's: ximap-<x.y.z>.dll or a build's ximap-<x.y.z.n>.dll; Windower's, -windower.dll, and any other name passed over)
    def ver(p):
        m = re.search(r'ximap-(\d+(?:\.\d+){2,})\.dll$', p)
        return m and tuple(int(x) for x in m.group(1).split('.'))
    got = [p for p in glob.glob(os.path.join(DLLDIR, 'ximap-*.dll')) if ver(p)]
    return max(got, key=ver) if got else None

def say(line):
    lines = getattr(OUTPUT, 'lines', None)
    if lines is None: print(line)
    else: lines.append(line)

def out_file(name):                            # (a file of the replay's own: no two share one)
    with LOCK: n = next(SEQ)
    return os.path.join(OUT, '%s_%d.bmp' % (name, n))

def replay(args, timeout=120):
    """replay.exe with these arguments after the capture (capture, bmp, dll, options...): its output; its BMP removed"""
    bmp = out_file('r')
    r = subprocess.run([REPLAY, args[0], bmp] + args[1:], capture_output=True, text=True, timeout=timeout, cwd=os.path.dirname(REPLAY))
    if os.path.exists(bmp): os.remove(bmp)
    return r.stdout

def run(dll, cap, opts, name=None):
    """a replay's layout; its BMP kept (for pixel) only when it is named"""
    bmp = out_file(name or 'x')
    r = subprocess.run([REPLAY, cap, bmp, dll] + opts, capture_output=True, text=True, timeout=120, cwd=os.path.dirname(REPLAY))
    if not name and os.path.exists(bmp): os.remove(bmp)   # (some 24 MB each: only those looked at are kept)
    global WHICH
    w = re.search(r'(?m)^d3d8: .*$', r.stdout)   # (the Direct3D 8 the replays run on, said once)
    with LOCK:
        if w and not WHICH: WHICH = w.group(0); print(WHICH)
    m = re.search(r'LAYOUT window (\S+) (\S+) (\S+) (\S+) map (\S+) (\S+) (\S+) buttons (\S+) (\S+) (\S+) (\S+) shown (\d+) windows (\S+)', r.stdout)
    c = re.search(r'canvas (\d+)x(\d+)', r.stdout)
    if not m or not c: return None
    v = [float(x) for x in m.groups()]
    return {'win': v[0:4], 'map': v[4:7], 'btn': v[7:11], 'shown': int(v[11]), 'windows': v[12],
            'canvas': (int(c.group(1)), int(c.group(2))), 'bmp': bmp, 'compass': 'the line under the compass: ""' not in r.stdout,
            'out': r.stdout}

def groups(fns):
    """the groups run at once, each one's lines printed in turn, in their order"""
    def one(fn):
        OUTPUT.lines = []
        try: fn()
        except Exception as e: check('%s: no exception' % fn.__name__, False, repr(e))
        lines, OUTPUT.lines = OUTPUT.lines, None
        return lines
    with ThreadPoolExecutor(max_workers=JOBS) as ex:
        for lines in ex.map(one, fns):
            for line in lines: print(line)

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
    if not ok:
        with LOCK: fails += 1
    say(('ok   ' if ok else 'FAIL ') + what + ('' if ok else '  (' + str(detail) + ')'))

def near(a, b, t=0.6): return abs(a - b) <= t

def find_capture(dll):
    caps = all_captures()
    with ThreadPoolExecutor(max_workers=JOBS) as ex:   # (JOBS at a time, the newest first: the first that has it)
        for i in range(0, len(caps), JOBS):
            batch = caps[i:i + JOBS]
            for d, L in zip(batch, ex.map(lambda d: run(dll, d, PLACE), batch)):   # (the map shown, and the compass with its line: as in play)
                if L and L['windows'] > 0 and L['compass']: return d
    return None

# --only <group>[,<group>...]: those groups alone (their function's names: point_red, hd_art_gate, ...), as xihdui's
# install runs point_red against a new pack; skipped (0, said why) where there is no DLL, capture or xihdui to try
ONLY = None
if '--only' in sys.argv:
    i = sys.argv.index('--only')
    if i + 1 >= len(sys.argv): print('usage: test_layout.py [dll [capture]] --only <group>[,<group>...]'); sys.exit(2)
    ONLY = set(sys.argv[i + 1].split(',')); del sys.argv[i:i + 2]

def main():
    dll = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else newest_dll()
    if not dll:
        print('no DLL built (dll\\ximap-<version>.dll): build first' + (': skipped' if ONLY else ''))
        return 0 if ONLY else 1
    cap = sys.argv[2] if len(sys.argv) > 2 else find_capture(dll)
    if not cap: print('no capture with the map in it: skipped'); return 0
    print('dll', os.path.basename(dll), 'capture', cap)

    # (what the groups below share, first: the window as placed, without its frame, and replacing the compass)
    with ThreadPoolExecutor(max_workers=3) as ex:
        base, nf, rp0 = ex.map(lambda a: run(dll, cap, *a), ((PLACE + [LABEL], 'base'), (PLACE + [LABEL, 'frame=0'], 'noframe'), (['replace'],)))
    check('the window is drawn around the map', base and base['windows'] > 0)
    if not base: return 1
    X0, Y0, X1, Y1 = base['win']; mx, my, ms = base['map']
    check('the map is where it was put', near(mx, 400, 1) and near(my, 150, 1) and near(ms, 107, 0.5), str(base['map']))
    # (the top: room for the compass's N under the title (its letters 7 below the window's top, the N's upper half 8 and a
    # texel above the map): 16, more than the padding)
    check('padding left, top, right: the window padding (the top: room for the compass\'s N under the title)', near(mx - X0, 8, 1) and near(my - Y0, 16, 1) and near(X1 - (mx + ms), 8, 1), str(base['win']))
    check('the buttons below the map, at the right', base['btn'][1] > my + ms and near(X1 - base['btn'][2], 8, 1.5), str(base['btn']))

    def title_room():
        nl = run(dll, cap, PLACE + [LABEL, 'letters=0,1'])
        check('no compass letters: the top the padding (8)', nl and near(nl['map'][1] - nl['win'][1], 8, 1), nl and str(nl['win']))
        big = run(dll, cap, PLACE + [LABEL, 'letters=1,2'])
        check('the letters twice the size: room for them (7 + 17)', big and near(big['map'][1] - big['win'][1], 24, 1), big and str(big['win']))
        nt = run(dll, cap, PLACE + [LABEL, 'title=-'])
        check('no title: the top the padding', nt and near(nt['map'][1] - nt['win'][1], 8, 1), nt and str(nt['win']))
        nw = run(dll, cap, [o if not o.startswith('pad=') else 'pad=20' for o in PLACE] + [LABEL])
        check('padding 20: enough room already, the top the padding', nw and near(nw['map'][1] - nw['win'][1], 20, 1), nw and str(nw['win']))

    def plain():
        plain = run(dll, cap, PLACE + ['nolabel'])
        check('below the buttons\' row (no line): the window padding', plain and near(plain['win'][3] - plain['btn'][3], 8, 0.6), plain and '%.2f' % (plain['win'][3] - plain['btn'][3]))

    def pads():
        for pad in (2, 20):
            L = run(dll, cap, [o if not o.startswith('pad=') else 'pad=%d' % pad for o in PLACE] + ['nolabel'])
            check('pad %d: around the map and below the bottom row' % pad, L and near(L['map'][0] - L['win'][0], pad, 1) and near(L['win'][3] - L['btn'][3], max(pad, 2), 1),
                  L and str(L['win']) + ' ' + str(L['btn']))

    def nobuttons():
        L = run(dll, cap, PLACE + [LABEL, 'nobuttons'])
        check('no buttons: none shown, the window no taller', L and L['shown'] == 0 and L['win'][3] <= Y1, L and str(L['win']))

    def noline():
        L0 = run(dll, cap, PLACE + ['nolabel'])
        check('no line, no name: the window shorter than with the line beside the buttons or the same', L0 and L0['win'][3] <= Y1 + 0.01, L0 and str(L0['win']))

    def text():
        named = run(dll, cap, PLACE + [LABEL, 'track=0.1,0.1', 'name=Goblin_Smithy'])
        check('a tracked name: a row more', named and named['win'][3] > Y1 + 5, named and str(named['win']))
        # (a short line: a long one is made to fit the window's width, whatever the size asked for)
        small, mid, big = (run(dll, cap, PLACE + ['label=12:34,2', 'track=0.1,0.1', 'name=Goblin', 'text=%g' % k]) for k in (0.5, 1, 1.5))
        check('text size: smaller text, a shorter window; larger, a taller one', small and mid and big and small['win'][3] < mid['win'][3] < big['win'][3],
              small and mid and big and '%.1f %.1f %.1f' % (small['win'][3], mid['win'][3], big['win'][3]))
        check('text size: the map and the window\'s width as they were', small and big and small['map'] == mid['map'] == big['map'] and small['win'][2] == big['win'][2])
        long_big = run(dll, cap, PLACE + [LABEL, 'text=2'])
        check('text size: a long line still inside the window', long_big and long_big['win'][2] == X1, long_big and str(long_big['win']))

    def zone():
        z = run(dll, cap, PLACE + [LABEL, 'zone=Port_Bastok'])
        check('the zone\'s name: a row above the map, the map and the bottom as they were', z and z['win'][1] < my - 18 and z['map'] == base['map'] and z['win'][3] == Y1,
              z and str(z['win']))
        LONG = 'zone=Ru\'Lude_Gardens_of_the_Long_Name_Test'
        zc, zw = run(dll, cap, PLACE + ['label=12:34,2', LONG]), run(dll, cap, PLACE + ['label=12:34,2', LONG, 'zonewrap'])
        check('a long zone name wrapped: more lines, the window taller at the top, the map as it was', zc and zw and zw['win'][1] < zc['win'][1] - 8 and zw['map'] == zc['map'],
              zc and zw and '%s %s' % (zc['win'], zw['win']))
        zs, zsw = run(dll, cap, PLACE + ['label=12:34,2', 'zone=Port_Bastok']), run(dll, cap, PLACE + ['label=12:34,2', 'zone=Port_Bastok', 'zonewrap'])
        check('a short zone name, wrapping on: one line as before', zs and zsw and zs['win'] == zsw['win'])
        one = run(dll, cap, PLACE + ['label=12:34,2', 'zone=Aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa', 'zonewrap'])
        check('one word too long, wrapping on: cut, one line', one and zs and one['win'] == zs['win'])

    def zone_pads():
        for pad, zpad in ((8, None), (16, None), (8, 20)):   # (the zone's padding, or the window's, above its name and below it)
            zz = run(dll, cap, [o if not o.startswith('pad=') else 'pad=%d' % pad for o in PLACE] + ['label=12:34,2', 'zone=Port_Bastok'] + (['zonepad=%d' % zpad] if zpad else []))
            zp = zpad or pad
            th = zz and (zz['map'][1] - zz['win'][1]) - 2 * zp    # (what is left for the text: its 11 texels at the text's size)
            check('pad %d, zone pad %s: the zone\'s name as far from the window\'s top as from the map' % (pad, zpad), zz and 8 <= th <= 16, zz and '%s %.1f' % (zz['win'], th))

    def rectangle():
        wide = run(dll, cap, [o if not o.startswith('size=') else 'size=160' for o in PLACE] + ['height=90'], 'wide')
        mh = wide and re.search(r'mapheight (\S+)', wide['out'])
        check('a rectangle (160 x 90): the map that wide and tall, the window around it', wide and mh and near(wide['map'][2], 160, 0.5) and near(float(mh.group(1)), 90, 0.5)
              and near(wide['win'][2] - wide['win'][0], 160 + 16, 1.5), wide and '%s %s' % (wide['win'], mh and mh.group(1)))
        below = (400 + 80, 150 + 90 + 4)             # (just below the map's bottom edge, where a square's map would be)
        check('a rectangle: no map below its height', wide and pixel(wide, *below) != pixel(run(dll, cap, [o if not o.startswith('size=') else 'size=160' for o in PLACE], 'wsq'), *below))

    def side_pads():
        pd = run(dll, cap, PLACE + ['nolabel', 'pads=2,4,20,12,0', 'letters=0,1'])   # (no letters: the top its own padding)
        check('each side\'s padding: left 2, top 4, right 20, under the map 0, below the buttons 12',
              pd and near(pd['map'][0] - pd['win'][0], 2, 1) and near(pd['map'][1] - pd['win'][1], 4, 1) and near(pd['win'][2] - (pd['map'][0] + pd['map'][2]), 20, 1)
              and near(pd['btn'][1] - (pd['map'][1] + pd['map'][2]), 0, 1) and near(pd['win'][3] - pd['btn'][3], 12, 1), pd and '%s %s' % (pd['win'], pd['btn']))

    def corners():
        sq = run(dll, cap, PLACE + ['radius=0'], 'square')
        rd = run(dll, cap, PLACE + ['radius=53.5'], 'round')
        corner, middle = (mx + 2, my + 2), (mx + ms / 2, my + ms / 2)
        check('corner radius at half the size: the map\'s corner is cut (round)', sq and rd and pixel(sq, *corner) != pixel(rd, *corner),
              sq and rd and '%s %s' % (pixel(sq, *corner), pixel(rd, *corner)))
        check('corner radius: the map\'s middle is the same', sq and rd and pixel(sq, *middle) == pixel(rd, *middle))
        check('round: the window still square, with its buttons', rd and rd['win'] == sq['win'] and rd['shown'] == 1)

    def frame():
        check('window opacity 0: no window pieces drawn, the map and buttons still placed', nf and nf['windows'] == 0 and nf['shown'] == 1 and nf['map'] == base['map'])
        edge = (X0 + 3, Y1 - 3)
        check('window opacity 0: the window\'s corner is the game behind it', nf and pixel(nf, *edge) != pixel(run(dll, cap, PLACE + [LABEL], 'base2'), *edge))

    def window_effect():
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

    def effect_replace():
        r12, r25 = run(dll, cap, ['replace', 'effect=12,1'], 'r12'), run(dll, cap, ['replace', 'effect=25,1'], 'r25')
        rmid = r25 and (r25['map'][0] + r25['map'][2] / 2, r25['map'][1] + r25['map'][2] / 2)
        check('Window Effect replacing the compass: opening in its place, empty', r12 and r25 and r12['shown'] == 0 and r25['shown'] == 1 and pixel(r12, *rmid) != pixel(r25, *rmid))

    def xh_state():
        # xihdui's shared state (xihdui 0.12.3): when live and timing the Window Effect, its length and pace are used
        def effect(opts):
            m = re.search(r'EFFECT n (\S+) timed (\S+) xihdui (\S+) rate (\S+)', replay([cap, dll] + opts))
            return m and [float(x) for x in m.groups()]
        e0, e50, e2 = effect([]), effect(['xihduistate=50,4']), effect(['xihduistate=50,2'])
        check('xihdui\'s shared state: none, the game\'s 25 steps a frame', e0 == [25, 0, -1, 240], str(e0))
        check('xihdui\'s shared state: live and timing, its length at 240 steps a second', e50 == [50, 1, 2, 240], str(e50))
        check('xihdui\'s shared state: its steps a tick followed', e2 and e2[3] == 120, str(e2))
        eg = effect(['xihduistate=50,0'])
        check('xihdui\'s shared state: live but not timing it, the game\'s pace (a step a frame) over its length', eg == [50, 0, 1, 240], str(eg))
        ev = effect(['xihduistate=8000,0'])
        check('a length of fine steps not timed by xihdui (VanaCore times it): 320 a tick, as long as the game\'s (0.42 s)', ev and ev[0] == 8000 and ev[1] == 1 and ev[3] == 19200, str(ev))
        ex = effect(['xihduistate=8000,320'])
        check('xihdui\'s fine steps: its whole length, at its pace', ex and ex[0] == 8000 and ex[3] == 19200, str(ex))

    def texture_reads():
        # the game's textures ximap knows are read again a few at a time, not all every 9 to 15 frames (15000 looks, 0.31.0):
        # each read is a lock, a wait under VanaCore with its renderer on a thread of its own
        base_o = ['x=400', 'y=150', 'size=107', 'pad=8', 'replace']
        def reads(o):
            out = replay([cap, dll] + base_o + o, 300)
            m = re.search(r'READS (\d+) most (\d+) passes (\d+)', out); l = re.search(r'LAYOUT (.*) windows', out)
            return (tuple(int(x) for x in m.groups()) if m else None), l and l.group(1)
        r, _ = reads(['bench=60', 'texclock=17'])
        check('the textures known, 57 frames, a second: none read again', r and r[0] == 0, str(r))
        r, good = reads(['bench=83', 'texclock=250'])
        check('... over 20 seconds: read again, one a frame at most, two a second', r and 3 <= r[0] <= 42 and r[1] <= 1, str(r))
        _, bad = reads(['bench=8', 'texclock=17', 'texwrong=4'])
        # (the type changed at pass 4, its texture there only from pass 6: what was read in between is wrong)
        _, quick = reads(['bench=16', 'texclock=50', 'texagain=4', 'texwrong=6'])
        check('... the window type changed: what is there by then known in a quarter of a second', quick == good, str((quick, good)))
        _, healed = reads(['bench=83', 'texclock=250', 'texwrong=4'])
        check('... others at their addresses: the compass not known at first, then found again', bad != good and healed == good, str((bad, healed, good)))

    def scene_target():
        # a background resolution below the screen's (1024x1024 on 1920x1080, the interface 960x540, snowing: a capture from
        # VanaCore), the scene's target no canvas: the window went into it, stretched, and was gone while it snowed
        c = named_capture('background_1024')
        if not os.path.exists(c): say('skipped: no capture background_1024 (a background resolution below the screen\'s)'); return
        L = run(dll, c, ['screen=1920x1080', 'at=3', 'x=300', 'y=150', 'size=107', 'pad=8', 'empty=10,30,-90'], 'scene')
        check('a background smaller than the screen: the canvas the interface\'s target (960x540), the window and its map in it',
              L and L['canvas'] == (960, 540) and L['windows'] > 0 and is_paper(pixel(L, 300 + 107 * 0.3, 150 + 107 * 0.3)), L and str((L['canvas'], L['windows'])))

    def replace():
        rp = run(dll, cap, PLACE + [LABEL, 'replace', 'compass=1840,600'])
        check('replacing the compass: docked at the left margin (15.5)', rp and near(rp['win'][0], 15.5, 0.01), rp and str(rp['win']))
        check('replacing the compass: the same size as placed by hand', rp and near(rp['win'][2] - rp['win'][0], X1 - X0, 0.01) and near(rp['win'][3] - rp['win'][1], Y1 - Y0, 0.01))

    # with xihdui installed, before ximap (as loaded in order) and after it (xihdui reloaded): its larger canvas
    # scales the game's draws before they reach ximap, and its text replaces the game's
    hd, H = [], ''
    for d in CAPTURE_DIRS:   # (xihdui's newest DLL beside its captures, and its .bin files)
        H = os.path.dirname(d)
        hd = sorted(glob.glob(os.path.join(H, 'xihdui-*.dll')), key=lambda p: tuple(int(x) for x in re.findall(r'\d+', os.path.basename(p))))
        if hd: break
    HD = hd and 'xihdui=%s,%s,%s,%s' % (hd[-1], os.path.join(H, 'xh_sheet.bin'), os.path.join(H, 'xh_glyphs.bin'), os.path.join(H, 'xh_textures.bin'))
    def with_xihdui(opts, what):
        def g():
            L = run(dll, cap, ['replace'] + opts)
            check('replacing the compass, %s: docked where it is without xihdui' % what, L and L['win'] == rp0['win'], L and str(L['win']) + ' ' + str(rp0['win']))
        return g
    def xh_first():
        out = replay([cap, dll, 'replace', HD, 'xihduiafter'], 180)
        check('xihdui (0.16.8 on) loaded after: under ximap at once, the line under the compass read', 'the line under the compass: ""' not in out)
    def border_even():
        # with xihdui the border is as thick on every side, at a scale that is not whole (0.27.7: the sharp map stood part
        # of a pixel left and up of the canvas: 3 solid pixels at the left and top, 5 at the right, 4 at the bottom)
        for o in (['x=40', 'y=60', 'size=150', 'bw=1'], ['x=37', 'y=71', 'size=137', 'bw=1'], ['x=44', 'y=63', 'size=101', 'bw=2'], ['x=41', 'y=63', 'size=125', 'bw=0.5']):
            L = run(dll, cap, o + ['radius=2', 'border=ffff00ff', 'empty=10,30,-90', 'xihduistate=50,4', HD], 'border')
            if not L: check('the border with xihdui, %s: drawn' % ' '.join(o), False); continue
            (X, Y, S), kx = L['map'], 1 / 32.0
            def thick(at):                       # (the border across one side: the magenta of what is there, a 32nd of a texel at a time)
                return sum(max(0, min(1, (q[0] + q[2] - 2 * q[1]) / 510.0)) for q in (pixel(L, *at(i * kx)) for i in range(-160, 161))) * kx
            a, b = X + S * 0.2, Y + S * 0.4
            t = [thick(lambda d: (X + d, b)), thick(lambda d: (X + S + d, b)), thick(lambda d: (a, Y + d)), thick(lambda d: (a, Y + S + d))]
            check('the border with xihdui, %s: as thick left, right, top, bottom' % ' '.join(o), min(t) > 0.2 and max(t) - min(t) < 0.22, str(t))

    def point_red():
        # my point's arrowhead red with xihdui's pack, whichever way the pack holds it: in the tracking arrow's sheet, or
        # (xihdui's Wide Scan frames made for their blue tint) in the extra that follows it, the point's own picture. Read
        # from the primary when the pack has the extra, it came out a pale wash. XM_HDPACK: another pack to try (a work copy's)
        pack = os.environ.get('XM_HDPACK') or os.path.join(H, 'xh_textures.bin')
        if not os.path.exists(pack): say('skipped: no xihdui pack at %s' % pack); return
        L = run(dll, cap, ['x=400', 'y=150', 'size=95', 'pad=8', 'frame=0', 'zone=Test', 'empty=0,0,0', 'hdpack=' + pack, 'xihduistate=50,4,1'], 'point')
        if not L: check('my point with xihdui\'s pack: drawn', False); return
        X, Y, S = L['map']; cx, cy = X + S / 2, Y + S / 2
        best = max((pixel(L, cx + 4 + i * 0.25, cy + j * 0.25) for i in range(24) for j in range(-6, 7)), key=lambda q: q[2] - q[1])
        m = re.search(r'HDREAD ([0-9a-f]+)', L['out']); extra = bool(m and int(m.group(1), 16) >> 30 & 1)
        check('my point\'s arrowhead red with xihdui\'s pack (%s)' % ('its own picture, the extra' if extra else 'the sheet\'s cell'),
              best[2] - best[1] > 80, 'reddest (b, g, r) %s' % (best,))

    def hd_art_gate():
        # xihdui's pictures are its art: drawn only while xihdui is live with its HD art on (its state's hdart, at 52; an
        # older xihdui's block, without it, by live alone). Off, or no xihdui at all, the game's own: as with no pack
        pack = os.environ.get('XM_HDPACK') or os.path.join(H, 'xh_textures.bin')
        if not os.path.exists(pack): say('skipped: no xihdui pack at %s' % pack); return
        o = ['x=400', 'y=150', 'size=95', 'pad=8', 'frame=0', 'zone=Test', 'empty=0,0,0']
        # (each against the same without the pack: a live xihdui changes more of the window than its pictures)
        cases = (('none', []), ('live', ['xihduistate=50,4,0']), ('off', ['hdpack=' + pack, 'xihduistate=50,4,0']),
                 ('gone', ['hdpack=' + pack]), ('on', ['hdpack=' + pack, 'xihduistate=50,4,1']), ('old', ['hdpack=' + pack, 'xihduistate=50,4']))
        with ThreadPoolExecutor(max_workers=len(cases)) as ex:
            runs = dict(zip([n for n, _ in cases], ex.map(lambda c: run(dll, cap, o + c[1], 'gate_' + c[0]), cases)))
        if not all(runs.values()): check('xihdui\'s art switched: drawn', False, [n for n, v in runs.items() if not v]); return
        X, Y, S = runs['none']['map']
        pts = [(X + S / 2 + i * 0.5, Y + S / 2 + j * 0.5) for i in range(-14, 15) for j in range(-14, 15)]   # (my ball and arrow)
        px = {n: [pixel(L, *p) for p in pts] for n, L in runs.items()}
        check("xihdui's HD art off: the game's own pictures, as with no pack", px['off'] == px['live'])
        check("no xihdui running: the game's own pictures, though its pack is there", px['gone'] == px['none'])
        check("xihdui's HD art on: its pictures", px['on'] != px['none'])
        check("an older xihdui (no hdart in its state), live: its pictures", px['old'] == px['on'])

    def vignette_xihdui():
        # with xihdui and the window see-through, the vignette darkens the map only (0.31.0: xihdui took its square's top 12
        # texels higher, a dark band between the zone's name and the map): the replay with it against the one without, from
        # a texel above the map up
        V0, V1 = (run(dll, cap, ['x=400', 'y=150', 'size=95', 'pad=8', 'frame=0', 'zone=Southern_San_dOria', 'vignette=' + v, HD], 'vig' + v)
                  for v in ('0', '0.35'))
        if not (V0 and V1): check('the vignette with xihdui: drawn', False); return
        X, Y, S = V1['map']
        diff = [sum(abs(a - b) for a, b in zip(pixel(V0, X + S * i / 16, Y - 1.5 - j), pixel(V1, X + S * i / 16, Y - 1.5 - j)))
                for i in range(1, 16) for j in range(0, 12)]
        inside = sum(abs(a - b) for a, b in zip(pixel(V0, X + S / 2, Y + 1), pixel(V1, X + S / 2, Y + 1)))
        check('the vignette with xihdui, the window see-through: the map darker at its edge, nothing above it', inside > 20 and max(diff) <= 6,
              str((inside, max(diff))))

    def xh_line():
        out = replay([cap, dll, 'replace', HD, 'xihduiafter', 'restack'], 180)
        check('xihdui loaded after, ximap back above it: the line under the compass read', 'the line under the compass: ""' not in out)

    def empty():
        # no map from the plugin (with its "hide unknown maps", a zone whose map you have not found): the window as it
        # was, an empty map in it (the paper's colour), and replacing the compass, still in its place (0.25 hid them)
        E = run(dll, cap, PLACE + [LABEL, 'empty=10,30,-90'], 'empty')
        check('no map from the plugin: the window and the map\'s place as with it', E and E['win'] == base['win'] and E['map'] == base['map'] and E['windows'] > 0,
              E and str((E['win'], E['map'])))
        paper = [pixel(E, mx + ms * a, my + ms * b) for a, b in ((0.3, 0.3), (0.62, 0.71), (0.8, 0.2))] if E else []
        check('... an empty map in it: the paper\'s colour', any(abs(p[2] - 240) < 14 and abs(p[1] - 219) < 14 and abs(p[0] - 166) < 14 for p in paper), str(paper))
        # (a dot, outlined: round, in its own shape, as the plugin's (0.26.1 drew the outline a black square); this
        # monster 10, 10 yalms from me: half a square up and right of the middle, its quad 4.15 texels each way; 100 yalms across the map at zoom 1, as the plugin)
        D = run(dll, cap, PLACE + ['empty=10,30,-90', 'edot=20,40,0', 'marks=3,1,1', 'orbs=ff0000,00ff00,0000ff'], 'emptydot')
        dc, dm = D and pixel(D, mx + ms / 2 + 10.68 + 3.7, my + ms / 2 - 10.68 - 3.7), D and pixel(D, mx + ms / 2 + 10.68, my + ms / 2 - 10.68)
        check('... its dots round, outline and all (paper at the corner of a dot\'s square, the dot in its middle)',
              dc and dm and dc[2] > 200 and dc[1] > 180 and dm[2] - dm[1] > 40, str((dc, dm)))
        # (an NPC under a home point's crystal (the home point is one): its dot not drawn, the icon is its (0.26.13); an
        # NPC beside it drawn. The crystal half a square above me: the dot's place, a little left of the crystal's middle)
        P0, P1 = (run(dll, cap, PLACE + ['empty=10,30,-90', 'orbs=ff0000,00ff00,0000ff'] + o, n) for o, n in
                  ((['point=0,-0.5,0'], 'pt0'), (['point=0,-0.5,0', 'edot=10,40,1'], 'pt1')))
        sp = (mx + ms / 2 - 2.0, my + ms / 2 - 8.9)
        check('... an NPC\'s dot under a home point\'s crystal: not drawn (as without the NPC)', P0 and P1 and pixel(P0, *sp) == pixel(P1, *sp),
              P0 and P1 and str((pixel(P0, *sp), pixel(P1, *sp))))
        B = run(dll, cap, PLACE + ['empty=10,30,-90', 'bigview=320,90,380,1,1'], 'emptybig')
        bp, bq = (B and pixel(B, 330, 280)), (B and E and (pixel(B, 316, 280), pixel(E, 316, 280)))
        check('... the big map shown (paper in it), without the grid\'s band round its edge (outside it, as without it)',
              bp and abs(bp[2] - 240) < 16 and abs(bp[1] - 219) < 16 and abs(bp[0] - 166) < 16 and bq[0] == bq[1], str((bp, bq)))
        # (its size as the addon always sends it: the empty map has no plugin's map to take one from)
        R0, R = (run(dll, cap, ['replace', 'x=400', 'y=150', 'size=107'] + o) for o in ([], ['empty=10,30,-90']))
        check('... replacing the compass: the window still in the compass\'s place', R and R0 and R['win'] == R0['win'] and R['windows'] > 0, R and R0 and str((R['win'], R0['win'])))
        # (a game's window over a corner of its place (the KO's "Return to Home Point?"): the window not shown, and the map
        # not either (0.26.16 hid the window and left the map, drawn at the plugin's opacity))
        if R0:
            x1, y1 = R0['win'][2], R0['win'][3]
            cov = 'cover=%g,%g,%g,%g' % (x1 - 30, y1 - 30, x1 + 120, y1 + 60)
            mid = ((R0['win'][0] + x1) / 2, (R0['win'][1] + y1) / 2)
            U, C = (run(dll, cap, ['replace', 'x=400', 'y=150', 'size=107', 'empty=10,30,-90'] + o, n) for o, n in (([], 'uncov'), ([cov], 'cov')))
            check('a game\'s window over a corner of its place, replacing the compass: the map hidden with the window (paper, then not)',
                  U and C and is_paper(pixel(U, *mid), 30) and not is_paper(pixel(C, *mid), 30), U and C and str((pixel(U, *mid), pixel(C, *mid))))

    EMPTY = 'empty=10,30,-90'
    def is_paper(p, t=16): return p and abs(p[2] - 240) < t and abs(p[1] - 219) < t and abs(p[0] - 166) < t

    def empty_effect():
        # the empty map with the game's Window Effect: as the plugin's map (the window grows, empty, then the map in it),
        # and so replacing the compass, opening in the compass's place
        mid = (mx + ms * 0.3, my + ms * 0.3)
        e12, e25 = (run(dll, cap, PLACE + [LABEL, EMPTY, 'effect=%d,1' % n], 'ee%d' % n) for n in (12, 25))
        check('empty map, Window Effect opening: no buttons and no map yet; open: buttons, the map\'s paper',
              e12 and e25 and e12['shown'] == 0 and e25['shown'] == 1 and not is_paper(pixel(e12, *mid)) and is_paper(pixel(e25, *mid)),
              e12 and e25 and str((pixel(e12, *mid), pixel(e25, *mid))))
        RP = ['replace', 'x=400', 'y=150', 'size=107', EMPTY]
        r12, r25 = (run(dll, cap, RP + ['effect=%d,1' % n], 'er%d' % n) for n in (12, 25))
        rmid = r25 and (r25['map'][0] + r25['map'][2] * 0.3, r25['map'][1] + r25['map'][2] * 0.3)
        check('empty map, Window Effect replacing the compass: opening in its place, empty, then the map',
              r12 and r25 and r12['shown'] == 0 and r25['shown'] == 1 and is_paper(pixel(r25, *rmid)) and not is_paper(pixel(r12, *rmid)),
              r12 and r25 and str((r12['shown'], r25['shown'], pixel(r12, *rmid), pixel(r25, *rmid))))

    def empty_xihdui():
        # the empty map with xihdui (its canvas 4 times the game's, its pixels not the screen's: where the edge and corner
        # bugs came from): placed as without it, the paper inside, and no dark line just inside its edge (the window's
        # background left over the sharp map); rounded corners too
        E = run(dll, cap, PLACE + [EMPTY], 'eh0')
        for opts, what in (([], 'square'), (['radius=12'], 'rounded')):
            H = run(dll, cap, PLACE + [HD, EMPTY] + opts, 'eh')
            if not (H and E): check('empty map with xihdui (%s): drawn' % what, False); continue
            Hc = dict(H, canvas=E['canvas'])           # (its places in the game's canvas texels, as without xihdui)
            inside = [pixel(Hc, x, y) for x, y in ((mx + 0.6, my + ms * 0.43), (mx + ms - 0.6, my + ms * 0.57),
                                                  (mx + ms * 0.43, my + 0.6), (mx + ms * 0.57, my + ms - 0.6))]
            check('empty map with xihdui (%s): where it is without xihdui, its paper inside' % what,
                  H['win'] == E['win'] and H['map'] == E['map'] and is_paper(pixel(Hc, mx + ms * 0.3, my + ms * 0.3)), str((H['win'], E['win'])))
            # (a grid line may fall at the edge: then it is the line's brown, never the window's dark blue)
            check('empty map with xihdui (%s): no dark line just inside its edge' % what,
                  all(p[2] > 110 and p[2] > p[0] for p in inside), str(inside))

    def empty_reload():
        # the empty map across an unload and load (the DLL kept, its states and texture made again) and a hook churn
        out = replay([cap, dll, 'reload'] + PLACE + [EMPTY], 180)
        check('empty map, ximap unloaded and loaded again: drawn', 'shown 1' in out and re.search(r'windows [1-9]', out), out[-160:])
        out = replay([cap, dll, 'churn=10'] + PLACE + [EMPTY], 180)
        m = re.search(r'install failed (\d+)', out)
        check('empty map, churn=10: every install worked, the map drawn', m and int(m.group(1)) == 0 and 'shown 1' in out, m and m.group(0))

    def onscreen():
        # keeping the compass, a place partly off the interface (one saved at another UI scale: x 870 of 1010, the
        # window some 170 wide): the window moved back inside it, whole, the map with it; one inside left where it is
        for o, what in ((['x=870', 'y=182', 'size=150'], 'off the right edge'), (['x=-40', 'y=-30', 'size=107'], 'off the top left'),
                        (['x=400', 'y=500', 'size=107'], 'off the bottom')):
            L = run(dll, cap, o + ['pad=8', 'forcemap', LABEL, 'zone=Somewhere'])
            cw, ch = L['canvas'] if L else (0, 0)
            check('a place %s: the window inside the interface, the map in it' % what,
                  L and L['windows'] > 0 and L['win'][0] >= 0 and L['win'][1] >= 7 and L['win'][2] <= cw and L['win'][3] <= ch
                  and L['win'][0] < L['map'][0] and L['map'][0] + L['map'][2] < L['win'][2], L and str((L['win'], L['map'], cw, ch)))
        A = run(dll, cap, PLACE)
        check('... a place inside it: where it was set (the map at x 400)', A and abs(A['map'][0] - 400) < 1.01, A and str(A['map']))

    def far_zoom():
        # the big map open and zoomed far out, the small one zoomed in: the plugin at the big map's zoom, the small map
        # showing a ninth of its picture. My arrow was taken for the plugin's frame (larger than half of what the small
        # map shows) and the small map had none (to 0.27.14)
        A = run(dll, cap, PLACE + ['zooms=0.9,0.1,0.1'])
        m = A and re.search(r'MINE (-?\d+)', A['out'])
        check('the small map zoomed in 9 times past the plugin: my arrow still found', m and int(m.group(1)) >= 0, m and m.group(0))

    def nobig():
        # replacing the compass, the compass not drawn (a menu over it): the small map gone with it, the big map still shown
        nc = named_capture('20261025_212403')
        if os.path.exists(nc):
            A = run(dll, nc, ['replace', 'bigview=320,90,380,1,0.9'], 'nobig')
            B = run(dll, nc, ['replace'], 'nobig0')
            check('replacing the compass, no compass drawn: the big map shown all the same (its band at its left edge)',
                  A and B and A['shown'] == 0 and pixel(A, 316, 280) != pixel(B, 316, 280), A and B and str((pixel(A, 316, 280), pixel(B, 316, 280))))

    def zoning():
        # just after a zone change, replacing the compass: the zoning's hide must let the dial through (it ends the zoning),
        # else the compass was never seen and the window not drawn till the hide's minute ran out (0.19.11 to 0.21.4)
        zc = named_capture('20261026_105201')
        if os.path.exists(zc):
            out = replay([zc, dll, 'replace', 'zoning=87.5,343.86'], 180)
            check("just after a zone change: the dial seen, the window drawn in the compass's place", 'shown 1 windows 2' in out, out[-200:])

    def chat():
        # zoning in, the compass last seen where the chat log stands now (the game slides it up at zone-in): the zoning's
        # hide leaves the chat log whole, its trim and its rows' first letters (0.19.11 to 0.25.1 hid them till the zone loaded)
        kc = named_capture('20261029_095037')
        if os.path.exists(kc):
            A = run(dll, kc, ['replace'], 'chat0')
            B = run(dll, kc, ['replace', 'zoning=87.5,540'], 'chat1')
            diff = sum(1 for x in range(16, 400, 3) for y in range(492, 556, 2) if pixel(A, x, y) != pixel(B, x, y)) if A and B else -1
            check('zoning in, the compass last seen inside the chat log: the chat log drawn whole', diff == 0, 'pixels changed: %d' % diff)

    def zoomlag():
        # the big map opening: the plugin takes its new zoom frames after it is told; the small map's zoom held till then
        out = replay([cap, dll, 'zoomlag'], 180)
        check('zoom told, not yet taken: the small map unchanged (no flicker), then both as asked once taken',
              'ZOOMLAG closed 1.000; told, not taken 1.000 2.000 / 1.000 2.000; taken 0.500 1.000' in out, out[-200:])

    # reloads with another hook over ours: none of ours left in the draw path once that hook is gone; while it stays,
    # one hop each (a jump to the next), and the map still drawn through them
    def churn(opt, want):
        def g():
            out = replay([cap, dll, opt], 180)
            m = re.search(r'install failed (\d+), ours in the chains (\d+), of them hops (\d+)', out)
            check('%s: every install worked, %d of ours in the chains, %d of them hops; the map drawn' % (opt, want[0], want[1]),
                  m and int(m.group(1)) == 0 and (int(m.group(2)), int(m.group(3))) == want and 'shown 1' in out, m and m.group(0))
            if opt.startswith('churnproto'):         # (the shared protocol: hooks under ours leave through our exports too)
                check('churnproto: the 20 hooks under ours left through our xi_chain exports, ours the only one left', "spliced out: 20, hooks answering in DrawPrimitiveUP's chain: 1" in out)
        return g

    # every capture with the map and the compass: replacing it, the window drawn in its place (its run of draws can be
    # broken by another draw between the dial's quads, which once left the window hidden)
    def each(d):
        def g():
            L0 = run(dll, d, [])                     # (the plugin's map in it, drawn where the plugin has it)
            if not L0 or not L0['compass'] or L0['windows'] == 0: return
            L = run(dll, d, ['replace'])
            check('replacing the compass, %s: the window drawn, docked' % os.path.basename(os.path.dirname(d)),
                  L['windows'] > 0 and near(L['win'][0], 15.5, 0.01), str(L['win']))
        return g

    todo = ([plain, title_room, pads, nobuttons, noline, text, zone, zone_pads, rectangle, side_pads, corners, frame, window_effect,
             effect_replace, xh_state, scene_target, texture_reads, replace]
            + ([with_xihdui([HD], 'xihdui loaded first'), with_xihdui([HD, 'xihduiafter'], 'xihdui loaded after'),
                with_xihdui([HD, 'xihduiafter', 'restack'], 'xihdui loaded after, ximap back above it'), xh_line, xh_first, empty_xihdui, border_even, vignette_xihdui, point_red, hd_art_gate] if hd else [])
            + [empty, empty_effect, empty_reload, onscreen, far_zoom, nobig, zoning, chat, zoomlag] + [churn(o, w) for o, w in (('churn=30', (6, 0)), ('churnstay=20', (26, 20)), ('churnproto=20', (6, 0)))]
            + ([each(d) for d in all_captures()[:30]] if len(sys.argv) <= 2 and not ONLY else []))
    if ONLY:
        todo = [g for g in todo if g.__name__ in ONLY]
        if not todo: print('none of %s to run here (no xihdui beside the captures, or no such group): skipped' % ','.join(sorted(ONLY))); return 0 if fails == 0 else 1
    groups(todo)

    print('all passed' if fails == 0 else '%d failed' % fails)
    return 1 if fails else 0

if __name__ == '__main__':
    clear_old()
    try:
        r = main()
    finally:
        shutil.rmtree(OUT, ignore_errors=True)   # (its renders: some 24 MB each, a run's worth was left behind every time)
    sys.exit(r)
