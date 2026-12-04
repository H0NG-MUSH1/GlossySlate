# Reliability and speed: fixes taken from Rockbox, RockWheel and ProkBox

As of 2 December 2026. This file describes what the fork took over, from
where, what it changed on the way and what it left out on purpose.

The fork is based on Rockbox commit `41a3e60b9c` (31 October 2026). Since
then three sources had fixes for the same code:

- **Rockbox** itself (github.com/Rockbox/rockbox, `origin/master`), whose
  commits are cherry-picked with `-x`: each one names its original in the
  line "(cherry picked from commit …)".
- **RockWheel** (github.com/ssarkisy/RockWheel), a Rockbox fork for the
  iPod Video (5G). Its fixes for code all iPods share are taken over by
  hand, adapted to this fork; the commit messages name the RockWheel
  commit.
- **ProkBox5g** (github.com/prokbox/prokbox5g), another iPod Video fork. It
  replaced the skin engine, the dircache and the file browser with its own
  interface, so nothing is taken from it directly; RockWheel's ordered
  write-back and safe settings save follow its approach.

Code for the iPod Video's hardware (its second CPU core, ATA in PIO mode,
the ARC USB controller, its click wheel driver) does not apply to the
iPod Classic and is left out.

## File system and power cuts

A power cut, a reset or an empty battery could leave the FAT32 file system
in a state that cost other files their data or stopped the player:

| What | Before | Now | Source |
| --- | --- | --- | --- |
| Order of the disk cache's writes | a folder entry could reach the disk before the FAT that frees its cluster, so two files shared clusters | the FAT's sectors (both copies) go first at each commit and eviction | RockWheel `410b680e2` (after ProkBox5g) |
| Rename | the new name was written before the old one was freed: a cut left two names on one chain, and removing either freed the other's data | the old entries go first; a cut leaves the file under neither name, its clusters lost until a disk check | RockWheel `04f5c8596` |
| New folder entries | written in the cache's order: a cut could leave the folder's end mark before live entries, and the next file added there stopped the player with `panicf("Dir entry … is not free!")` | written in the folder's order; entries a cut left past the end mark are cleared first | RockWheel `9e3e92ad7` |
| Remove | long name first: a cut left the file under its 8.3 name | short entry first; FSInfo is written only when it changes | RockWheel `dd721a3ef` |
| Freeing a chain | followed the FAT wherever a damaged link led, into other files' clusters | stops at a number outside the volume and at the file's known size | RockWheel `8949949be` |
| Full volume | every failed write read the whole FAT again | known as full until a cluster is freed | RockWheel `cca17fbad` |
| Seek along a damaged chain | could read or write another file's sectors | fails with an error | RockWheel `1af33dfea` |
| Seek far into a long file | walked the chain from its start | starts from a mark kept every 64 clusters (resuming and seeking in long audiobooks) | RockWheel `374e43c5d` |
| FAT32 with a zeroed FsInfo sector | written into | refused | Rockbox `a0338697fb` |
| `open()` that fails | always reported `EBADF` | reports its own error (`ENOSPC` for a full disk) | Rockbox `62dc719762` |

The fork's own fix of the shared bounce buffers (a mutex in `transfer()`,
see [ipod6g-more-changes.md](ipod6g-more-changes.md)) is kept.

### The crash test `tools/fstest`

`tools/fstest` builds the file system of `firmware/common` for the host and
runs scenarios over a FAT32 image (renames, removes, new folders,
truncation, a full volume, damaged chains), cutting each one after each of
its writes in turn. `fatimg.py` checks what the cut left on the disk and
what the next boot wrote on it.

```sh
python3 -I tools/fstest/run.py --work /tmp/fstest
python3 -I tools/fstest/run.py --only settings,resume --work /tmp/fstest
```

It needs Python 3 and a C compiler. Results on 2 December 2026: every file
system scenario clean in all 32 runs, the same as on RockWheel's own tree;
`settings`, `settings-again`, `settings-boot` and `resume` clean as well
(see below). Known and left as it is (also in RockWheel): renamed over an
existing name, a cut at one write can leave that name twice (`dupname` in
`playlist`, `rename`, `rename-over`).

## Settings

`config.cfg` and `.resume.cfg` are saved to `.new` files, which the next
boot used to put in place unchecked: a save cut short left an empty or
half written `config.cfg`, the player came back with default settings and
theme, and one more save lost the good copy in `.old` too.

Now a save writes `.new` afresh and counts a short write or a failed close
as a failure. At boot `.new` takes the file's place only if it is whole
(not empty, ends with a line break, at most 64 KB); an empty or missing
`config.cfg` is replaced by a whole `.old`. Each name is removed before
another file takes it. (`apps/settings.c`, RockWheel `7e17ab07a`.)

Int settings read from a hand-edited `.cfg` are clamped to their range
(Rockbox `86a3bb0678`); Glossy Slate's theme files were checked and are
all in range.

The storage thread, which runs the saves at the disk's idle, has 4 KB of
stack instead of 2 KB (`firmware/storage.c`, RockWheel `ea194bd6f`).

## Database

| What | Change |
| --- | --- |
| Damaged tag files | a negative length is refused by every reader (lookup, search, the RAM cache, the build); `find_entry_disk()` no longer loops on it |
| `basename` clauses | wrote past `idxfd[]`; now use the filenames' file, as `check_clauses()` reads it |
| Damaged scan file | `database_tmp.tcd` is checked before the commit changes anything; a damaged one is dropped and made again by the next scan instead of failing every commit |
| Failed commit at boot | playback's first track waited for `readyvalid` for good; the database thread now confirms the headers then too |
| Commit and playback | a search refuses while a commit holds the read lock, instead of waiting tens of seconds on the audio thread; plays queued meanwhile stay queued until the commit is done (Rockbox `204c49b796`) |
| Rebuild speed | filing each track walked its tag's list to the end; now after the head (RockWheel `27ed7d7c3`) |
| `tagnavi.config` | a value ending in `\` read past its line |
| Menu buffer | a failed format or a missing menu left `tagtree`'s buffer pinned |
| Changed or removed files | an update that finds a changed (for example its tags edited on the iPod, or copied again) or removed file deletes its entry: the entry's seeks become its strings' hashes, for its statistics to be resurrected, and its file name stays in the filenames' file. Loading the database into RAM took that for damage, and the database stayed at "Building database… N found", after a restart too, until it was built anew. The load now passes over deleted entries |
| Load stopped by USB | a load into RAM that USB or a shutdown stopped disabled the database until the next start; it now stays usable from the disk and is loaded again after USB |

Adapted from RockWheel `b752c1817` to this fork's database with media
types; the last two rows are this fork's own (Rockbox has the same code). Left out: skipping a file whose scan crashed (needs RockWheel's
crash record), and RockWheel's handling of plays during a commit (covered
by the Rockbox commit above).

A side effect of `204c49b796`: a track that is buffered while a database
commit runs starts at its beginning, and its play is not counted, so a
podcast episode heard then stays marked as unheard.

## Memory, fonts, input and playback

| Area | Change | Source |
| --- | --- | --- |
| Memory | `buflib_allocatable()` left out a block's header, so the largest allocation failed and the player stopped with "OOM"; shrinking kept the pool marked compact; an allocation beside an unmovable block asked for a shrink of nothing for ever | RockWheel `29b0ba105`, `504e94953` |
| ROLO | `audio_hard_stop()` left the freed audio buffer marked as laid out | RockWheel `29b0ba105` |
| Fonts | a font file stayed open on four error paths; `path_bufsz` was never set, so fonts were reloaded for nothing | RockWheel `a9fca8d24` |
| Fonts | damaged `.fnt` files are refused; a glyph wider than the font's widest (zero-width space of the Adobe Helvetica fonts, Unifont's combining marks) wrote past its cache place and is cut to it; a cache holds 2 to 32766 glyphs | RockWheel `949207161` |
| Fonts, speed | the remembered glyphs of a font load from 16 KB stretches of its file, with a buffer taken only when memory is free | RockWheel `20d27393d` |
| Fonts, speed | `settings_apply_skins()` keeps the loaded fonts while it reloads the skins (`font_hold()`), so a change between light and dark doesn't read the same ten fonts again | after RockWheel `a9fca8d24` |
| Buttons | a new press was dropped while a wake-up (`BUTTON_NONE`, or `BUTTON_REDRAW` of a loaded cover or the fading scroll bar) waited in the queue; it now goes behind it (`queue_post_behind()`) | RockWheel `3abb96dd2`, with `BUTTON_REDRAW` added |
| Scroll wheel | wheel events were dropped after a context change until another button was released | Rockbox `5d33e09f7c` |
| Seeking | seeks posted while the audio thread was busy (a large cover) overran its queue; a waiting seek is now superseded | RockWheel `e8c0d882e` |
| Playback | the playing track's id3 is pinned while it loads and looked up under its mutex; a codec is not buffered twice; seek mode ends when a seek waits for the load; unused folder art goes when rebuffering; a USB disconnect while stopping is kept; PCM restarts when a channel starts as it sleeps | Rockbox `effd6cedf6`, `ec31d1cf1a`, `b433cd0d5e`, `f3999061ff`, `1c1bd84975`, `decc6181c3`, `be8d9fe1cd` |
| Playlists | locks given back on failures, track info read under the lock, a torn last line of the control file dropped at resume | Rockbox `9b1f1e9e65`, `8a1aee5c76`, `3716177b5d`, `91e1b24441`, `e9d0a21605` |
| Dircache | a gap too short for a name was searched again by each name after it (minutes of CPU); the scan stays inside the names; a folder keeps its own parent | RockWheel `f9cfb81fa`, `1af33dfea`; Rockbox `cb8d42cf9c` |
| Events | a oneshot storage callback (settings, resume point) could run twice at once or be lost | RockWheel `1af33dfea` |
| Damaged files | a skin ending in `%`, a `.resume.cfg` naming an unknown screen, a shortcut at the path limit, plugin settings lines without `:` | RockWheel `949207161` |

## iPod Classic 6G hardware

| Change | Source |
| --- | --- |
| The drive's power is cut only after its cache flush completed | Rockbox `94313491ab` |
| ATA transfer start and end wait up to 2 s (were 0.5 and 0.1 s) | Rockbox `7c05f36b9f`, `58fc3a45f4` |
| The drive's write cache is flushed on USB eject, at shutdown and before ROLO; over USB the drive reports a write cache and handles SYNCHRONIZE CACHE, so ejecting may take a moment longer | Rockbox `7fc6775be5`, `1f9487aa15` |
| USB storage checks the host's LUN and transfer range | Rockbox `13a0ac9a81`, `bfea54e083` |
| The iAP session ends when a dock accessory is removed | Rockbox `a13aaaf5f1` |

## Codecs and metadata

From Rockbox: ALAC keeps the low bytes of 24-bit samples and refuses
damaged frames, with ARM assembly for its predictor and Rice decoding;
FLAC decodes 32-bit files and 7.1 (to stereo), resyncs after a bad frame,
sizes its buffers by the stream and decodes large Rice parameters in ARM
assembly; libfaad no longer clears 20 KB per frame; MP4 trims only an
encoder-delay-sized first chapter (audiobooks with chapters lost their
start), seeks in 64 bits and stops on atoms too small for their header;
WavPack downmixes multichannel files; Opus is built with -O2; JPEG covers
with a truncated picture, bad Huffman tables or a zero sampling factor are
refused; FLAC prefers a JPEG front cover; ID3 finds unsynchronised
pictures. From RockWheel: an MP3 whose lead-in is exactly a frame long no
longer plays silent (`3a9f3e120`).

## Chapters

Chapters of MP4 files (Nero `chpl` and Apple chapter tracks, as in `.m4b`
audiobooks) and ID3v2 chapters (`CHAP`, as in many podcasts) are read as
an embedded cuesheet (Rockbox `bb370f9504`, `f85b43398e`, `c2ade1451f`
and the fixes after them). Like other cuesheets they are used only with
*Settings › Playback Settings › Cuesheet Support* on, which is off by
default. See [ipod6g-podcasts-audiobooks.md](ipod6g-podcasts-audiobooks.md).

## Skins and lists

| Change | Effect on Glossy Slate |
| --- | --- |
| On a full refresh every conditional draws its branch, not only those whose value changed (Rockbox `c9cdedfb93`) | none: Glossy Slate has no conditionals in the default viewport |
| The whole album art box is cleared when a `%Cd` branch goes (Rockbox `0b341c70c6`), here only for art drawn without effects | none: Glossy Slate's covers are drawn with tilt and reflection, past the box, and cleared by their own code |
| The list separator restores the foreground it found (Rockbox `3dc105a54a`) | none: Glossy Slate uses no list separator |
| The progress bar image's fields are all initialised (Rockbox `8cab900fbe`) | none |

## Accessories (iAP)

75 Rockbox commits for accessories on the dock connector and over USB:
buffer overruns on long tags, a lockup when an accessory selects a
playlist, volume scaling and notifications, Restore on Exit, the remote
tuner. They change nothing without an accessory. Where they mention
"repeat shuffled", this fork has no such mode.

## Left out on purpose

| What | Why |
| --- | --- |
| A larger disk cache (RockWheel `460a1fec0`, 256 entries) | on the iPod 6G a cache entry holds a 4 KB sector; the 64 entries (256 KB) hold 16 clusters of a FAT32 volume with 16 KB clusters already. The change would cost 768 KB of RAM for little |
| LCD double buffer, rotation, video interface (Rockbox `9ff11fe357`) | enabled for the iPod Nano 4G only; for the 6G it changes nothing, but collides with the night mode's colour copy in `lcd_update_rect()` |
| Skipping files whose scan crashed (RockWheel `b752c1817`) | needs RockWheel's crash record in memory |
| Reopening a font only if its file is unchanged after USB (RockWheel `949207161`) | the glyph width limit already keeps a replaced font from writing past its cache |
| GPT fixes, playlist size caps, the database menu editor, talk clips on by default, shortcut changes (Rockbox) | other targets, or new features and defaults rather than fixes |
| A full queue dropping its oldest event (RockWheel `519271c24`) | changes the kernel's behaviour for every queue |
| RockWheel's iTunes sync, Cover Flow, EQ presets and UI | features of RockWheel itself |

## Keeping up with Rockbox

New Rockbox fixes are taken with `git cherry-pick -x <commit>` from
`origin/master`. Before that, `git log --oneline --cherry-mark` shows
which are taken already. Files this fork changed a lot (`apps/tagcache.c`,
`apps/gui/skin_engine/skin_render.c`, `firmware/target/arm/s5l8702/lcd-s5l8702.c`,
`firmware/common/fat.c`) need the most care; `tools/fstest` checks the
file system after a change.
