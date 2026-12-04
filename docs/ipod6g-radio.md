# Rockbox Radio (iPod Classic 6G)

Rockbox Radio plays the music of the database like an FM radio with three
stations: Random FM (every track), Custom Era FM (one decade from the 1970s
to the 2010s, by the year tag) and 90s & 00s FM (1990–2009), and up to
eight stations of one's own by years, genre and composer. It is the plugin
of BrankovS, <https://github.com/BrankovS/Rockbox-radio>, release 0.1.0
(commit `2dbc8a9` of 26 November 2026, GPL-2.0-or-later), taken into the
fork as `apps/plugins/rockbox_radio.c` and adapted; the own stations come
from its releases 1.3.0 and 1.4.0 (below). Its look in the Glossy Slate
theme is described in `GlossySlate/DESIGN.md` 5.15.

## Use

- *Main Menu › Radio* starts it; the entry can be switched off and moved in
  *Settings › Main Menu* like every other entry
  (key `radio` of `root menu order`). It also stays in *Plugins ›
  Applications*. Without a customized main menu the entry stands after
  Audiobooks; an existing `root menu order` (set with that screen) does not
  list it until it is switched on there.
- Autostart (on at first): tunes in to the last station after a random
  wait. Select opens the stations; Menu goes back, from the tuner it leaves
  the radio; Play pauses or, without a station, tunes in; in the tuner left
  restarts the track and right skips it. The wheel adjusts volume on the
  tuner, with the same 1.5 s bar and dB readout as Now Playing; in lists it
  moves the selection. In the settings left and right change the value.
  In the stations and decades the track buttons follow
  *Back Button* (Rockbox: back and confirm; Original: nothing).
- The radio replaces the current playlist with its queue of 24 tracks
  (`/.rockbox/rocks.data/rockbox-radio/queue-a.m3u8`, `queue-b.m3u8`); it
  keeps playing that queue after the radio is closed. While it is open
  "Repeat" is off, afterwards the old value is back. Settings:
  `/.rockbox/rocks.data/rockbox-radio/settings`.
- It plays music only: in the fork every database search of a plugin
  returns one media type, music unless it asks for another
  (`docs/ipod6g-database-media-types.md`), so podcasts and audiobooks never
  come on the radio.

## What the fork changed

The station logic of 0.1.0 is unchanged: the catalog of the library (paths
in `catalog.tmp`, 12 bytes per track in the plugin buffer, at most 65 535
tracks), the queues, the choice of the tracks (a full cycle before a repeat,
not the same artist twice), Autostart, the settings file, USB.

| Part | 0.1.0 | Fork |
| --- | --- | --- |
| Build | release binary for the iPod Video, plugin API 273 | built from source with the fork (API 290), only for the iPod 6G (`apps/plugins/SOURCES`, category apps) |
| Texts | fixed English | 73 phrases `LANG_RBRADIO_*` in English, English (US), German and Spanish (39 of 0.1.0, 34 of the own stations); the station names stay English, also the names suggested for own stations ("Rock 1990-1999 FM"); tracks without tags show `LANG_TAGNAVI_UNTAGGED` as the database does |
| Look | green and amber on black, `FONT_SYSFIXED`, no status bar | with Glossy Slate the theme's status bar, the tuner of the boards and the fork's lists with the sidebar (`GlossySlate/DESIGN.md` 5.15); with another theme the screens of 0.1.0 |
| Drawing | the whole screen twelve times a second | only what changes (below) |
| Keys | raw buttons (`button_get_w_tmo()`) | a key map of its own through `get_custom_action()`: the status bar keeps updating, the wheel steps carry their speed (lists accelerate), Back Button in the stations and decades |
| Catalog | one `write()` per track | written in blocks of 4 KB; CPU boosted while the database is read |
| Main menu | – | entry "Radio" (`GO_TO_RBRADIO`) |

## Drawing and performance

With Glossy Slate (`gs_*` in the plugin):

- **Parts:** the 25 bitmaps of `.rockbox/wps/<status bar skin>/radio/` and
  the fill and cap of the now playing screen (`wps_fill_l.bmp`,
  `wps_fill_r.bmp`, `wps_cap.bmp`) plus its volume icons
  (`wps_vol_low.bmp`, `wps_vol_high.bmp`) are loaded once at the start, with
  the CPU boosted, into the start of the plugin buffer: about 0.42 MB
  (tuner 136 KB, 16 tiles 275 KB, the rest small). The index takes the rest
  of the 2 MB buffer; that is room for more than 100 000 tracks, the limit
  stays 65 535 (`uint16_t` in the queues). The playback buffer is never
  touched. The three fonts are those of the status bar skin
  (`font_load_ex()`, shared, no second copy). If a part is missing, the
  radio draws its old screens.
- **Tuner:** drawn whole only when the station, the status, the track or a
  notice changes; then once a second the progress bar and the times
  (292 × 32 px), while the needle sweeps (tuning in, reading the database)
  only the pixels between its old and new positions at up to 50 frames a
  second, timed from the previous frame rather than after its LCD transfer.
  After the queue is ready, the needle moves
  from its last visible position toward the station at sweep speed. It keeps
  moving in the same direction, turning only at the end of the dial if the
  station lies behind it. Only after it reaches the station does playback
  start and the track appear. Queue paths are written in blocks, with tuner
  frames between preparation steps; the arrival uses one continuous clock
  through an end of the dial. Long titles, artists and albums scroll
  with the scrolling engine (the user's speed, step and delay); its
  `gs_scroller()` puts the tuner's field under the line and the text on it,
  and only that line goes to the LCD. The loop waits for keys for 1/4 s
  while a station plays (the time, the end of a track), 1/2 s without one.
- **Progress and volume:** both bars use the full 292 px width and the Now
  Playing fill and cap; the volume icons sit below the bar. Their shared
  `radio/track.bmp` takes the WPS track's colours and the WPS fill's rounded
  alpha coverage. Its white shadow row is omitted on the radio's dark field.
- **Lists:** `gui_synclist` of the fork (gloss bar, arrows, values, the
  speaker at the playing station or decade). The sidebar is the skin's: for
  `%cs = 23` it puts the bare sidebar field (`SideCover`) in the backdrop.
  The plugin draws only the tile (an opaque 78 × 113 bitmap), the title and
  the value, and clears the old ones by filling with the backdrop
  (`DRMODE_INVERSEVID`). A full update of the skin (track change, end of
  the key lock) puts the backdrop around the list onto the screen, over the
  sidebar; `GUI_EVENT_NEED_UI_UPDATE` makes the plugin draw tile, title and
  value again before that frame goes to the LCD.
- **Key lock and dark display:** with the key lock on "Lock Screen" the skin
  shows its lock screen; the radio then draws nothing and stops its
  scrolling lines, after the lock everything is drawn again. The same while
  the backlight is off.

The screens of 0.1.0 (other themes) draw as before, twelve times a second.

Cost (measured against the build before, `arm-elf-eabi-size`): the core
grows by 80 bytes of code, 8 bytes of data and 0.9 KB of language buffer
(the 39 phrases; `MAX_LANGUAGE_SIZE` follows the largest language), no IRAM;
the playback buffer is about 1 KB smaller. The plugin has 20 KB of code and
10 KB of data (4 KB of it the write buffer of the catalog); it lives in the
plugin buffer, a fixed area of its own (`pluginbuf`), not in the playback
buffer. On the disk: 0.62 MB of parts per theme.

## Own stations (from 1.3.0 and 1.4.0)

As of 3 December 2026. Taken from Rockbox Radio 1.3.0 (commit `5d7f661`
of 1 December 2026) and the preview of 1.4.0 (`e5e4985`); the upstream
repository was at 1.6.0 (`f2a4411`).

- **Manage Stations** (the last row of the stations): "New Station", then
  every station with "Shown" or "Hidden". Up to eight own stations; a
  preset can be renamed, hidden or given other filters, and "Restore
  Defaults" gives it back its own (after "Save Station").
- **The editor** (title "New Station" or the station's name): Station
  Name, From Year, To Year, Genre, Composer, Show in List, Preview
  Station, Save Station, and for a preset Restore Defaults, for an own
  station Delete Station (with the question "Delete this station?",
  Cancel first). Menu leaves it and drops the changes.
  - Station Name: "Use Suggestion" (the name from the filters, English:
    "Rock 1990-1999 FM", "From 1990 FM", "Library FM"; an own station
    takes it when it is saved, a preset keeps its label while its filters
    are its own) or "Enter My Own" (the keyboard).
  - From Year and To Year: a list "Any", 1900 … 2099 (inclusive bounds;
    the wheel accelerates through it). Tracks without a year match only
    a station without years.
  - Genre and Composer: a list "Any", "Type a Tag" (the keyboard), then
    the values of the database; composers split at ";" into labels,
    without doubles, sorted, compared with Unicode case folding. While
    this list is open, a station that ends its 24 tracks waits (1.3.0
    showed the list modal: the same).
  - Preview Station: "1234 matching tracks" and up to five titles.
  - A station needs at least one filter.
- **Stations list:** Random FM, Custom Era FM (if a decade is shown),
  90s & 00s FM, the own stations, Settings, Manage Stations. Hidden
  stations stay out; with every station hidden Play says "Show a station
  in Manage Stations".
- **Tuning:** an own station or a changed preset is matched in the
  database before it plays (`stale_bands`, `refresh_station()`); the first
  tuning of a radio session matches it while the catalog is read. A
  changed station that is playing takes its new tracks with its next
  batch or when it is tuned in again. A database changed since the
  catalog: "The database changed: open the radio again".
- **Frequencies** (only for show): the own stations 93.3, 94.3 … 100.3
  MHz.
- **Restart:** left in the tuner starts the track again from the
  playlist, paused if it was (1.3.0; the seamless rewind could leave old
  audio in the PCM buffer).
- **File:** `/.rockbox/rocks.data/rockbox-radio/stations` ("RBS1", five
  bytes and three texts per station, the layout of 1.3.0), written to a
  `.tmp` and renamed. A preset with an empty name shows its own label;
  without the file the presets are as before.

With Glossy Slate the new screens are lists of the fork with the sidebar,
from existing parts (`GlossySlate/DESIGN.md` 5.15): an own station has the
station tile whose needle is nearest to its frequency (93.3–96.3 MHz
`tile_station_1`, 97.3–100.3 `tile_station_2`), Manage Stations and New
Station `tile_station_1`, the editor's lists the tile of the edited
station (a year of 1970–2019 the decade's tile). Notices of the lists
(saved, deleted, wrong years, …) are popups (`splash()`), the tuner keeps
its own. Without Glossy Slate the lists of 0.1.0 show the same rows.

Not taken: playlist stations and "Save song to station" (1.4.0), Live
Dial (1.4.0), tuner themes and the second interface (1.5.0), packs and
station IDs (1.6.0).

Cost (`arm-elf-eabi-size`): the plugin grows from about 30 to 73 KB
(43 KB code and tables, 30 KB data, 17 KB of it the stations), all in the
plugin buffer; the index of the library has as much less room. The core
only gets the 34 phrases: about 0.7 KB more language buffer.

## Changes outside the plugin

| File | Change |
| --- | --- |
| `apps/plugins/rockbox_radio.c` | the plugin (above) |
| `apps/plugins/SOURCES`, `apps/plugins/CATEGORIES` | built for the iPod 6G with the database, category apps |
| `apps/plugin.h`, `apps/plugin.c` | `push_current_activity()` and `pop_current_activity()` at the end of `struct plugin_api` (in the `IPOD_6G` block); `PLUGIN_API_VERSION` 290; only appended, so `PLUGIN_MIN_API_VERSION` stays |
| `apps/misc.h` | `ACTIVITY_RADIOLIST` (23) after `ACTIVITY_USBEJECTED`: the status bar skin shows the half bar and the sidebar while a list of the radio is shown |
| `apps/root_menu.c`, `apps/root_menu.h` | `GO_TO_RBRADIO`, the entry "Radio" (`LANG_RBRADIO`, `Icon_Radio_screen`) in the table of the main menu after Audiobooks (key `radio`); it starts `rockbox_radio.rock`, Menu comes back to the entry. "Start Screen: Previous Screen" never starts the radio (it would replace the playlist that is resumed) |
| `apps/lang/english.lang`, `english-us.lang`, `deutsch.lang`, `espanol.lang` | 73 phrases `LANG_RBRADIO_*`; spoken are only the entries of menus and lists. Genre, composer and Cancel use the phrases of the firmware (`LANG_ID3_GENRE`, `LANG_ID3_COMPOSER`, `LANG_CANCEL_0`) |
| `GlossySlate/tools/build_skin.py`, `build_side_symbols.py`, `sym_pur.json` | branch for `%cs = 23` (half bar, `SideCover`), 23 among the exceptions of the full bar; the main menu shows a bare radio symbol for `%Sx(Radio)` and `%Sx(FM Radio)` |
| `GlossySlate/tools/build_radio.py`, `preview_radio.py`, `tools/radio/` | the parts of the radio and its previews (from the designer's handoff) |

## What the design handoff proposed and the fork does otherwise

- `sidebar.bmp` (75 KB) is not loaded: the skin has the sidebar in the
  backdrop already, the plugin clears from there.
- No redraw twelve times a second: only changes are drawn (above).
- The plugin uses its own key map instead of raw buttons, so the status bar
  stays up to date and the lists accelerate like all others.
- Podcasts and audiobooks: nothing to do, the search returns music only.

## Checking on the device

- Main menu: "Radio" after Audiobooks (or switch it on in *Settings ›
  Main Menu*), its bare radio symbol in the sidebar; moving it there.
- First start: "Reading the database" with the count, the needle sweeps;
  Menu cancels. A large library: the count rises quickly (CPU boosted).
- On air: title, artist, album with the year, progress and times; long
  texts scroll in their line only; the status bar shows "Radio", play icon
  and battery.
- Stations, decades, settings: half status bar with the list title, the
  sidebar with tile, title and value; the speaker at the playing station;
  left and right change Earliest and Latest, the value under the tile
  follows. A track change while a list is open: the sidebar stays.
- Back to the tuner: the full status bar, nothing left of the sidebar.
- Key lock "Lock Screen": the lock screen without flicker, the radio again
  after unlocking.
- Dark theme: night blue field and sidebar, the same tiles.
- Leaving the radio: the queue keeps playing, Repeat has its old value.
- Own stations: Manage Stations › New Station, a genre or composer from
  the list, Preview Station, Save Station; the station in the list with
  its tile and frequency, tuning in matches it (the needle sweeps), its
  tracks fit the filters. Rename and hide a preset, Restore Defaults;
  delete an own station while it plays (it stops). Menu in the editor
  drops the changes. Without Glossy Slate the same in the green lists.
