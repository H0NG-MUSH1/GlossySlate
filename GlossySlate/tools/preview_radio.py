"""Previews of Rockbox Radio (DESIGN.md 5.15) from the built parts.

    python3 tools/preview_radio.py                          # English
    python3 tools/preview_radio.py --lang deutsch --out /tmp/radio_de
    GS_MODE=dark python3 tools/preview_radio.py             # the dark theme
    python3 tools/preview_radio.py --phrases <dir>          # language file snippets

What the firmware and the plugin will show, put together the way they draw
it: the status bar and the lists by the skin simulator (tools/skinsim.py,
the theme's .sbs, %cs = 14 for the tuner, 23 for the radio's lists), the
plugin's own drawing from the parts in .rockbox/wps/<theme>/radio/ (run
build_radio.py first) and the progress bar of the now playing screen, the
texts with the theme's fonts. PHRASES are the plugin's texts: while they
are not in apps/lang yet, the English and German ones of this table are
used; --phrases writes them as phrases for english.lang and deutsch.lang.
Needs Pillow and NumPy. The simulator is not the firmware: check the result
on the device.
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from tools.skinsim import Sim, cfg_colours, load_font, read_bmp  # noqa: E402
from tools.rblang import Language  # noqa: E402
import design as D  # noqa: E402

GS = os.path.dirname(HERE)
RB = os.path.join(GS, '.rockbox')
PARTS = os.path.join(D.WPS_DIR, 'radio')
FONTS = os.path.join(RB, 'fonts')

# ---- the plugin's texts: id, English, German, where -------------------------
PHRASES = [
    ('LANG_RBRADIO', 'Radio', 'Radio', 'title of the tuner and entry of the main menu'),
    ('LANG_RBRADIO_STATIONS', 'Stations', 'Sender', 'title of the list of stations'),
    ('LANG_RBRADIO_ON_AIR', 'ON AIR', 'ON AIR', 'status word on the dial: a track is playing (capitals)'),
    ('LANG_RBRADIO_PAUSED', 'PAUSED', 'PAUSE', 'status word on the dial: paused (capitals)'),
    ('LANG_RBRADIO_LOADING', 'LOADING', 'LÄDT', 'status word on the dial: a station is loaded, no track yet (capitals)'),
    ('LANG_RBRADIO_TUNING', 'TUNING', 'SUCHE', 'status word on the dial: waiting for the start of a station (capitals)'),
    ('LANG_RBRADIO_INDEXING', 'INDEXING', 'INDEX', 'status word on the dial: reading the database (capitals)'),
    ('LANG_RBRADIO_STANDBY', 'STANDBY', 'STANDBY', 'status word on the dial: no station (capitals)'),
    ('LANG_RBRADIO_WAITING', 'Waiting for audio…', 'Warte auf Wiedergabe …', 'tuner: station loaded, no track yet'),
    ('LANG_RBRADIO_TUNING_IN', 'Tuning in', 'Sender wird gesucht', 'tuner: waiting for the start of a station'),
    ('LANG_RBRADIO_READING', 'Reading the database', 'Titel werden gelesen', 'tuner: the database is read'),
    ('LANG_RBRADIO_TRACKS_READ', 'tracks read', 'Titel gelesen', 'tuner: after the number of tracks read so far'),
    ('LANG_RBRADIO_OFF', 'Radio off', 'Radio aus', 'tuner: no station'),
    ('LANG_RBRADIO_HINT_PLAY', 'Play tunes in', 'Play schaltet ein', 'tuner without a station: what Play does'),
    ('LANG_RBRADIO_HINT_SELECT', 'Select shows the stations', 'Select zeigt die Sender', 'tuner: what Select does'),
    ('LANG_RBRADIO_1970S', '1970s', '70er', 'decade of Custom Era FM'),
    ('LANG_RBRADIO_1980S', '1980s', '80er', 'decade of Custom Era FM'),
    ('LANG_RBRADIO_1990S', '1990s', '90er', 'decade of Custom Era FM'),
    ('LANG_RBRADIO_2000S', '2000s', '2000er', 'decade of Custom Era FM'),
    ('LANG_RBRADIO_2010S', '2010s', '2010er', 'decade of Custom Era FM'),
    ('LANG_RBRADIO_SURPRISE', 'Autostart', 'Autostart', 'setting: tune in when the radio opens'),
    ('LANG_RBRADIO_EARLIEST', 'Earliest', 'Frühestens', 'setting: shortest wait before Autostart'),
    ('LANG_RBRADIO_LATEST', 'Latest', 'Spätestens', 'setting: longest wait before Autostart'),
    ('LANG_RBRADIO_RANDOM_SEEK', 'Tune In Live', 'Live-Einstieg', 'setting: Autostart begins at a random place in the track'),
    ('LANG_RBRADIO_LAST_STATION', 'Keep Station', 'Sender merken', 'setting: start the last station, not Random FM'),
    ('LANG_RBRADIO_FULL_CYCLE', 'All Tracks First', 'Erst alle Titel', 'setting: repeat a track only after all of the station'),
    ('LANG_RBRADIO_MIX_ARTISTS', 'Mix Artists', 'Künstlermix', 'setting: not the same artist twice in a row'),
    ('LANG_RBRADIO_NO_DATABASE', 'Initialize or update the database', 'Rockbox-Datenbank initialisieren oder aktualisieren', 'notice'),
    ('LANG_RBRADIO_NO_DATA', 'Could not write radio data', 'Radiodaten konnten nicht geschrieben werden', 'notice'),
    ('LANG_RBRADIO_CAPACITY', 'The library is too large for the radio', 'Die Bibliothek ist zu groß für das Radio', 'notice'),
    ('LANG_RBRADIO_NO_CATALOG', 'Could not write the radio catalog', 'Radiokatalog konnte nicht geschrieben werden', 'notice'),
    ('LANG_RBRADIO_NO_MUSIC', 'No music found in the database', 'Keine Musik in der Datenbank', 'notice'),
    ('LANG_RBRADIO_NO_TRACKS', 'No accessible tracks in the library', 'Keine lesbaren Titel in der Bibliothek', 'notice'),
    ('LANG_RBRADIO_NO_ERA_TRACKS', 'No accessible tracks in this era', 'Keine lesbaren Titel in diesem Jahrzehnt', 'notice'),
    ('LANG_RBRADIO_NO_QUEUE', 'Could not write the radio queue', 'Radio-Warteschlange konnte nicht geschrieben werden', 'notice'),
    ('LANG_RBRADIO_QUEUE_FAILED', 'Could not load the radio queue', 'Radio-Warteschlange konnte nicht geladen werden', 'notice'),
    ('LANG_RBRADIO_PLAY_FAILED', 'Could not play the tracks of this station', 'Titel dieses Senders nicht abspielbar', 'notice'),
    ('LANG_RBRADIO_NOT_SAVED', 'Could not save the radio settings', 'Radio-Einstellungen konnten nicht gespeichert werden', 'notice'),
    ('LANG_RBRADIO_NO_MEMORY', 'Not enough memory for the radio', 'Nicht genug Speicher für das Radio', 'splash when the plugin cannot start'),
]

# stations: name (not translated), frequency in tenths of MHz
STATIONS = [('Random FM', 879), ('Custom Era FM', 935), ('90s & 00s FM', 999)]
ERAS = ['LANG_RBRADIO_1970S', 'LANG_RBRADIO_1980S', 'LANG_RBRADIO_1990S', 'LANG_RBRADIO_2000S', 'LANG_RBRADIO_2010S']
SETTINGS = ['LANG_RBRADIO_SURPRISE', 'LANG_RBRADIO_EARLIEST', 'LANG_RBRADIO_LATEST', 'LANG_RBRADIO_RANDOM_SEEK',
            'LANG_RBRADIO_LAST_STATION', 'LANG_RBRADIO_FULL_CYCLE', 'LANG_RBRADIO_MIX_ARTISTS']
SETTING_TILES = ['surprise', 'delay', 'delay', 'seek', 'remember', 'cycle', 'artists']

# ---- the plugin's layout (DESIGN.md 5.15) ---------------------------------------
TUNER_Y = 22
NEEDLE_Y = 74
WHITE, SUB, SYMBOL = (255, 255, 255), D.SUBLINE, D.SYMBOL


def speaker_mask():
    """the speaker at the playing row, 14 x 12, from tools/ipod6g_list_marks.py
    of the firmware tree (the mask list.c draws)"""
    import importlib.util
    path = os.path.join(GS, '..', 'tools', 'ipod6g_list_marks.py')
    spec = importlib.util.spec_from_file_location('ipod6g_list_marks', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    rows = mod.render(14, 12, mod.speaker)
    im = Image.new('L', (14, 12))
    im.putdata([round(v * 255) for row in rows for v in row])
    return im


def needle_x(f10):
    """centre of the needle for a frequency in tenths of MHz: 87.5-108 MHz
    over x 26-294 (the dial box at 14 with 12 px inside)"""
    return 26 + ((f10 - 875) * 268 + 102) // 205


def rgb(c):
    c = c.lstrip('#')
    return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))


class Radio:
    def __init__(self, lang):
        self.lang = Language(lang)
        self.de = lang == 'deutsch'
        self.sx = self.lang.lookup()
        f = lambda n: load_font(os.path.join(FONTS, n))
        self.f17, self.f14 = f('20-GlossySlate-Bold17.fnt'), f('24-GlossySlate-Bold14.fnt')
        self.f13, self.f11 = f('16-GlossySlate-Bold13.fnt'), f('14-GlossySlate-Bold11.fnt')
        Sim.CFG = dict(Sim.CFG, knob=(rgb(D.SCROLL_KNOB[0]), D.SCROLL_KNOB[1]),
                       **cfg_colours(os.path.join(RB, 'themes', D.THEME + '.cfg')))
        self.sim = Sim(os.path.join(RB, 'wps', D.THEME + '.sbs'), D.WPS_DIR, FONTS, '24-GlossySlate-Bold14.fnt', self.sx)
        self.part = {}
        self.missing = set()

    # -- texts
    def t(self, pid):
        """a phrase of the plugin in the preview language (apps/lang, else PHRASES)"""
        s = self.lang.strings.get(pid) or (self.lang.english.get(pid) if not self.de else None)
        if s:
            return s
        self.missing.add(pid)
        row = next(r for r in PHRASES if r[0] == pid)
        return row[2] if self.de else row[1]

    def core(self, pid):
        return self.lang.str(pid)

    def mhz(self, f10):
        return '%d%s%d MHz' % (f10 // 10, self.core('LANG_DECIMAL_SEPARATOR') or '.', f10 % 10)

    # -- drawing
    def bmp(self, name, root=PARTS):
        if (root, name) not in self.part:
            self.part[(root, name)] = read_bmp(os.path.join(root, name + '.bmp'))
        return self.part[(root, name)]

    def blit(self, c, im, x, y, clip=(0, 0, 320, 240)):
        self.sim.blit(c, im, x, y, clip)

    def text(self, c, font, s, x, y, colour, clip=(0, 0, 320, 240)):
        self.sim.draw_text(c, x, y, s, font, rgb(colour) if isinstance(colour, str) else colour, clip)

    def width(self, font, s):
        return self.sim.text_width(font, s)

    def centred(self, c, font, s, x, w, y, colour):
        tw = self.width(font, s)
        self.text(c, font, s, x + max(0, (w - tw) // 2), y, colour, (x, 0, x + w, 240))

    # -- screens
    def skin(self, state, items=None):
        base = {'time': (20, 51, 1, 9, 11, 2026), 'date': {}, 'counts': {}, 'settings': {'battery display': 'numeric'},
                'setting_values': {}, 'bl': 82, 'mp': 2, 'mm': 0, 'ps': True, 'C': True, 'text': {}}
        base.update(state)
        return np.asarray(self.sim.render(base, items), dtype=float).copy()

    def tuner(self, station, status, body, needle=None, mp=2, era=None):
        """status: (lamp, phrase); body: 'track', ('lines', ...), ('wait',), ('notice', ...)"""
        name, f10 = STATIONS[station]
        c = self.skin({'cs': 14, 'Lt': self.t('LANG_RBRADIO'), 'mp': mp})
        self.blit(c, self.bmp('tuner'), 0, TUNER_Y)
        # in the dial: station, frequency (era first), status
        self.text(c, self.f17, name, 26, 39, WHITE, (26, 0, 220, 240))
        sub = self.mhz(f10) if era is None else '%s · %s' % (self.t(ERAS[era]), self.mhz(f10))
        self.text(c, self.f13, sub, 26, 60, SUB, (26, 0, 294, 240))
        lamp, word = status
        word = self.t(word)
        wx = 294 - self.width(self.f11, word)
        self.text(c, self.f11, word, wx, 42, SYMBOL)
        self.blit(c, self.bmp('lamp_' + lamp), wx - 6 - 8, 45)
        nx = needle_x(f10 if needle is None else needle)
        self.blit(c, self.bmp('needle'), nx - 4, NEEDLE_Y)
        kind = body[0]
        if kind == 'track':
            title, artist, album, year, el, total, frac = body[1:]
            self.centred(c, self.f17, title, 14, 292, 140, WHITE)
            self.centred(c, self.f13, artist, 14, 292, 161, WHITE)
            self.centred(c, self.f11, '%s · %d' % (album, year) if year else album, 14, 292, 178, SUB)
            self.progress(c, frac)
            self.text(c, self.f11, el, 14, 215, SUB)
            rem = '−' + total
            self.text(c, self.f11, rem, 306 - self.width(self.f11, rem), 215, SUB)
        elif kind == 'lines':
            self.centred(c, self.f17, body[1], 14, 292, 150, WHITE)
            if len(body) > 2:
                self.centred(c, self.f11, body[2], 14, 292, 172, SUB)
        elif kind == 'wait':
            self.centred(c, self.f13, self.t('LANG_RBRADIO_WAITING'), 14, 292, 161, SUB)
        elif kind == 'notice':
            lines = self.wrap(self.f13, body[1], 292)
            y = 146 if len(lines) > 1 else 154
            for ln in lines[:2]:
                self.centred(c, self.f13, ln, 14, 292, y, WHITE)
                y += 16
            self.centred(c, self.f11, self.t('LANG_RBRADIO_HINT_SELECT'), 14, 292, y + 6, SUB)
        return c

    def wrap(self, font, s, w):
        lines, cur = [], ''
        for word in s.split(' '):
            nxt = (cur + ' ' + word).strip()
            if self.width(font, nxt) > w and cur:
                lines.append(cur)
                cur = word
            else:
                cur = nxt
        return lines + [cur]

    def progress(self, c, frac):
        """the now playing screen's bar (glossyslate.wps, Prog): track at 14,
        200, the round left end, the fill from x 19 and the cap as slider"""
        W = D.WPS_DIR
        self.blit(c, self.bmp('wps_track', W), 14, 200)
        self.blit(c, self.bmp('wps_fill_l', W), 14, 200)
        n = int((287 - 10) * frac)
        fill = self.bmp('wps_fill_r', W)
        self.blit(c, fill.crop((0, 0, n, fill.height)), 19, 200)
        self.blit(c, self.bmp('wps_cap', W), 19 + n, 200)

    def listscreen(self, title, rows, sel, tile, side_title, value='', arrows=True, mark=None, value_arrows=False, mp=2):
        """a list of the plugin (gui_synclist, the fork draws it) with the
        plugin's sidebar: tile, title, value"""
        items = []
        for i, r in enumerate(rows):
            name, val = (r, '') if isinstance(r, str) else r
            items.append((name, i == sel, {'value': val, 'arrow': arrows and not val}))
        c = self.skin({'cs': 23, 'Lt': title, 'LT': items[sel][0], 'mp': mp}, items)
        if mark is not None:              # the speaker of the playing station (list.c)
            name, val = (rows[mark], '') if isinstance(rows[mark], str) else rows[mark]
            centre = 26 if arrows and not val else 12
            colour = WHITE if mark == sel else Sim.CFG['arrow']
            m = speaker_mask()
            im = Image.new('RGBA', m.size, tuple(colour) + (0,))
            im.putalpha(m)
            self.blit(c, im, 160 - centre - 7, 22 + 24 * mark + 6)
        # sidebar: field from the skin's backdrop (SideCover), then the plugin
        self.blit(c, self.bmp('tile_' + tile), 201, 79)
        self.centred(c, self.f17, side_title, 165, 150, 17, WHITE)
        if value:
            vw = self.width(self.f13, value)
            x = 165 + (150 - vw) // 2
            self.text(c, self.f13, value, x, 202, WHITE)
            if value_arrows:
                self.blit(c, self.bmp('value_left'), x - 8 - 5, 206)
                self.blit(c, self.bmp('value_right'), x + vw + 8, 206)
        return c


def shots(r):
    t = r.t
    on, paused = ('on_air', 'LANG_RBRADIO_ON_AIR'), ('pause', 'LANG_RBRADIO_PAUSED')
    busy = lambda w: ('busy', w)
    standby = ('standby', 'LANG_RBRADIO_STANDBY')
    hint = '%s · %s' % (t('LANG_RBRADIO_HINT_PLAY'), t('LANG_RBRADIO_HINT_SELECT'))
    out = [
        ('radio_tuner_on_air', r.tuner(0, on, ('track', 'Glass Harbour', 'The Quiet Arcades', 'Tidelines', 2019, '1:07', '2:18', .33))),
        ('radio_tuner_era', r.tuner(1, on, ('track', 'Neon Static', 'Juniper Vale', 'Field Recordings', 1996, '2:41', '1:12', .69), era=2)),
        ('radio_tuner_paused', r.tuner(2, paused, ('track', 'Low Water', 'The Quiet Arcades', 'Tidelines', 2003, '0:48', '2:53', .22), mp=3)),
        ('radio_tuner_loading', r.tuner(0, busy('LANG_RBRADIO_LOADING'), ('wait',))),
        ('radio_tuner_tuning', r.tuner(1, busy('LANG_RBRADIO_TUNING'), ('lines', t('LANG_RBRADIO_TUNING_IN')), needle=964, mp=1, era=2)),
        ('radio_tuner_indexing', r.tuner(0, busy('LANG_RBRADIO_INDEXING'),
                                         ('lines', t('LANG_RBRADIO_READING'), '12408 ' + t('LANG_RBRADIO_TRACKS_READ')), needle=1022, mp=1)),
        ('radio_tuner_standby', r.tuner(0, standby, ('lines', t('LANG_RBRADIO_OFF'), hint), mp=1)),
        ('radio_tuner_notice', r.tuner(0, standby, ('notice', t('LANG_RBRADIO_NO_DATABASE')), mp=1)),
    ]
    stations = [s[0] for s in STATIONS] + [r.core('LANG_SETTINGS')]
    st_title = t('LANG_RBRADIO_STATIONS')
    out += [
        ('radio_stations', r.listscreen(st_title, stations, 0, 'station_0', 'Random FM', r.mhz(879), mark=0)),
        ('radio_stations_era', r.listscreen(st_title, stations, 1, 'station_1', 'Custom Era FM',
                                            '%s · %s' % (t(ERAS[2]), r.mhz(935)), mark=0)),
        ('radio_stations_settings', r.listscreen(st_title, stations, 3, 'settings', r.core('LANG_SETTINGS'), mark=0)),
        ('radio_eras', r.listscreen('Custom Era FM', [t(e) for e in ERAS], 2, 'era_2', t(ERAS[2]), '1990–1999', mark=2)),
    ]
    on_, off_ = r.core('LANG_ON'), r.core('LANG_OFF')
    vals = [on_, '0 s', '8 s', off_, on_, on_, on_]
    rows = [(t(p), v) for p, v in zip(SETTINGS, vals)]
    stitle = r.core('LANG_SETTINGS')
    out += [
        ('radio_settings', r.listscreen(stitle, rows, 0, 'surprise', t(SETTINGS[0]))),
        ('radio_settings_latest', r.listscreen(stitle, rows, 2, 'delay', t(SETTINGS[2]), '8 s', value_arrows=True)),
        ('radio_settings_seek', r.listscreen(stitle, rows, 3, 'seek', t(SETTINGS[3]))),
    ]
    # the entry "Radio" in the main menu (once the fork has it): the skin
    # finds it by the phrase "Radio", here taken from PHRASES
    r.sim.sx.setdefault('Radio', t('LANG_RBRADIO'))
    root = [r.sx.get(n, n) for n in ('Now Playing', 'Music', 'Playlists', 'Podcasts', 'Audiobooks')]
    root += [t('LANG_RBRADIO')] + [r.sx.get(n, n) for n in ('Recent Bookmarks', 'Settings', 'System')]
    items = [(n, n == t('LANG_RBRADIO'), {'value': '', 'arrow': True}) for n in root]
    c = r.skin({'cs': 1, 'Lt': r.sx.get('iPod', 'iPod'), 'LT': t('LANG_RBRADIO'),
                'counts': {'albums': 212, 'podcasts': 3, 'audiobooks': 7, 'playlists': 4, 'bookmarks': 2}}, items)
    out.append(('radio_main_menu', c))
    return out


def write_phrases(folder):
    """the plugin's texts as phrases for the end of english.lang and deutsch.lang;
    entries of the menus and lists are voiced (the voice UI speaks them),
    status words and notices are not"""
    os.makedirs(folder, exist_ok=True)
    voiced = {'LANG_RBRADIO', 'LANG_RBRADIO_STATIONS'} | set(ERAS) | set(SETTINGS)
    for name, col in (('english', 1), ('deutsch', 2)):
        out = []
        for row in PHRASES:
            pid, en, text, where = row[0], row[1], row[col], row[3]
            out.append('<phrase>\n  id: %s\n  desc: Rockbox Radio (iPod 6G, GlossySlate): %s\n  user: core\n'
                       '  <source>\n    *: "%s"\n  </source>\n  <dest>\n    *: "%s"\n  </dest>\n'
                       '  <voice>\n    *: "%s"\n  </voice>\n</phrase>\n'
                       % (pid, where, en, text, text if pid in voiced else ''))
        open(os.path.join(folder, name + '.radio.lang'), 'w', encoding='utf-8').write(''.join(out))
    print('phrases:', len(PHRASES), '->', folder)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--lang', default='english')
    ap.add_argument('--out', default=None, help='default GlossySlate/previews (dark: previews-dark)')
    ap.add_argument('--phrases', default=None, help='write the language file snippets into this folder and stop')
    args = ap.parse_args()
    if args.phrases:
        write_phrases(args.phrases)
        return
    out_dir = args.out or os.path.join(GS, 'previews-dark' if D.DARK else 'previews')
    os.makedirs(out_dir, exist_ok=True)
    r = Radio(args.lang)
    res = shots(r)
    for n, a in res:
        Image.fromarray(a.clip(0, 255).astype(np.uint8)).save(os.path.join(out_dir, n + '.png'))
    cols = 4
    sheet = Image.new('RGB', (cols * 330, ((len(res) + cols - 1) // cols) * 250), (90, 96, 106))
    for i, (n, a) in enumerate(res):
        sheet.paste(Image.fromarray(a.clip(0, 255).astype(np.uint8)), ((i % cols) * 330, (i // cols) * 250))
    sheet.save(os.path.join(out_dir, '_radio.png'))
    print('radio previews:', len(res), '->', out_dir)
    if r.missing:
        print('not in apps/lang yet (texts of PHRASES):', ', '.join(sorted(r.missing)))


if __name__ == '__main__':
    main()
