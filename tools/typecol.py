"""Writes dll/typecol.h: each window type's vertex colours and blending for every piece of its window, measured from
the game's own windows. Input: recipes learned from captures (window.bin as minimapnative 0.8 wrote it when replaying
a capture, see the README's "Measuring a window type"), one per type: typecol.py <type>=<window.bin> [...]. Types not
given keep what is already in typecol.h (type 1's when not measured). Only numbers are written (no pictures).
The geometry (texture rectangles) and the blending's kind are checked to be what the DLL draws with; a type that
differs is reported, not written."""
import os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'dll', 'typecol.h')
NAMES = ['BG', 'TOP', 'BOT', 'TL', 'TR', 'BL', 'BR', 'SL', 'SR', 'GAP']
# the geometry the DLL draws with (recipe_build): u0 v0 u1 v1 per piece, in 32nds (the background: none)
K = 1 / 32
GEOM = {'TOP': (0, K, None, 6 * K), 'BOT': (0, 26 * K, None, 31 * K), 'TL': (K, K, 25 * K, 25 * K), 'TR': (7 * K, K, 31 * K, 25 * K),
        'BL': (K, 7 * K, 25 * K, 31 * K), 'BR': (7 * K, 7 * K, 31 * K, 31 * K), 'SL': (K, 0, 6 * K, None), 'SR': (26 * K, 0, 31 * K, None),
        'GAP': (0, K, None, 5 * K)}
SRCALPHA, ONE, INVSRCALPHA, ADD, REVSUBTRACT = 5, 2, 6, 1, 3

def read(path):
    b = open(path, 'rb').read(); o = 4
    assert b[:4] == b'MMNR', path
    cols, dsts, bad = [], [], []
    for i in range(10):
        w, h, fmt, rb, rows = struct.unpack_from('<5I', b, o); o += 20
        if w: o += rb * rows
        fl = struct.unpack_from('<8f', b, o); o += 32
        dw = struct.unpack_from('<7I', b, o); o += 28
        cols.append(list(dw[:4])); dsts.append(dw[5])
        g = GEOM.get(NAMES[i])
        if g and any(e is not None and abs(e - f) > 1e-3 for e, f in zip(g, fl[:4])): bad.append(NAMES[i])
        # (blending: by source alpha, added (the title's gap taken away); its destination is the type's own)
        if dw[4] != SRCALPHA or dw[6] != (REVSUBTRACT if NAMES[i] == 'GAP' else ADD) or dw[5] not in (ONE, INVSRCALPHA):
            bad.append(NAMES[i] + ' blending')
    letter, have = struct.unpack_from('<2I', b, o)
    if have != 0x3ff: bad.append('pieces %x' % have)
    return (cols, dsts), letter, bad

def current():
    """the measured types already in typecol.h: {type: ((cols, dsts), letter)}"""
    if not os.path.exists(OUT): return {}
    out = {}
    for line in open(OUT):
        m = re.match(r'\s*/\* type (\d) \*/ (.*)/\* \(measured\) \*/', line)
        if not m: continue
        nums = [int(x, 16) for x in re.findall(r'0x([0-9a-f]+)u', m.group(2))]
        dsts = [int(x) for x in re.search(r'\}, \{ ([\d, ]+) \}, 0x', m.group(2)).group(1).split(', ')]
        out[int(m.group(1))] = (([nums[i * 4:i * 4 + 4] for i in range(10)], dsts), nums[40])
    return out

def main():
    table = current()
    measured = set(table)
    for arg in sys.argv[1:]:
        t, path = arg.split('=', 1); t = int(t)
        rec, letter, bad = read(path)
        if bad: print('type %d: differs from what the DLL draws (%s): not written' % (t, ', '.join(bad))); continue
        table[t] = (rec, letter); measured.add(t)
        print('type %d: measured' % t)
    base = table.get(1)
    if base is None: sys.exit('type 1 must be measured first')
    lines = ['/* Each window type\'s vertex colours and blending: for every piece (background, top, bottom, the four corners, the',
             ' * two sides, the title\'s gap) its top left, top right, bottom left and bottom right colour, then each piece\'s',
             ' * destination blend (2: added, 6: blended over), then the title letters\' colour. Measured from captures of the',
             ' * game\'s own windows; written by tools/typecol.py (a type not yet measured has type 1\'s). */',
             'static const struct { DWORD c[NP][4]; DWORD dst[NP]; DWORD letter; } TYPECOL[DAT_TYPES] = {']
    for t in range(1, 9):
        (cols, dsts), letter = table.get(t, base)
        body = ', '.join('{ %s }' % ', '.join('0x%08xu' % c for c in cs) for cs in cols)
        lines.append('    /* type %d */ { { %s }, { %s }, 0x%08xu },   /* %s */' % (
            t, body, ', '.join(str(d) for d in dsts), letter, '(measured)' if t in measured else 'type 1\'s, not yet measured'))
    lines.append('};')
    open(OUT, 'w', newline='\n').write('\n'.join(lines) + '\n')

if __name__ == '__main__':
    main()
