# Glossy Slate 1.2

Theme and firmware for the iPod Classic 6G. Version 1.2 brings a new view
for podcasts and audiobooks and makes the firmware much harder to break:
by a power cut, an empty battery or a damaged file.

## New

### Podcasts and audiobooks

- **Header:** the episodes of a podcast and the parts of an audiobook now
  have a fixed header with the cover, the title, the author and an info
  line: the number of episodes or parts, then the new episodes
  ("24 episodes · 3 new") or the total duration ("6 parts · 5 h 12 min").
- **Resume:** when a podcast or audiobook has a bookmark, "Resume" is the
  first entry of its list and continues exactly where you stopped. If it is
  already playing, Resume just opens the now playing screen.
- **Durations at the right:** each episode or part shows its duration at
  the right end of its row, in grey ("52:00", "1:12:30"), next to the dot
  for unheard episodes. The track number stays in front of the title.

### Rockbox Radio

- **Your own stations:** *Stations › Manage Stations* makes up to eight
  stations of your own from years, a genre and a composer, with a preview
  of how many tracks match. The three stations and the decades can be
  renamed, hidden or given other filters, and restored. From Rockbox Radio
  1.3 and 1.4 by BrankovS.
- Left in the tuner restarts the track at once and keeps a pause.

### Cover Flow

- Cover Flow follows a database update by itself: at its start, or while
  it is open, it makes its album index again and the covers of new or
  renamed albums, as *Update Cache* in its menu does. Edited tags show at
  once, and an album no longer shows another album's tracks after an
  update.

### Chapters

- Chapters of M4B audiobooks and of MP3 podcasts with chapters are
  supported: with *Settings › Playback Settings › Cuesheet Support* on,
  Next and Previous skip between chapters, the now playing screen shows the
  chapter's name and the progress bar marks the chapters. The setting is off
  by default.

## More reliable

- **Power cuts and empty batteries:** the file system writes in an order
  that a cut can no longer turn into two files sharing their data, a file
  with two names, a file under its short 8.3 name, or a folder that stops
  the player with "Dir entry … is not free!". A damaged file system no
  longer spreads to other files.
- **Settings survive:** a save of the settings or of the resume point that
  is cut short no longer leaves you with default settings; the last good
  settings stay.
- **Hard disk:** the drive's power is switched off only after its cache has
  been written, its write cache is flushed when you eject the iPod, at
  shutdown and before a firmware restart, and slow drives get more time.
- **Database:** a damaged database or scan file no longer stops the library
  or makes every update fail; playback no longer waits for a database
  update, and no longer waits for good after a failed one. After an update
  that found a changed or removed file (for example tags edited on the
  iPod, or an album copied again), the database no longer stays at
  "Building database…", not even after a restart.
- **Damaged files:** a damaged font, a skin ending in `%`, a damaged resume
  file, a very long shortcut or a damaged plugin settings file no longer
  crashes the player or makes it loop.
- **Memory:** the player no longer stops with "OOM" when music starts or a
  list opens, and playback no longer restarts over and over when memory is
  tight.
- **Buttons and wheel:** a press of Select, Menu or Play is no longer lost
  while a cover loads or the scroll bar fades out, and the wheel no longer
  stops working after switching screens (for example in Cover Flow).
- **Headset remote:** the volume no longer runs up to the maximum (or down
  to silence) by itself when the remote's volume button seems stuck, for
  example right after plugging in, after boot or while the iPod is busy.
  This could leave the iPod at full volume the next time it was used.
- **Seeking:** seeking again and again while a large cover loads no longer
  freezes the iPod.
- **Playback and playlists:** several rare hangs and races at track changes,
  when seeking, when stopping and with playlists are fixed; a playlist
  whose last line was cut short resumes.
- **Accessories:** 75 fixes for dock accessories such as car adapters,
  speakers and remotes, among them a lockup when an accessory selects a
  playlist and crashes on long song titles.

## Faster

- Fonts load faster when the iPod starts, and switching between light and
  dark keeps them loaded.
- Rebuilding the database is faster, especially with many tracks without a
  composer or comment.
- Resuming and seeking in long audiobooks is faster.
- Faster decoding of ALAC, FLAC, AAC and Opus.

## Audio files and covers

- 24-bit Apple Lossless (ALAC) plays at its full precision; damaged ALAC
  files no longer play noise.
- FLAC: 32-bit files and 7.1 surround (as stereo) play, a damaged spot is
  skipped instead of ending the track, seeking to the end works.
- MP4 audiobooks with chapters no longer lose the first seconds or minutes.
- MP3 files whose encoder delay is exactly one frame no longer play silent.
- WavPack with more than two channels plays as stereo.
- Damaged or truncated cover pictures no longer hang the player; FLAC files
  prefer a JPEG front cover.

## Good to know

- Ejecting the iPod over USB can take a moment longer: its cache is written
  to the disk first.
- While the database is being updated, a track that starts plays from its
  beginning and is not counted as heard.
- Chapters are used only with *Cuesheet Support* on.
- A volume button held on the headset remote stops after 5 seconds, or
  earlier when the iPod is busy; press it again to go on. Volume presses
  in the first second after plugging in are ignored.
- Values in a hand-edited `.cfg` file that are out of range are brought
  into range when it is loaded.

## Updating from 1.1

Copy the new `.rockbox` folder onto the iPod as described in the README
(merge it, never replace the whole folder). Firmware and theme belong
together; `tagnavi.config` is part of the firmware and changed. Your
settings, database and bookmarks stay; the database does not need to be
built again.

## Thanks

Most of the fixes come from the [Rockbox](https://github.com/Rockbox/rockbox)
developers, above all Ciro Iriarte and Michael Giacomelli, with Solomon
Peachy, Viktor Krapivin, Marcin Bukat and Robin Tschirschnitz; many of them
were ported from [Rockpod](https://github.com/nuxcodes/rockpod) (Nux Li)
and [PodBox](https://github.com/anthonyfletcher/podbox) (Anthony Fletcher).
The fixes for the file system, the settings, the database, memory and fonts
come from [RockWheel](https://github.com/ssarkisy/RockWheel) by ssarkisy,
partly after [ProkBox5g](https://github.com/prokbox/prokbox5g) by
prokopto-dev.

Details for developers: `docs/ipod6g-reliability.md`.
