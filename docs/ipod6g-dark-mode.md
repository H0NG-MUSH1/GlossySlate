# Dark mode of Glossy Slate (iPod Classic 6G)

Glossy Slate comes in two variants, light and dark. Each is a theme of its
own with cfg, skins and bitmap folder, made by the same tools
(`GlossySlate/tools/build_all.py both`, `GS_MODE=dark`; colours in
`GlossySlate/DESIGN.md` 3.5):

| | light | dark |
| --- | --- | --- |
| cfg | `themes/glossyslate.cfg` | `themes/glossyslate_dark.cfg` |
| skins | `wps/glossyslate.sbs`, `.wps`, `.wrs` | `wps/glossyslate_dark.sbs`, `.wps`, `.wrs` |
| bitmaps | `wps/glossyslate/` | `wps/glossyslate_dark/` (the same 105 files and sizes) |

Both use the same fonts. Only one of them is loaded at a time, so the dark
theme needs exactly as much skin buffer as the light one.

## Choosing light or dark

*Settings › Theme Settings › Appearance* (`LANG_APPEARANCE`, first entry of
the menu, `apps/menus/theme_menu.c`) opens an option page with *Light* and
*Dark*; the current one is checked. The entry is shown while
`glossyslate` or `glossyslate_dark` is the base skin.

Choosing the other variant calls `settings_load_theme_look()`
(`apps/settings.c`) with the other cfg. It applies only what makes the look:
the skins (`wps`, `sbs`, `wrs`, `fms`) and every `... color` key; then it
saves the settings and reloads the skins (`settings_apply_skins()`).
Loading the whole cfg, as *Browse Theme Files* does, would first reset all
theme settings to their defaults (`settings_load_config()`) and lose what
the user chose since: second line, album art corners, key lock, quick
menu, scroll speed. Choosing the theme through *Browse Theme Files* still
works and gives the same look.

As with every change of the skins in Rockbox, `settings_apply_skins()`
stops playback.

The sidebar shows the palette tile for *Appearance*; its value is the
variant of the loaded skin (`setting_tiles()` in
`GlossySlate/tools/build_skin.py`).

## What the firmware draws itself

`glossy_dark()` (`apps/settings.c`): true when the theme's background colour
(cfg `background color`) is dark, luma below 128. There is no setting of its
own; every theme is judged by its background, and a change of theme switches
everything at once. The plugins use the same test on
`rb->global_settings->bg_color` (no change of the plugin API).

| Place | light | dark |
| --- | --- | --- |
| scroll knob, `apps/gui/scrollbar.c` | black, clear 8/15, sides of the ends 13/15 | white, clear 9/15 (6/15 opaque), sides 13/15 |
| dot of unheard podcast episodes, `apps/gui/bitmap/list.c` | accent `lsg_bottom_color` (#2160CB) | #3D82E0, the light end of the accent (4.8 : 1 on #121418); selected row unchanged `lst_color` |
| default cover of the album lists, `apps/albumart_list.c` | `albumart_list_default.h` | `albumart_list_default_dark.h`, from `GlossySlate/firmware-assets-dark/albumart_list_default_512.png` by `tools/ipod6g_albumart_header.py` (52 × 52 RGB565, 5.4 KB) |
| Cover Flow, back of the cover, `apps/plugins/pictureflow/pictureflow.c` | `pfg_list`, `pfg_stripe`, frame #0D0F13 24 %, texts, black knob | `pictureflow_glossy_dark.h` (`build_pictureflow.py` with `GS_MODE=dark`): `pfg_list_dark`, `pfg_stripe_dark`, `pfg_frame_dark`, `PFG_DARK_*_RGB`, white knob 9/13; head and selected row unchanged |
| tempo, `apps/plugins/pitch_screen.c` | field #F7F8FA → #EDEFF3 → #DFE3E9, texts #2E3644 / #5B6371 / #14171C, limit #B8281C | field #272A31 → #1F2227 → #16181C, texts #E3E8EF / #A1AAB8 / #F1F4F8, limit #F0675B |
| graphic EQ, `apps/menus/eq_menu.c` | as tempo | as tempo |

The parts of tempo, EQ and the default cover of Cover Flow come from the
folder of the status bar skin, so the dark ones are found without further
changes. Unchanged: popups and the letters of fast scrolling (dark panels
already), the boot screen, the pictures of the special album list entries.

## The switch on the screen

Between the option page and the new look the screen passes states that
must not show: leaving the page, `pop_current_activity()` redraws the status
bar skin for the menu behind it and clears the page's rows with the old
ground; `settings_apply()` calls `viewportmanager_theme_changed()`, which
clears the status bar and the sidebar with the backdrop of the skin still
loaded (white going dark, black going light). So the popup is drawn while
the option page is still on the panel, when it is left with the other value
(`option_screen_set_changed_hook()` in `gui/option_select.c`), and the panel
keeps that picture (`lcd_freeze()`, `lcd-s5l8702.c`: updates go only into
the frame buffer). When the menu leaves the entry (`ACTION_EXIT_MENUITEM`,
with its list), the callback lets the status bar skin draw its new backdrop,
draws the list (it clears from that backdrop), lets the skin draw again for
the list's selection, releases the panel and sends the complete frame once.
The freeze ends by itself after 10 s (a cold disk included), so a missed
release cannot stop the screen.

## Memory and CPU

Measured against the unchanged firmware (same commit, `arm-elf-eabi-size`
and `nm`):

- Firmware +6.5 KB: the dark default cover of the album lists (5408 bytes),
  `settings_load_theme_look()` 268, the Appearance entry 260,
  `glossy_dark()` 104, the looks of the EQ 140, scroll knob and list dot
  80, texts. The audio buffer, which takes the RAM after the firmware, is
  6.5 KB smaller (of about 60 MB). IRAM is unchanged, the codecs' part as
  well as the core's.
- Plugins: Cover Flow +248 bytes, tempo +292 bytes (plugin buffer).
- Skins: the dark theme has the same 105 bitmaps in the same sizes and the
  same elements as the light one, so the same skin buffer and the same
  loading time; only one of the two is loaded. The tile of Appearance adds
  4 elements to the sbs.
- CPU: `glossy_dark()` is a few multiplications, called once per drawn
  scroll knob, marked list row or default cover; Cover Flow, tempo and EQ
  pick their colours once when they open. The dark skins draw the same
  gradients and pictures as the light ones (the cost of `%dr` depends on
  the area, not on the colour). Switching the appearance reloads the skins
  like any change of theme.

## Texts

`LANG_APPEARANCE`, `LANG_APPEARANCE_LIGHT`, `LANG_APPEARANCE_DARK` in
English, English (US), German (*Erscheinungsbild*, *Hell*, *Dunkel*) and
Spanish (*Apariencia*, *Claro*, *Oscuro*); other languages show English.
The skins find the entry by its English text (`%Sx(Appearance)`).
