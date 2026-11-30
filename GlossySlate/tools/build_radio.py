"""Parts of Rockbox Radio (plugin rockbox_radio.rock, DESIGN.md 5.15):

    python3 tools/build_radio.py              # GS_MODE=dark: the dark theme

tools/radio/*.bmp are the parts of the designer's boards "Radio" (32 bit
with alpha, made by the design's own tools; the same for light and dark).
The plugin draws them itself while it is open; it looks for them in
.rockbox/wps/<status bar skin>/radio/. This script writes them there for
the theme of GS_MODE:

  tuner.bmp     320 x 218, opaque, drawn at 0, 22 (below the status bar):
                the blue field of the lock screen (the same bands, dithered
                exactly like the skin's %dr) with the dial box (dial.bmp)
                and its reflection at 14, 30
  needle.bmp    the needle with the reflection of its stroke, 32 bit with
                alpha; drawn at x - 4, 74 for the frequency's place x
  lamp_*.bmp    the lamp before the status word (8 x 8, alpha)
  value_left.bmp, value_right.bmp
                arrows beside a value that left/right change (alpha)
  tile_*.bmp    the tiles of the sidebar, 78 x 113, opaque: the theme's own
                tile with its reflection on the sidebar (tileframe.bmp) and
                the motif on it: a glyph of the tile font in the symbol
                colour, as the skin draws it, a new motif of the boards
                (motif_*.bmp: stations and decades), or the red dot of the
                recording screen (Tune In Live)

Everything opaque is dithered to RGB565 at its place on the screen, the
alpha parts as build_tempo.py does (the bitmap loader would round every
channel by itself). The progress and volume bars use the theme's fill and
cap at 14, 200. radio/track.bmp gets the WPS track's colour and the WPS
fill's smooth round shape, without the white shadow below it; the sidebar
of the lists is the theme's sidebar.bmp, which
the skin puts in the backdrop for the radio's lists (%cs = 23). Run after
build_assets.py (tileframe.bmp, sidebar.bmp, cache/field_bands.json) and
build_fonts.py / build_tile_glyphs.py (the tile font). Pure Python.
"""
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_quickmenu as QM  # noqa: E402  (_dither_rows, _write, BAYER)
import build_tempo as TP  # noqa: E402  (read_rows, write_parts)
import design as D  # noqa: E402
from tools import raster as R  # noqa: E402
from tools.fntread import load  # noqa: E402

SRC = D.src('radio')
OUT = 'radio'                     # below .rockbox/wps/<theme>/
GS = os.path.dirname(HERE)
TILE_FONT = os.path.join(GS, '.rockbox', 'fonts', '113-GlossySlate-Tiles.fnt')

TUNER_Y = 22                      # the tuner lies below the status bar
DIAL_AT = (14, 30)                # dial box (292 x 88) and its reflection (18)
TILE_AT = (201, 79)               # tile of the sidebar, as in the skin

# alpha parts: name -> place on the screen (anchor of the dither)
ALPHA_PARTS = {
    'needle': (27, 74),
    'lamp_on_air': (242, 45), 'lamp_busy': (251, 45), 'lamp_standby': (228, 45), 'lamp_pause': (243, 45),
    'value_left': (218, 206), 'value_right': (257, 206),
}

# tiles of the sidebar: file -> glyph of the tile font, or a motif of the boards
TILES = [
    ('tile_station_0', 'motif_station_0'),   # Random FM, needle at 87.9 MHz
    ('tile_station_1', 'motif_station_1'),   # Custom Era FM, 93.5 MHz
    ('tile_station_2', 'motif_station_2'),   # 90s & 00s FM, 99.9 MHz
    ('tile_era_0', 'motif_era_0'), ('tile_era_1', 'motif_era_1'), ('tile_era_2', 'motif_era_2'),
    ('tile_era_3', 'motif_era_3'), ('tile_era_4', 'motif_era_4'),   # 1970s ... 2010s
    ('tile_settings', 'gear'),               # entry "Settings" of the stations
    ('tile_surprise', 'resume'),             # Autostart
    ('tile_delay', 'timer'),                 # earliest / latest start
    ('tile_seek', 'rec_dot'),                # Tune In Live: the red recording dot (rec_dot())
    ('tile_remember', 'bookmark'),           # Keep Station
    ('tile_cycle', 'notes_arrow'),           # All Tracks First: three notes under an arc arrow
    ('tile_artists', 'shuffle'),             # separate the same artist: on
    ('tile_artists_off', 'shuffleOff'),      # off: the arrows straight, as Shuffle in the settings
]


def glyph_codes():
    """code point of each tile glyph (canvas glyphs, then the delivered ones)"""
    from build_tile_glyphs import TILE_GLYPHS
    fm = json.load(open(os.path.join(HERE, 'cache', 'fontmap.json')))['tiles']
    return dict(fm, **TILE_GLYPHS)


def rgb(c):
    c = c.lstrip('#')
    return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))


def q565(r, g, b):
    """8 bit -> nearest RGB565 value, written back as 8 bit the loader keeps"""
    n = (round(r * 31 / 255), round(g * 63 / 255), round(b * 31 / 255))
    return ((n[0] << 3) | (n[0] >> 2), (n[1] << 2) | (n[1] >> 4), (n[2] << 3) | (n[2] >> 2))


def field_rows():
    """the lock screen's field, rows 0-239: the bands of the skin's %dr,
    dithered as draw_gradient_dithered() in skin_render.c does"""
    bayer = [[8, 136, 40, 168], [200, 72, 232, 104], [56, 184, 24, 152], [248, 120, 216, 88]]
    bands = json.load(open(os.path.join(D.CACHE, 'field_bands.json')))
    rows = []
    for y0, h, c0, c1 in bands:
        s, e = rgb(c0), rgb(c1)
        for i in range(h):
            y = y0 + i
            num, den = 2 * i + 1, 2 * h
            v = [((s[k] * den + (e[k] - s[k]) * num) * m * 256) // (255 * den) for k, m in ((0, 31), (1, 63), (2, 31))]
            row = []
            for x in range(320):
                t = bayer[y & 3][x & 3]
                r5, g6, b5 = (min((v[0] + t) >> 8, 31), min((v[1] + t) >> 8, 63), min((v[2] + t) >> 8, 31))
                row.append(((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2)))
            rows.append(row)
    assert len(rows) == 240, len(rows)
    return rows


def dither_px(c, x, y):
    """one 8 bit pixel -> RGB565 with the 4 x 4 dither of build_quickmenu.py"""
    t = (QM.BAYER[y & 3][x & 3] + 0.5) / 16.0
    out = []
    for v, bits in zip(c, (5, 6, 5)):
        m = (1 << bits) - 1
        n = min(m, int(v * m / 255.0 + t))
        out.append((n << (8 - bits)) | (n >> (2 * bits - 8)))
    return tuple(out)


def read24(path):
    """24 bit BMP -> rows of (r, g, b), top first"""
    d = open(path, 'rb').read()
    off = struct.unpack_from('<I', d, 10)[0]
    w, h = struct.unpack_from('<ii', d, 18)
    assert struct.unpack_from('<H', d, 28)[0] == 24, path
    stride = (w * 3 + 3) & ~3
    rows = []
    for y in range(abs(h)):
        r0 = off + ((abs(h) - 1 - y) if h > 0 else y) * stride
        rows.append([(d[r0 + 3 * x + 2], d[r0 + 3 * x + 1], d[r0 + 3 * x]) for x in range(w)])
    return rows


def read32(name):
    """32 bit source of tools/radio -> (width, rows of (r, g, b, a))"""
    w, rows = TP.read_rows(name, SRC)
    return w, [[(r[4 * x + 2], r[4 * x + 1], r[4 * x], r[4 * x + 3]) for x in range(w)] for r in rows]


def write24(name, rows):
    w, h = len(rows[0]), len(rows)
    stride = (w * 3 + 3) & ~3
    data = bytearray()
    for row in reversed(rows):
        line = bytearray()
        for r, g, b in row:
            line += bytes((b, g, r))
        data += line + b'\0' * (stride - len(line))
    hdr = struct.pack('<2sIHHI', b'BM', 54 + len(data), 0, 0, 54)
    info = struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(data), 2835, 2835, 0, 0)
    path = os.path.join(QM.OUT, OUT, name + '.bmp')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'wb').write(hdr + info + data)


def over(dst, src, x0, y0):
    """src (rows of RGBA) over dst (rows of RGB) at x0, y0; the blended
    pixels stay in float until finish() quantises them"""
    for y, row in enumerate(src):
        for x, (r, g, b, a) in enumerate(row):
            if a == 0:
                continue
            br, bg, bb = dst[y0 + y][x0 + x]
            f = a / 255.0
            c = (br + (r - br) * f, bg + (g - bg) * f, bb + (b - bb) * f)
            dst[y0 + y][x0 + x] = c


def finish(rows, sx, sy, how):
    """quantise the blended (float) pixels to RGB565: 'dither' at their place
    on the screen (sx, sy: screen position of rows[0][0]), or 'round'"""
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if isinstance(c[0], float):
                row[x] = dither_px(c, sx + x, sy + y) if how == 'dither' else q565(*c)
    return rows


def tuner():
    field = field_rows()[TUNER_Y:]
    w, dial = read32('dial')
    over(field, dial, DIAL_AT[0], DIAL_AT[1] - TUNER_Y)
    write24('tuner', finish(field, 0, TUNER_Y, 'dither'))


def rec_dot(r=22, rim=1.5):
    """the red dot of the recording screen (rec_dot.bmp, D.REC_DOT_*) at the
    size of a tile symbol, centred on the 78 x 78 tile, with a reflection like
    the glyphs of the tile font: row y is mirrored to 155 - y and fades from
    0.48 at row 89 to nothing at row 113 (measured on their reflections)"""
    c = R.Canvas(78, 78)
    c.paint(R.coverage(78, 78, R.circle(39, 39, r)), R.hexc(D.REC_DOT_RIM))
    ri = r - rim
    c.paint(R.coverage(78, 78, R.circle(39, 39, ri)),
            R.vgrad([(t, R.hexc(h)) for t, h in D.REC_DOT_FILL], 39 - ri, 39 + ri))
    rows = []
    for y in range(113):
        k = 1.0 if y < 78 else max(0.0, 0.478 - 0.0196 * (y - 89))
        sy = y if y < 78 else 155 - y
        row = []
        for x in range(78):
            p = c.rgba(x, sy) if sy < 78 else (0, 0, 0, 0)
            row.append((p[0], p[1], p[2], p[3] * 255 * k))
        rows.append(row)
    return rows


def tiles():
    frame = read24(os.path.join(D.WPS_DIR, 'tileframe.bmp'))
    assert len(frame) == 113 and len(frame[0]) == 78
    font = load(TILE_FONT)
    codes = glyph_codes()
    sym = rgb(D.SYMBOL)
    for name, motif in TILES:
        rows = [list(r) for r in frame]
        if motif.startswith('motif_'):
            w, src = read32(motif)
            over(rows, [r[:78] for r in src], 0, 0)
        elif motif == 'rec_dot':
            over(rows, rec_dot(), 0, 0)
        else:
            i = codes[motif] - font['first']
            gw, o, gh = font['wids'][i], font['offs'][i], font['h']
            assert (gw, gh) == (78, 113), (motif, gw, gh)
            src = []
            for y in range(gh):
                line = []
                for x in range(gw):
                    n = y * gw + x
                    b = font['bits'][o + n // 2]
                    v = (b >> 4) if (n & 1) else (b & 15)
                    line.append(sym + ((15 - v) * 17,))
                src.append(line)
            over(rows, src, 0, 0)
        write24(name, finish(rows, TILE_AT[0], TILE_AT[1], 'round'))


def bar_track():
    """The WPS track fitted to the radio's dark field, with its original
    rounded coverage from the WPS fill instead of hard-cut corner pixels."""
    w, track = TP.read_rows('wps_track', D.WPS_DIR)
    left_w, left = TP.read_rows('wps_fill_l', D.WPS_DIR)
    right_w, right = TP.read_rows('wps_fill_r', D.WPS_DIR)
    assert (w, len(track), left_w, right_w) == (292, 10, 5, 287)
    rows = []
    for y in range(9):
        row = bytearray(track[y])
        shape = left[y] + right[y]
        for x in range(w):
            a = x * 4 + 3
            row[a] = (row[a] * shape[a] + 127) // 255
        rows.append(row)
    data = b''.join(reversed(rows))
    hdr = struct.pack('<2sIHHI', b'BM', 54 + len(data), 0, 0, 54)
    info = struct.pack('<IiiHHIIiiII', 40, w, len(rows), 1, 32, 0,
                       len(data), 2835, 2835, 0, 0)
    path = os.path.join(QM.OUT, OUT, 'track.bmp')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'wb').write(hdr + info + data)


def main():
    tuner()
    tiles()
    bar_track()
    TP.write_parts(SRC, OUT, ALPHA_PARTS)
    print('radio: tuner, %d tiles -> %s' % (len(TILES), os.path.join(QM.OUT, OUT)))


if __name__ == '__main__':
    main()
