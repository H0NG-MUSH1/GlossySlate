# Night mode (iPod Classic 6G)

A warmer picture for the evening: *Settings › General Settings › Display ›
LCD Settings › Night Mode*, next to *Brightness*. It works with every theme
and in plugins, and it is independent of the dark theme (*Appearance*,
[ipod6g-dark-mode.md](ipod6g-dark-mode.md)).

## Menu

| Entry | Setting (cfg) | Values |
| --- | --- | --- |
| Night Mode | `night mode` | On / Off (Ein / Aus), switches in place |
| Scheduled | `night mode schedule` | Yes / No (Ja / Nein), switches in place |
| Start Time | `night mode start` | 0:00 … 23:45 in steps of 15 minutes, default 22:00; shown only with the schedule |
| End Time | `night mode end` | the same, default 07:00 |
| Warmth | `night mode warmth` | 10 … 100 % in steps of 10, default 50 % |

The times are minutes after midnight in the cfg and show as the clock does
(24 or 12 hours). On the page of the warmth the picture takes each warmth
while it is highlighted, also when the mode is off, and goes back when the
page is left.

The sidebar of the Glossy Slate theme shows a moon tile with the value
(`setting_tiles()` in `GlossySlate/tools/build_skin.py`; the glyph is made
by `GlossySlate/tools/build_moon_glyph.py`).

## Schedule

- At the start time the mode switches on, at the end time off. A window
  over midnight (22:00 – 07:00) works; start = end means never.
- In between it can be switched by hand; that holds until the next start
  or end time (`apps/night_mode.c`, the schedule acts on its edges).
- **At every start** Rockbox looks at the clock and sets the mode as the
  schedule says for now (`night_mode_init()` in `apps/main.c`, right after
  the settings, before the first menu is drawn).
- Switching the schedule on, or changing a time while it is on, sets the
  mode as the schedule says for now.
- When the clock is checked:
  - once a second at most while the user interface runs, from
    `GUI_EVENT_ACTIONUPDATE`, which every `get_action()` sends (menus, now
    playing, plugins that use the action system); `get_time()` reads the RTC
    once a second at most anyway (the status bar clock needs it);
  - when the display wakes up (`LCD_EVENT_ACTIVATION`, sent by `lcd_awake()`
    before the backlight comes on), so a time that passed with the display
    off is right in the first picture.
  A plugin that never calls the action system (a game reading the buttons
  itself) gets the change when it is left.
- Automatic changes are not saved by themselves; with the schedule on the
  saved value does not matter, because the start decides.

## How the picture gets warmer

`apps/night_mode.c` turns the warmth into two gains for green and blue,
red stays: 10 … 100 % run from 6500 K to 2500 K, evenly in mired, with the
black body colour of each temperature over that of 6500 K
(`night_gains[]`; 10 % ≈ 5600 K, 50 % ≈ 3600 K, 100 % = 2500 K, there
green × 0.63 and blue × 0.28).

The LCD driver applies them (`firmware/target/arm/s5l8702/lcd-s5l8702.c`,
`lcd_set_night_gains()`). Every update already copies the frame buffer into
the DMA buffer (`lcd_dblbuf`) with `memcpy()`; in night mode this copy
scales green and blue (`night_copy()`, the aligned bulk in
`lcd_night_words()` in `lcd-asm-s5l8702.S`). Two RGB565 pixels are handled
as one 32 bit word: a channel times a gain of at most 256 plus the rounding
half stays below 2^14, so one `MLA` scales the channel of both pixels at
once (result = round(channel × gain / 256), checked for all 65 536 colours
and all gains). Video of the MPEG player (`lcd_blit_yuv()`) is scaled in
place after the YUV conversion.

The frame buffer keeps the true colours: skins, screenshots and the
picture on a TV (composite out mirrors `lcd_dblbuf`, so it is warm as well)
need nothing else. A change of the warmth or the mode sends the whole frame
once more (`lcd_update()`), so the panel is not left half old, half new.

The panels have gamma registers, but the same for all channels and
different on the four panel types of the iPod 6G; a warmer white point
cannot be set there reliably, so it is done on the way to the panel.

## Cost

Off (the default) the update path is the `memcpy()` as before, with one
test of a flag; the clock check is a comparison of ticks per `get_action()`
and a look at the cached time once a second.

On, per pixel sent to the panel about 7.5 cycles instead of about 1
(instruction count of `lcd_night_words()` on the ARM926: 18 data
instructions with 4 `MLA` for 4 pixels, no interlocks; not measured on the
device):

| Update | 54 MHz (normal) | 216 MHz (boosted) |
| --- | --- | --- |
| whole screen, 320 × 240 | ≈ 9 ms more | ≈ 2.3 ms more |
| now playing, once a second (time, progress, status bar, ≈ 12 000 px) | ≈ 1.4 ms per second (0.15 %) | — |

Nothing of this runs while the display is off. Playback is not touched:
the copy runs in the thread that draws, the audio data never passes it,
and the PCM buffer holds seconds of decoded audio, far more than any update
takes. Rockbox raises the CPU clock by itself when the buffer runs low.

Memory: about 2.3 KB code and texts in the firmware, 520 bytes of it in the
core's IRAM (48 KB of its own; the 200 KB of the codecs are separate and
untouched), 16 bytes of settings, no buffers or tables at run time.

## Texts

`LANG_NIGHT_MODE`, `LANG_NIGHT_MODE_SCHEDULE`, `LANG_NIGHT_MODE_START`,
`LANG_NIGHT_MODE_END`, `LANG_NIGHT_MODE_WARMTH` in English, English (US),
German (*Nachtmodus*, *Zeitplan*, *Beginn*, *Ende*, *Wärme*) and Spanish
(*Modo nocturno*, *Programado*, *Hora de inicio*, *Hora de fin*,
*Calidez*); other languages show English.
