"""Tile glyph of the night mode (Display > Night Mode, fork), not delivered
by the designer: a filled crescent in the style of tools/sources/tiles
(78 x 113, white with alpha, symbol in rows ~11..65, reflection mirrored at
row 77.5, fading linearly from 141 at row 85 to 3 at row 112, as measured
on the delivered glyphs). Writes sources/tiles/moon.png; then
build_tile_glyphs.py puts it into the tile font (TILE_GLYPHS 'moon').

    python3 build_moon_glyph.py
"""
import os
import numpy as np
from PIL import Image

W, H, SS = 78, 113, 8
CX, CY, R = 39.0, 38.0, 26.5          # outer disc: rows 11.5..64.5
IX, IY, IR = 52.5, 27.0, 21.5         # disc cut out towards the upper right

ys, xs = np.mgrid[0:H * SS, 0:W * SS]
px, py = (xs + .5) / SS, (ys + .5) / SS
inside = ((px - CX) ** 2 + (py - CY) ** 2 <= R * R) & ~((px - IX) ** 2 + (py - IY) ** 2 <= IR * IR)
cov = inside.reshape(H, SS, W, SS).mean(axis=(1, 3))
a = np.round(cov * 255)
a[78:] = 0
for y in range(85, H):
    fade = (3 + (112 - y) * (138 / 27)) / 255
    a[y] = np.round(a[155 - y] * fade)
img = np.zeros((H, W, 4), np.uint8)
img[..., :3] = 255
img[..., 3] = a.clip(0, 255)
Image.fromarray(img, 'RGBA').save(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                            'sources', 'tiles', 'moon.png'))
