# Podcasts and audiobooks in the main menu

As of 11 November 2026. This file describes the current code in the
repository.

## Behaviour

- The main menu has the entries "Podcasts" and "Audiobooks" (configuration
  names `podcasts` and `audiobooks` for `root menu order`). They open the
  database categories of the same name: albums from `/Podcasts` and
  `/Audiobooks` in the style of the album list, with covers, without the
  special entries "[By Album]", "[All Tracks]" and "[Shuffle]". Podcasts
  and audiobooks appear nowhere else in the database. The separation is
  described in [ipod6g-database-media-types.md](ipod6g-database-media-types.md).
- "Back" in the list of the category leads to the main menu; below it one
  level up as usual. The next time the list opens, the selection is where
  the last visit ended.
- If the database is not ready, the entries ask, like "Music", whether it
  should be built. If the category is missing from
  `/.rockbox/tagnavi.config`, the entry reports its name and the file.
- Below the symbol in the sidebar the theme shows the number of podcasts or
  audiobooks (albums of that media type in the database).
- The symbol of "Audiobooks" is an open book; "Podcasts" keeps the
  microphone.

## Resume

As of 30 November 2026.

- A podcast or audiobook whose folder has a bookmark (written when its
  playback stops, one per folder, see `add_bookmark()`) shows "Resume"
  ("Fortsetzen") as the first entry of its tracks, but only if the track of
  the bookmark is in the list. The row looks like every other one; as the
  first row it is selected when the list opens. It has no value, no unheard
  dot and no speaker.
- Choosing it plays the folder from the bookmark, read from the disk at that
  moment (`bookmark_resume_media_folder()`). If the podcast or audiobook is
  playing or paused, it opens the now playing screen instead (and continues
  a pause), so that it does not jump back to the bookmark of the last stop.
  If the bookmark is gone meanwhile, the track of the entry plays from its
  start.
- After playback started from such a list, its entries are made again when
  coming back (`loaded_entries_crc = 0` in `tagtree_play_folder()`), so
  "Resume" follows the bookmark that stopping wrote.
- Whether a folder has a bookmark is kept in RAM for the last 8 folders
  (`media_folder_cache` in `apps/bookmark.c`), so opening a list again needs
  no disk access; every change of a bookmark file empties it
  (`bookmark_file_changed()`).
- Only lists that are loaded at once (not in chunks) get the entry. It does
  not count as a track: not for the unheard dot, the letters of fast
  scrolling or random.

## Duration

As of 30 November 2026.

- The rows of the tracks show the track number and the title ("03. Title",
  format `fmt_media_title` in `apps/tagnavi.config`). The duration stands
  right-aligned at the end of the row, in grey and regular like the artist
  line of album rows (`list secondary font` on the baseline of the list
  font, `list secondary color`; `secondary_values` of the list, set by
  `apps/tree.c`): "5:03", "52:00", from one hour "1:12:30". Tracks without
  a known length show none. Values elsewhere (settings) keep the list font
  and `list value color`.
- The title of the selected row scrolls only up to the duration; the
  duration does not move. Other rows cut the title off in front of the
  duration. A duration takes at most half the width of the row.
- The unheard dot and the speaker of the playing track keep their column at
  the right end; the duration ends in front of it.
- The duration is taken while the list is made (`retrieve_album_subtitle()`
  keeps it in the second text of the entry, where track rows otherwise keep
  their album). Drawing the list reads nothing from the database.
- A `tagnavi_user.config` that still uses `fmt_title` for podcasts and
  audiobooks shows the duration twice: in the name and at the end of the
  row.
- In lists with marks a duration ends 3 pixels earlier (x 296), 8 pixels
  from the dot and 5 from the speaker (`LIST_VALUE_MARK_GAP`).

## Header

As of 30 November 2026. The design is GlossySlate/DESIGN.md 6.10.

- Above the tracks of a podcast or audiobook a fixed header shows its
  cover, title, author (album artist, else artist of the first track) and
  an info line: the number of parts or episodes, then the number of new
  episodes (podcasts with unheard ones) or the total duration ("6 Teile ·
  5 Std. 12 Min.", "24 Folgen · 3 neu"). The total appears only if every
  track has a length and the whole list was loaded at once.
- The list below shows six rows; the scroll bar covers only them. The
  status bar keeps the name of the level above ("Hörbücher", "Podcasts")
  instead of the album's.
- The header is drawn with every list (`callback_draw_header`), from
  memory: the cover from the album list's cache (`albumart_list_draw()`,
  the default cover until it is there), the fonts that GlossySlate's status
  bar loaded (Bold17, Bold13, Bold11, found by their file names among the
  loaded fonts), the author and total that `retrieve_entries()` collected
  while it loaded the tracks (`set_media_list()`). The new episodes follow
  playback like the unheard dots (`album_unheard()`).
- Themes without these fonts get no header; the list then looks as before
  and the status bar shows the album.

## Chapters

As of 2 December 2026.

- Chapters inside a file are read as an embedded cuesheet: Nero chapter
  lists and Apple chapter tracks of MP4/M4B files (audiobooks) and ID3v2
  chapters of MP3 files (many podcasts). They are used only with
  *Settings › Playback Settings › Cuesheet Support* on, which is off by
  default; off, nothing below changes.
- With it on, on the now playing screen: Next and Previous skip between the
  chapters of the file, the title shows the chapter's name, and the
  progress bar marks where the chapters start.
- What stays the same: the list's durations and the header's total are the
  files' lengths; "Resume" and the automatic bookmarks keep a position in
  the file, so a podcast or audiobook continues where it stopped whether
  cuesheets are on or not; the unheard dot is the file's.
- Independent of the setting: an MP4 file whose first chapter starts after
  0:00 no longer loses that much of its start (Rockbox `bda08c8671`).
- Code: Rockbox commits listed in
  [ipod6g-reliability.md](ipod6g-reliability.md), section "Chapters".

## History

1. Commit `3fe3997a69`: the database marked files under `/Podcasts` and
   `/Audiobooks`, and the music views filtered with the condition
   `mediatype == "0"`. That worked on the Mac, but on the iPod the views
   stayed empty. The reason: on the device the paths start with the volume
   (`/<HD0>/Podcasts/…`), so the check for `/Podcasts/` at the start never
   matched. In addition, entries of an older firmware carried no mark.
2. After that the entries opened the folders in the file browser, and
   `database.ignore` kept the folders out of the database.
3. Now: every entry carries its media type, and every search returns one
   media type only (music unless something else is asked for). The firmware
   does not use a database without media types (database version 0x11).
   `database.ignore` is not needed any more.

## Implementation

| File | Part |
| --- | --- |
| `apps/root_menu.c`, `apps/root_menu.h` | `GO_TO_PODCASTS`/`GO_TO_AUDIOBOOKS` go through the database browser; `db_browser_open()` opens the category (`tagtree_open_root_entry()`) and sets the exit level. Like the file browser they count as the "previous browser" (back from the now playing screen). |
| `apps/tree.c`, `apps/tree.h` | `tree_set_id3db_exit_level()`: "Back" on this database level leaves the browser. `root_menu.c` sets it before opening and back to 0 afterwards. |
| `apps/tagtree.c`, `apps/tagtree.h`, `apps/tagnavi.config`, `apps/tagcache.c`, `apps/tagcache.h` | categories and separation, see [ipod6g-database-media-types.md](ipod6g-database-media-types.md). |
| `apps/root_menu.c` | icon of "Audiobooks": `ICON_AUDIOBOOKS`, without a remote display `Icon_Remote_Display_menu` (otherwise `Icon_Voice`). The iPod 6G has no remote display, so the original symbol never appears there; an iconset can draw a book in its place (27). Glossy Slate shows no icons in lists. |
| `apps/lang/*.lang` | `LANG_PODCASTS`, `LANG_AUDIOBOOKS` (at the end of the files). |
| `apps/tagtree.c` | "Resume": `add_resume_entry()` (a special entry with a copy of the entry of the bookmark's track, named `LANG_TAGNAVI_RESUME`), called at the end of `retrieve_entries()`; `play_media_folder()` handles it (`media_folder_playing()`, `bookmark_resume_media_folder()`). |
| `apps/bookmark.c`, `apps/bookmark.h` | `bookmark_media_folder_track()` with `media_folder_cache`, `bookmark_resume_media_folder()`; `bookmark_file_changed()` empties the cache. |
| `apps/lang/*.lang` | `LANG_TAGNAVI_RESUME` ("Resume", "Fortsetzen", "Reanudar"), at the end of the files. |
| `apps/tagnavi.config` | Duration: format `fmt_media_title` (`fmt_title` without the duration) for "Podcasts" and "Audiobooks". |
| `apps/tagtree.c`, `apps/tagtree.h` | Duration: `retrieve_album_subtitle()` formats it (`format_time()`) into `album_name` of tracks of podcasts and audiobooks; `tagtree_has_item_values()`, `tagtree_item_value()`. |
| `apps/tree.c` | Duration: `tree_get_item_value()` as `callback_get_item_value` of database lists with values (drawn by `list_draw()`, `apps/gui/bitmap/list.c`). Header: `tree_draw_header()` as `callback_draw_header`, set with `header_height` in `update_dir()`, which also keeps the title of the level above. |
| `apps/media_header.c`, `apps/media_header.h` | Header: draws it (`media_header_draw()`); `media_header_available()` tells whether the fonts are loaded. |
| `apps/tagtree.c`, `apps/tagtree.h` | Header: `media_list` and `set_media_list()` (author, total duration, filled by `retrieve_entries()`), `tagtree_media_header()`; `heard_playing()` shared with `tagtree_item_mark()`. |
| `apps/gui/list.h`, `apps/gui/list.c`, `apps/gui/bitmap/list.c` | Header: `list_draw_header`, `callback_draw_header`, `header_height`, `list_header_height()`; `list_nb_lines()` leaves out its height; `list_draw()` draws it and starts the rows below it. `LIST_VALUE_MARK_GAP`. Duration: `secondary_values` (second font and colour for values). |
| `apps/gui/skin_engine/skin_render.c`, `skin_engine.h` | Header: `skin_gradient_dithered()`, the dithered gradient of `%dr`, shared with the header; it computes the four colours of the dither pattern once per row. |
| `apps/lang/*.lang` | Header: `LANG_MEDIA_HEADER_PART(S)`, `_EPISODE(S)`, `_NEW`, `_HOURS`, `_MINUTES`. |

An additional icon could not simply be appended: Rockbox divides the height
of an iconset by the fixed number `Icon_Last_Themeable`, so every iconset
would need one more row.

## Setting up the device

See [ipod6g-database-media-types.md](ipod6g-database-media-types.md),
section "Setting up the device": install the zip, build the database once
again.
