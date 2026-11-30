"""Build the theme from the design values, all steps of DESIGN.md 8.4 in order.

    python3 build_all.py            # light theme: glossyslate
    python3 build_all.py dark       # dark theme: glossyslate_dark
    python3 build_all.py both       # light, then dark

Every builder runs with GS_MODE set (design.py). The results of
build_assets.py, build_fonts.py and build_skin.py are copied from out/ into
.rockbox/; the other builders write into .rockbox/ themselves. The dark
theme shares the fonts and the tile glyphs of the light one, so build the
light theme first once (fonts, cache/fontmap.json). In dark mode this also
copies firmware-assets-dark/ (default cover of the album list) and the album
art corners preview with alpha (dark/sources/artprev.bmp, as for the light
theme in sources/). Both themes take their battery from
graphics/battery_sprite.* (a source, never overwritten here).
Previews afterwards: python3 preview.py and python3 preview_radio.py
(GS_MODE=dark: previews-dark/).
"""
import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GS = os.path.dirname(HERE)
OUT = os.path.join(HERE, 'out', 'GlossySlate')
# written by build_assets.py, but only sources of build_bar_ends.py: not part of the theme
NOT_IN_THEME = {'wps_fill.bmp', 'wps_vfill.bmp'}


def run(mode, *args):
    env = dict(os.environ, GS_MODE=mode)
    subprocess.run([sys.executable] + list(args), cwd=HERE, env=env, check=True, stdout=subprocess.DEVNULL)


def copy(src, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(src, dst)


def build(mode):
    dark = mode == 'dark'
    theme = 'glossyslate_dark' if dark else 'glossyslate'
    rb = os.path.join(GS, '.rockbox')
    if dark and not os.path.exists(os.path.join(HERE, 'cache', 'fontmap.json')):
        sys.exit('build the light theme first (fonts and cache/fontmap.json)')
    run(mode, 'build_assets.py')
    if not dark:
        run(mode, 'build_fonts.py')
    run(mode, 'build_skin.py')
    for ext in ('sbs', 'wps'):
        copy(os.path.join(OUT, '.rockbox', 'wps', '%s.%s' % (theme, ext)), os.path.join(rb, 'wps', '%s.%s' % (theme, ext)))
    for f in glob.glob(os.path.join(OUT, '.rockbox', 'wps', theme, '*.bmp')):
        if os.path.basename(f) not in NOT_IN_THEME:
            copy(f, os.path.join(rb, 'wps', theme, os.path.basename(f)))
    copy(os.path.join(OUT, '.rockbox', 'themes', theme + '.cfg'), os.path.join(rb, 'themes', theme + '.cfg'))
    if dark:
        for f in glob.glob(os.path.join(OUT, 'firmware-assets-dark', '*')):
            copy(f, os.path.join(GS, 'firmware-assets-dark', os.path.basename(f)))
        copy(os.path.join(OUT, '.rockbox', 'wps', theme, 'artprev.bmp'), os.path.join(HERE, 'dark', 'sources', 'artprev.bmp'))
    else:
        for f in glob.glob(os.path.join(OUT, '.rockbox', 'fonts', '*.fnt')):
            copy(f, os.path.join(rb, 'fonts', os.path.basename(f)))
    # symbols without a tile: the same in both themes
    run(mode, 'build_side_symbols.py', '--out', 'out_side')
    copy(os.path.join(HERE, 'out_side', 'side_symbols.bmp'), os.path.join(rb, 'wps', theme, 'side_symbols.bmp'))
    if not dark:
        run(mode, 'build_tile_glyphs.py')
    for step in (['build_wps_cover.py'], ['build_wps_cover.py', 'mini'], ['build_bar_ends.py'],
                 ['build_quickmenu.py'], ['build_side_reflections.py'], ['build_recording.py'],
                 ['build_system_logo.py'], ['build_tempo.py'], ['build_eq.py'], ['build_wps_repeat.py'],
                 ['build_pictureflow.py'], ['build_radio.py']):
        run(mode, *step)
    print('%s: ok' % theme)


if __name__ == '__main__':
    arg = sys.argv[1] if len(sys.argv) > 1 else 'light'
    if arg not in ('light', 'dark', 'both'):
        sys.exit(__doc__)
    for m in (('light', 'dark') if arg == 'both' else (arg,)):
        build(m)
