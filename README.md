# Glossy Slate for Rockbox - iPod Classic 6G

<div align="center">
  <img src="GlossySlate/screenshots/glossyslate_logodunkel_968.png" alt="GlossySlate Logo" width="350">
</div>

Glossy Slate is a theme for the iPod Classic (6th generation) together with the modified Rockbox firmware it is built for. The theme uses features that only exist in this fork (new skin tags, list rendering, popups, database categories), so the two belong together.

> **Only for the iPod Classic 6G running this fork.** The theme does not work
> with stock Rockbox, and the firmware is built and tested for the Rockbox
> target `ipod6g` only. Use at your own risk and keep a backup of your
> iPod's contents.

<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/main_menu_mini_player.png" alt="Main menu with the mini player" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/now_playing.png" alt="Now playing" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/cover_flow.png" alt="Cover Flow" width="240"></td>
  </tr>
  <tr>
    <td align="center"><b>Main menu</b> with the mini player of the playing track</td>
    <td align="center"><b>Now playing</b> with the tilted cover and its reflection</td>
    <td align="center"><b>Cover Flow</b> after the original iPod</td>
  </tr>
</table>

All screenshots show fictitious music. They are in `GlossySlate/screenshots/`; the previews of the skin simulator (`GlossySlate/tools/preview.py`) are in `GlossySlate/previews/`.

## What is in this repository

<table width="100%">
  <tr>
    <th width="50%">Path</th>
    <th width="50%">Content</th>
  </tr>
  <tr>
    <td><code>GlossySlate/.rockbox/</code></td>
    <td>The theme: status bar skin, now playing skin, bitmaps, fonts, theme config</td>
  </tr>
  <tr>
    <td><code>GlossySlate/tools/</code></td>
    <td>The tools that generate the theme's skins, bitmaps and fonts, and the previews</td>
  </tr>
  <tr>
    <td><code>GlossySlate/screenshots/</code></td>
    <td>The screenshots of this page</td>
  </tr>
  <tr>
    <td><code>GlossySlate/DESIGN.md</code>, <code>ROCKBOX-CHANGES.md</code></td>
    <td>Design specification and what the theme needs from the firmware</td>
  </tr>
  <tr>
    <td><code>apps/</code>, <code>firmware/</code>, <code>lib/</code>, …</td>
    <td>Rockbox with the changes of this fork</td>
  </tr>
  <tr>
    <td><code>docs/ipod6g-*.md</code></td>
    <td>Developer notes on every change of the fork if you want to adjust the firmware further for your needs</td>
  </tr>
</table>

The fork is based on Rockbox commit `41a3e60b9c`. All changes for the iPod are guarded by `IPOD_6G` in the source.

## Features

### Two-column menus
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/main_menu_podcasts.png" alt="Main menu with Podcasts selected" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/main_menu_nothing_playing.png" alt="Main menu when nothing is playing" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/settings_time_date.png" alt="Time and date" width="240"></td>
  </tr>
  <tr>
    <td align="center">The sidebar shows the symbol and the count of the selected entry (here: 3 podcasts)</td>
    <td align="center">When nothing is playing, "Resume Playback" shows the note and "Nothing playing"</td>
    <td align="center">"Time & Date" shows a calendar card with today's date</td>
  </tr>
</table>

The theme shows a list on the left, a sidebar on the right with a symbol and the title. In the main menu there is also a count for the selected entry (albums, podcasts, audiobooks, playlists, bookmarks, recordings, shortcuts).

### List arrows and in-line values
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/playback_settings.png" alt="Playback settings" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/database.png" alt="Database" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/scroll_bar_left.png" alt="Scrollbar on the left" width="240"></td>
  </tr>
  <tr>
    <td align="center">Settings with their values in the row (Shuffle On, Repeat All) and the tile of the selected entry in the sidebar</td>
    <td align="center">Long lists over the full width, with arrows and the scrollbar that fades out</td>
    <td align="center">With <i>Scroll Bar</i> set to Left the scrollbar overlay runs along the left edge</td>
  </tr>
</table>

When there is a submenu the slection bar shows a little arrow on the left. When you are in settings, boolean values (yes/no or on/off) are displayed in-line. Exceptions are the settings for shuffle an repeat, they also show the values in-line.

In comparisson to stock Rockbox the scrollbar is an overlay. In Settings you can chose whether is should be on the left or right side of the screen. Default is the right side. The scrollbar overlay appears when you scroll through a list is longer than the screen. It disappears after 2s when you stop scrolling.

### Dark mode
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/dark_mode_appearance.png" alt="Appearance: Light or Dark" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/dark_mode_main_menu.png" alt="Main menu in dark mode" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/dark_mode_album_list.png" alt="Album list in dark mode" width="240"></td>
  </tr>
  <tr>
    <td align="center"><i>Theme Settings > Appearance</i>: light or dark</td>
    <td align="center">Main menu in the dark variant with the night-blue sidebar</td>
    <td align="center">The album list follows the dark variant</td>
  </tr>
</table>

In *Settings > Theme Settings > Appearance* you can switch to a dark variant (dark lists and status bar, a night-blue sidebar; tiles and the blue accent stay) and back, without touching the other settings. Cover Flow, tempo, the graphic EQ and the album list follow it.

### Night mode 
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/night_mode_settings.png" alt="Night mode settings" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/night_mode_warmth.png" alt="Night mode warmth" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/night_mode_now_playing.png" alt="Now playing in night mode" width="240"></td>
  </tr>
  <tr>
    <td align="center">Night mode on a daily schedule, here from 22:00 to 07:00</td>
    <td align="center">The warmth can be adjusted; the page shows it as the display will</td>
    <td align="center">Now playing in night mode at 50 % warmth</td>
  </tr>
</table>

Glossy Slate also supports night mode - a warmer picture for the evening. You can set it up in *Settings > General Settings > Display > LCD Settings > Night Mode*. It can be activated by hand or on a daily schedule, with an adjustable warmth.

### 'Menu' = back button
<table width="100%">
  <tr>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/back_button_setting.png" alt="Back Button setting" width="240"></td>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/back_button_option.png" alt="Back Button options" width="240"></td>
  </tr>
  <tr>
    <td align="center"><i>General Settings > System > Back Button</i></td>
    <td align="center">"Original": the 'Menu' button goes back as on the original iPod</td>
  </tr>
</table>

Like with the original iPod firmware you can use the 'Menu' button as the back button if you like. You can choose it like stock Rockbox or like the original iPod firmware in *Settings >General Settings > System > Back Button*. If you set it up like in the original firmware the track buttons then no longer go back or confirm. The hold button function is unchanged though. Holding the 'Menu' button opens the quick menu.

### Tilted album cover with reflection
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/now_playing.png" alt="Now playing" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/now_playing_rounded_corners.png" alt="Now playing with rounded corners" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/album_art_corners.png" alt="Album Art Corners" width="240"></td>
  </tr>
  <tr>
    <td align="center">Now playing with the tilted cover and its reflection</td>
    <td align="center">The same cover with rounded corners</td>
    <td align="center"><i>Album Art Corners</i>: rounded or square, with a preview of the option</td>
  </tr>
</table>

The now playing screen and the now playing sidebar in the main menu show a tilted album cover with a reflection underneath. Optionally you can choose rounded corners for the album cover in *Settings > Theme Settings > Album Art Corners*.

### Lock screen, quick menu and USB screen
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/lock_screen.png" alt="Lock screen" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/quick_menu.png" alt="Quick menu" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/usb_connected.png" alt="USB connected" width="240"></td>
  </tr>
  <tr>
    <td align="center">Lock screen with the date, the clock and the playing title</td>
    <td align="center">Quick menu: volume, brightness, shuffle and repeat</td>
    <td align="center">USB mode with the black status bar like the original iPod</td>
  </tr>
</table>

Glossy Slate offers a lock screen. When locking the iPod you can choose to display a look screen with a clock and the currently playing title as an info. You can also choose to just lock the buttons but still display the current screen until it turns of. It can be setup in *Settings > Theme Settings > Key Lock*. 

There is also a quick menu which can be accessed by holding the 'Menu' button. It allows you to adjust the volume, brightness, shuffle and repeat from wherever you are.

The firmware draws a USB screens when you connect the iPod with a computer. It also detects if you have ejected the iPod and will adjust the text on the screen telling you that it is now safe to disconnect the cable.

- Fonts "GlossySlate Sans", rendered from Liberation Sans 2.

### Podcasts and audiobooks
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/podcasts_list.png" alt="Podcasts" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/podcast_header.png" alt="Episodes with the header" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/now_playing_chapters.png" alt="Now playing with chapters" width="240"></td>
  </tr>
  <tr>
    <td align="center">Podcasts as a category of their own, with covers and the blue dot for new episodes</td>
    <td align="center">The header above the episodes: cover, title, author, number of episodes and new ones; the duration at the end of each row</td>
    <td align="center">With <i>Cuesheet Support</i> on: the chapter's name as the title and the chapters marked on the progress bar</td>
  </tr>
</table>

Podcasts and audiobooks as their own database categories, read from `/Podcasts` and `/Audiobooks` (one folder per podcast or audiobook). Music comes from `/Music` only.

The episodes of a podcast and the parts of an audiobook have a fixed header with the cover, the title, the author and a line with the number of episodes or parts and the new episodes or the total duration. With a bookmark, "Resume" is the first entry and continues where you stopped. Each track's duration stands at the right end of its row ("52:00", "1:12:30").

With *Settings > Playback Settings > Cuesheet Support* on, the chapters of M4B audiobooks and of MP3 podcasts with chapters work like a cuesheet: Next and Previous skip between them, the now playing screen shows the chapter's name and the progress bar marks the chapters.

### Heard status
<table width="100%">
  <tr>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/podcast_episodes.png" alt="Episodes of a podcast" width="240"></td>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/audiobook_parts.png" alt="Parts of an audiobook" width="240"></td>
  </tr>
  <tr>
    <td align="center">Episodes of a podcast: the blue dot marks episodes not yet heard, the speaker the one playing</td>
    <td align="center">Parts of an audiobook: heard, playing (speaker) and not yet heard (blue dot)</td>
  </tr>
</table>

A blue dot marks podcast episodes and audiobook chapters not yet played for 15 seconds; "Mark as Unheard" resets a track or a whole podcast/audiobook (and its bookmark).

### Automatic bookmarks for podcasts and audiobooks
<table width="100%">
  <tr>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/bookmark_created.png" alt="Bookmark created" width="240"></td>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/audiobook_resume.png" alt="Resume entry of an audiobook" width="240"></td>
  </tr>
  <tr>
    <td align="center">Stopping an audiobook creates its bookmark</td>
    <td align="center">"Resume" continues from the bookmark; it is selected when the list opens</td>
  </tr>
</table>

When you stop (not pause) a podcast or audiobook an automatic bookmark will be created. It will create only one bookmark per podcast or audiobook. When you start an episode or chapter it will continue from the set bookmark. Alternatively you can click "Resume" and it will also continue playing from the set bookmark.

### Album list with covers
<table width="100%">
  <tr>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/album_list.png" alt="Album list" width="240"></td>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/audiobooks_list.png" alt="Audiobooks with covers" width="240"></td>
  </tr>
  <tr>
    <td align="center">Album list with covers, the entry "[Shuffle]" and the default cover for albums without a picture</td>
    <td align="center">Audiobooks with their covers, the default cover for one without a picture and the blue dot for unheard parts</td>
  </tr>
</table>

The album cover is displayed inn the list view of albums, podcasts or audiobooks. No tool needed other than your iPod and your music files. It shows the embedded album covers. Rockbox by itself it only able to show embedded artwork if it is a `.jpeg`.

### Fast scrolling
<table width="100%">
  <tr>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/fast_scroll_list.png" alt="Fast scrolling in a list" width="240"></td>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/fast_scroll_cover_flow.png" alt="Fast scrolling in Cover Flow" width="240"></td>
  </tr>
  <tr>
    <td align="center">Turning the wheel fast: the letter popup, the list behind it jumps to the first entry with that letter</td>
    <td align="center">Cover Flow does the same with the covers</td>
  </tr>
</table>

Turning the wheel fast in a list of the database (artists, albums, podcasts, audiobooks …) shows a square popup with the initial of the selected entry, as on the original iPod. From then on the popup stays and the wheel goes through the letters, while the list behind it jumps to the first entry of each letter. 2 seconds after the last turn the popup disappears. Cover Flow does the same with the covers (by artist or album name, as the albums are sorted).

### Cover Flow after the original iPod
<table width="100%">
  <tr>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/cover_flow.png" alt="Cover Flow" width="240"></td>
    <td align="center" width="50%"><img src="GlossySlate/screenshots/cover_flow_tracks.png" alt="Cover Flow with the track list on the back of the cover" width="240"></td>
  </tr>
  <tr>
    <td align="center"><b>Cover Flow</b> after the original iPod</td>
    <td align="center">The back of the cover lists the album's tracks; the other covers stay visible around it</td>
  </tr>
</table>

The first entry of the main menu "Music" opens Cover Flow (Rockpod's Picture Flow, in the colours of the theme and below its status bar, with smooth animations whose speed can be set). Selecting an album turns its cover to the left, and its back shows the album's tracks in the Glossy Slate style: album and artist in a blue header, up to seven titles with their length, the glossy selection bar, the fading scrollbar and the speaker at the playing track. The other covers stay visible around it. The back button turns the cover back. Albums without a picture show the theme's default cover.

### Rockbox Radio
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/radio_main_menu.png" alt="Radio in the main menu" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/radio_tuner.png" alt="Radio tuner" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/radio_stations.png" alt="Radio stations" width="240"></td>
  </tr>
  <tr>
    <td align="center">The entry "Radio" in the main menu</td>
    <td align="center">The tuner with the station dial</td>
    <td align="center">The stations as a list with the sidebar</td>
  </tr>
</table>

The plugin of [BrankovS/Rockbox-radio](https://github.com/BrankovS/Rockbox-radio) plays your music like an FM radio with three stations (Random FM, Custom Era FM for one decade, 90s & 00s FM) and up to eight of your own by years, genre and composer, started from *Main Menu > Radio*. The entry can be switched off and moved in *Settings > Main Menu*. In Glossy Slate it shows a tuner with a station dial, and its menus are lists with the sidebar. It plays music only, never podcasts or audiobooks.

### Popups
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/popup_message.png" alt="Message popup" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/popup_progress.png" alt="Progress popup" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/popup_yes_no.png" alt="Yes/no popup" width="240"></td>
  </tr>
  <tr>
    <td align="center">A message with a symbol</td>
    <td align="center">Progress</td>
    <td align="center">Yes/no with "Center button" / "Other button"</td>
  </tr>
</table>

Drawn as glossy panels with shadows (messages, progress, yes/no with "Center button" / "Other button").

### Headset remote control
<table width="100%">
  <tr>
    <td align="center" width="100%"><img src="GlossySlate/screenshots/headset_remote_setting.png" alt="Headset Remote Control setting" width="240"></td>
  </tr>
  <tr>
    <td align="center"><i>Playback Settings > Headset Remote Control</i>, on by default</td>
  </tr>
</table>

The buttons of a wired headset with Apple's three-button remote work as on the original iPod. 
- one click on the center button plays or pauses
- two clicks skip to the next track
- three clicks to the previous one

The volume buttons change the volume and repeat when held. A single click waits a moment, so that double and triple clicks can be told apart. The remote does not switch the display on, and plugging in the headphones never starts playback by itself. It is on by default and can be switched off in *Settings > Playback Settings > Headset Remote Control*. Works on the iPod Classic from 2008 (120 GB) and 2009 (160 GB) - the 2007 models (80 and 160 GB) lack the controller in the headphone jack.

### Boot screen
<table width="100%">
  <tr>
    <td align="center" width="100%"><img src="GlossySlate/screenshots/boot_screen.png" alt="Boot screen" width="240"></td>
  </tr>
  <tr>
    <td align="center">The boot screen with the version below the logo</td>
  </tr>
</table>

Over the whole display with the black and white Rockbox logo in front of the background gradient of the theme. The version is written below.

### Reliability and overall performance
Glossy Slate comes with several fixes for better reliability and bugfixes in comparisson to stock Rockbox. In example:
- the file system survives a power cut or an empty battery without mixing up files, settings survive a save cut short, a damaged database, font, skin or resume file no longer stops the player, and the drive's cache is flushed on eject
- fonts load faster, and a change between light and dark keeps them loaded
- backlight fade-out is now smooth
- the battery gauge that does not jump when the charger is plugged in or out and reads 100 % after a full charge
- click-free (soundwise) switching of the sample rate
- a fix for a file system race that could put the data of one file into another one

By now 151 fixes come from Rockbox and 17 from RockWheel - see [docs/ipod6g-reliability.md](docs/ipod6g-reliability.md)


### Translatable theme
<table width="100%">
  <tr>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/translated_lock_screen_german.png" alt="Lock screen in German" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/translated_main_menu_spanish.png" alt="Main menu in Spanish" width="240"></td>
    <td align="center" width="33%"><img src="GlossySlate/screenshots/translated_usb_german.png" alt="USB screen in German" width="240"></td>
  </tr>
  <tr>
    <td align="center">Lock screen in German: "Montag, 9. November"</td>
    <td align="center">Main menu in Spanish with the count in the sidebar</td>
    <td align="center">USB screen in German</td>
  </tr>
</table>

Every text the theme draws itself (counts in the sidebar, USB screens, lock screen date, quick menu …) comes from the language files. A new skin tag `%cD` writes dates in the words and order of the language ("Monday, 9 November", "Montag, 9. November", "lunes, 9 de noviembre").
- Supported languages: German, English, English (US) and Spanish carry the new texts. Other languages show them in English.

## Installation

1. **Bootloader:** install the Rockbox bootloader for the iPod Classic as described in the [Rockbox](https://www.rockbox.org/) manual.
2. **Firmware & Theme:** Download and unzip the latest release into the root of the iPod. The release also contains the theme. Copy the contents into the iPod's `/.rockbox/` folder. On the iPod choose *Settings > Theme Settings > Browse Theme Files > glossyslate*. Light or dark: *Settings > Theme Settings > Appearance*.
3. **Music:** put music into `/Music`, podcasts into `/Podcasts/<podcast>/` and audiobooks into `/Audiobooks/<audiobook>/`, then build the database (*Main Menu > Music (hold center button) > Initialize Now*). Loading the database into RAM is recommended.

The theme follows the language set on the iPod (*Settings > General Settings > Language*).

## Building it yourself

The firmware is built like stock Rockbox, with the Rockbox ARM toolchain
(`tools/rockboxdev.sh`):

```sh
mkdir build && cd build
../tools/configure      # target: iPod Classic (ipod6g), build type: normal
make -j"$(nproc)"
make zip                # rockbox.zip
```

`tools/fstest/run.py` runs a crash test of the file system on the computer
(Python 3 and a C compiler), see `docs/ipod6g-reliability.md`.

The theme's tools in `GlossySlate/tools/` need Python 3, Pillow, NumPy, fontTools and Playwright with Chromium (the previews need only Pillow and
NumPy). Generated files are only changed through these tools; `GlossySlate/DESIGN.md` (section 8.4) describes the order of the steps.

## Credits

This work would not have been possible without these projects:

- **[Rockbox](https://github.com/Rockbox/rockbox)** – the open source firmware this fork is built on, and everyone who has worked on it over the years and did the heavy lifting by reverse engineering the hardware.
- **[adwaitapod](https://github.com/D0-0K/adwaitapod)** by D0-0K – the Rockbox theme for the iPod Classic that Glossy Slate grew out of.
- **[Rockbox Radio](https://github.com/BrankovS/Rockbox-radio)** by BrankovS – the radio plugin that plays the library as FM stations, included and adapted to the fork and the theme.
- **[Rockpod](https://github.com/nuxcodes/rockpod)** by nuxcodes – a Rockbox fork for the iPod Classic and Video that showed what a modern Rockbox on the iPod can be and was a reference for this fork; its Cover Flow is the base of the Cover Flow here.
- **[RockWheel](https://github.com/ssarkisy/RockWheel)** by ssarkisy – a Rockbox fork for the iPod Video whose fixes for the file system, the settings, the database, memory and fonts are taken over here, together with its file system crash test (`tools/fstest`).
- **[ProkBox5g](https://github.com/prokbox/prokbox5g)** by prokopto-dev – an iPod Video fork whose ordered write-back of the disk cache and safe saving of the settings RockWheel's versions follow.

The fonts are derived from Liberation Sans 2 (SIL Open Font License 1.1).

## License

- Rockbox and the changes of this fork: GNU General Public License, version 2 or later (`docs/COPYING`).
- The Glossy Slate theme (`GlossySlate/`): GNU General Public License, version 3 or later, as it builds on adwaitapod (GPL-3.0).
- The fonts in `GlossySlate/.rockbox/fonts/`: SIL Open Font License 1.1 (`GlossySlate-OFL.txt`). "Liberation" is a reserved font name, so the fonts are called GlossySlate.

iPod is a trademark of Apple Inc. This project is not affiliated with or endorsed by Apple.