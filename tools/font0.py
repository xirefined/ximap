"""Writes dll/font0.h: the game's menu font (font 0, the one its interface text is in), each printable character's
rectangle on the font sheet (texels of its 256x256 sheet) and its advance.
Only numbers (no pictures), read from xihdui's /xh fontdump of the game's font tables (fontdump.txt).
usage: font0.py <fontdump.txt>"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'dll', 'font0.h')

def main():
    glyphs, font = {}, None
    for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
        m = re.match(r'font (\d+) ', line)
        if m: font = int(m.group(1)); continue
        if font != 0: continue
        m = re.match(r'\s+c ([0-9a-f]+) shape \S+ box (-?\d+) (-?\d+) (-?\d+) (-?\d+) parts \d+ \| part \S+ skip \d+ tex "font    font    " uv ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+) offs (-?\d+) (-?\d+)', line)
        if not m: continue
        c = int(m.group(1), 16)
        if 0x20 <= c <= 0x7e:
            x0, x1, y0, y1 = (int(m.group(i)) for i in range(2, 6))
            u0, v0, u1, v1 = (round(float(m.group(i)) * 256) for i in range(6, 10))
            glyphs[c] = (u0, v0, u1, v1, int(m.group(11)), x0, y0)
    missing = [chr(c) for c in range(0x20, 0x7f) if c not in glyphs]
    if missing: print('missing:', ''.join(missing))
    lines = ['/* The game\'s menu font (font 0), its printable characters from \' \' to \'~\': each one\'s rectangle on the font sheet',
             ' * (u0, v0, u1, v1: texels of the 256x256 sheet; drawn a unit a texel, or half that from the sheet\'s lower half,',
             ' * its finer letters and digits), its advance (the next character starts that less a unit further on, as',
             ' * measured from the game\'s own text), and where it is drawn from the pen (dx, dy: a letter kept cropped on the',
             ' * sheet, as u, w and x, starts lower). Numbers only, from the game\'s font tables (tools/font0.py, from xihdui\'s',
             ' * fontdump). */',
             'static const struct { unsigned char u0, v0, u1, v1, adv; signed char dx, dy; } FONT0[95] = {']
    for c in range(0x20, 0x7f):
        g = glyphs.get(c, glyphs.get(0x20))
        lines.append('    { %3d, %3d, %3d, %3d, %2d, %d, %d },   /* %s */' % (*g, repr(chr(c)) if c != 0x2a else "'*'"))
    lines.append('};')
    open(OUT, 'w', newline='\n').write('\n'.join(lines) + '\n')
    print('%d characters' % len(glyphs))

if __name__ == '__main__':
    main()
