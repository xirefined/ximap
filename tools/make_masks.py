"""The Minimap plugin themes' own pictures for minimapnative, drawn by code: a mask for each shape (white where the map
shows: a square, or a disc with an anti-aliased edge) and a transparent frame (minimapnative draws the window). The
plugin's arrow and dots are copied from its own theme when the addon installs these (they are not ours to ship).
usage: make_masks.py <out folder>"""
import os, sys
import numpy as np
from PIL import Image

SIZE = 200                     # the stock circle theme's mask size: the plugin's zoom shows the same area

def disc(n, ss=8):
    yy, xx = np.mgrid[0:n * ss, 0:n * ss].astype(np.float32) + 0.5
    r = n * ss / 2
    inside = (np.hypot(xx - r, yy - r) <= r).astype(np.float32)
    return inside.reshape(n, ss, n, ss).mean(axis=(1, 3))

if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    white = np.full((SIZE, SIZE, 3), 255, np.uint8)
    Image.fromarray(np.dstack([white, np.full((SIZE, SIZE), 255, np.uint8)]), 'RGBA').save(os.path.join(out, 'mask_square.png'))
    Image.fromarray(np.dstack([white, (disc(SIZE) * 255).round().astype(np.uint8)]), 'RGBA').save(os.path.join(out, 'mask_circle.png'))
    Image.fromarray(np.zeros((8, 8, 4), np.uint8), 'RGBA').save(os.path.join(out, 'frame.png'))
    print('masks and frame ->', out)
