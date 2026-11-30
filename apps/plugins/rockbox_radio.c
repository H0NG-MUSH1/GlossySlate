/* SPDX-License-Identifier: GPL-2.0-or-later */
/***************************************************************************
 * Rockbox Radio: plays the library like an FM radio with three stations.
 *
 * Rockbox Radio 0.1.0 by BrankovS, https://github.com/BrankovS/Rockbox-radio
 * (commit 2dbc8a9 of 26 November 2026). Taken into the fork for the iPod
 * Classic 6G (docs/ipod6g-radio.md):
 *  - built from source with the plugin API of the fork (the release binary
 *    was built for API 273),
 *  - every text from the language files (LANG_RBRADIO_*); only the names
 *    of the stations stay English,
 *  - with GlossySlate the look of the theme (GlossySlate/DESIGN.md 5.15):
 *    the theme's status bar, the tuner from the parts in
 *    .rockbox/wps/<status bar skin>/radio/, the menus as lists of the fork
 *    with the sidebar; without the parts (another theme) the screens of
 *    0.1.0,
 *  - the screen is drawn only where something changed; long texts scroll
 *    with the scrolling engine (the user's scroll settings),
 *  - keys through a key map of its own (get_custom_action()), so the status
 *    bar keeps updating,
 *  - the catalog is written in blocks, with the CPU boosted while it is
 *    read.
 * The stations (catalog, queues, choice of the tracks, settings) work as in
 * 0.1.0.
 ***************************************************************************/
#include "plugin.h"

#define BATCH_SIZE 24
#define MAX_DELAY 30
/* a text of the language files */
#define TXT(id) ((const char *)rb->str(id))
#define RADIO_DIR PLUGIN_APPS_DATA_DIR "/rockbox-radio"
#define CONFIG_PATH RADIO_DIR "/settings"
#define CATALOG_PATH RADIO_DIR "/catalog.tmp"
/* colours of the screens of 0.1.0 (other themes) */
#define HEADER LCD_RGBPACK(12, 21, 20)
#define BLACK LCD_RGBPACK(5, 12, 11)
#define GREEN LCD_RGBPACK(130, 239, 164)
#define AMBER LCD_RGBPACK(255, 184, 86)
#define PALE LCD_RGBPACK(223, 240, 217)
#define DIM LCD_RGBPACK(121, 159, 145)
#define LINE LCD_RGBPACK(39, 76, 61)

enum band { RANDOM_FM, ERA_70, ERA_80, ERA_90, ERA_00, ERA_10, NINETIES, BAND_COUNT };
enum radio_screen { RADIO, STATIONS, ERAS, SETTINGS };
enum setting {
    SURPRISE, DELAY_MIN, DELAY_MAX, RANDOM_POSITION, REMEMBER, FULL_CYCLE,
    DIFFERENT_ARTIST, SAVED_BAND, SAVED_ERA, SETTING_COUNT
};

/* the names of the stations are not translated (DESIGN.md 5.15); the
 * frequencies (tenths of MHz) are only for show */
static const char *const station_label[] = {"Random FM", "Custom Era FM", "90s & 00s FM"};
static const short station_freq[] = {879, 935, 999};
static const int era_label[] = {
    LANG_RBRADIO_1970S, LANG_RBRADIO_1980S, LANG_RBRADIO_1990S,
    LANG_RBRADIO_2000S, LANG_RBRADIO_2010S
};
static const int setting_label[] = {
    LANG_RBRADIO_SURPRISE, LANG_RBRADIO_EARLIEST, LANG_RBRADIO_LATEST,
    LANG_RBRADIO_RANDOM_SEEK, LANG_RBRADIO_LAST_STATION,
    LANG_RBRADIO_FULL_CYCLE, LANG_RBRADIO_MIX_ARTISTS
};
static const char *const queue_files[] = {"queue-a.m3u8", "queue-b.m3u8"};
static const uint8_t defaults[] = {1, 0, 8, 0, 1, 1, 1, RANDOM_FM, ERA_90};
static uint8_t settings[SETTING_COUNT];

struct library_track {
    uint32_t offset;
    uint32_t artist;
    uint8_t bands;
    uint8_t played;
};

struct station_queue {
    uint16_t track[BATCH_SIZE];
    int length;
    int next;
    int last;
    int failed_batches;
};

static struct station_queue queues[BAND_COUNT];
static struct library_track *library;
static uint16_t *candidates;
static unsigned int capacity, library_count;
static int catalog = -1;
static struct tagcache_search search;
static struct mp3entry probe;
static bool catalog_ready;
static bool usb;
static bool dirty;
static bool repeat_overridden;
static int saved_repeat;
static int active = -1;
static int pending = -1;
static bool pending_surprise;
static long tune_deadline;
static long play_deadline;
static bool batch_has_played;
static int position;
static enum radio_screen screen;
static int selected;
static int message = -1;                /* LANG_RBRADIO_* of the notice, -1 none */
static long message_until;
static uint32_t random_state;
static char path[MAX_PATH];
static char title[MAX_PATH], artist[MAX_PATH], album[MAX_PATH], now_path[MAX_PATH];
static unsigned long elapsed, duration;
static int year;
static long track_since;
static unsigned int track_serial;       /* changes with every new track */

/* the catalog is written in blocks: one write() per track was one call
 * into the file system per track of the library */
static char catalog_buf[4096];
static size_t catalog_fill;

#ifdef IPOD_6G
#define GS_NEEDLE_FRAME_TICKS MAX(1, HZ / 50)
static bool gs_active;                  /* the GlossySlate look is on */
static void gs_tuning_step(bool indexing);
static void gs_suspend(void);
static int gs_needle_x(int f10);
static long gs_needle_travel_ticks(int distance);
static int gs_shown_needle_x = -1;
static long gs_shown_needle_tick;
static bool gs_sweep_right;
static bool needle_arriving;
static bool needle_turn_pending;
static int needle_from_x, needle_to_x, needle_final_x;
static int needle_direction, needle_first_distance;
static long needle_arrival_tick, needle_arrival_ticks, needle_turn_ticks;
static long tuning_pulse_tick;
static int deferred_index;
static unsigned long deferred_start;
#endif

static uint32_t random_number(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static unsigned int pick(unsigned int count)
{
    return random_number() % count;
}

static void load_settings(void)
{
    uint8_t data[4 + SETTING_COUNT];
    rb->memcpy(settings, defaults, sizeof(settings));
    int fd = rb->open(CONFIG_PATH, O_RDONLY);

    if (fd < 0)
        return;
    ssize_t size = rb->read(fd, data, sizeof(data));
    rb->close(fd);
    if (size != sizeof(data) || rb->memcmp(data, "RBR1", 4))
        return;

    for (int i = 0; i < SETTING_COUNT; ++i)
    {
        int value = data[4 + i];
        if (i == DELAY_MIN || i == DELAY_MAX)
            settings[i] = MIN(value, MAX_DELAY);
        else if (i == SAVED_BAND && value < BAND_COUNT)
            settings[i] = value;
        else if (i == SAVED_ERA && value >= ERA_70 && value <= ERA_10)
            settings[i] = value;
        else if (i < SAVED_BAND && value <= 1)
            settings[i] = value;
    }
    settings[DELAY_MAX] = MAX(settings[DELAY_MAX], settings[DELAY_MIN]);
}

static bool save_settings(void)
{
    if (!dirty)
        return true;
    uint8_t data[4 + SETTING_COUNT];
    rb->memcpy(data, "RBR1", 4);
    rb->memcpy(data + 4, settings, sizeof(settings));

    int fd = rb->open(CONFIG_PATH ".tmp", O_CREAT | O_TRUNC | O_WRONLY, 0666);
    if (fd < 0)
        return false;
    bool ok = rb->write(fd, data, sizeof(data)) == sizeof(data);
    if (rb->close(fd) < 0)
        ok = false;
    if (ok && rb->rename(CONFIG_PATH ".tmp", CONFIG_PATH) == 0)
    {
        dirty = false;
        return true;
    }
    rb->remove(CONFIG_PATH ".tmp");
    return false;
}

static void notice(int id)
{
    message = id;
    message_until = *rb->current_tick + 5 * HZ;
}

static void restore_repeat(void)
{
    if (repeat_overridden)
    {
        rb->global_settings->repeat_mode = saved_repeat;
        repeat_overridden = false;
    }
}

static void flush_radio(void *unused)
{
    (void)unused;
#ifdef IPOD_6G
    /* before the USB screen: nothing of the radio may draw over it */
    gs_suspend();
#endif
    save_settings();
    restore_repeat();
    if (catalog >= 0)
    {
        rb->close(catalog);
        catalog = -1;
        rb->remove(CATALOG_PATH);
    }
}

static void handle_usb(long button)
{
    usb = rb->default_event_handler_ex(button, flush_radio, NULL)
        == SYS_USB_CONNECTED;
}

static bool is_era(int band)
{
    return band >= ERA_70 && band <= ERA_10;
}

/* 0 Random FM, 1 Custom Era FM, 2 90s & 00s FM */
static int station_of(int band)
{
    return band == NINETIES ? 2 : is_era(band) ? 1 : 0;
}

static const char *station_for(int band)
{
    return station_label[station_of(band)];
}

/* "87,9 MHz" with the decimal separator of the language */
static void format_mhz(char *buf, size_t size, int f10)
{
    rb->snprintf(buf, size, "%d%s%d MHz", f10 / 10,
                 TXT(LANG_DECIMAL_SEPARATOR), f10 % 10);
}

/* the band shown on the tuner */
static int shown_band(void)
{
    if (pending >= 0)
        return pending;
    if (active >= 0)
        return active;
    return settings[REMEMBER] ? settings[SAVED_BAND] : RANDOM_FM;
}

/* ---------------------------------------------------------------- keys */

/* The keys of 0.1.0, through get_custom_action(): its call keeps the status
 * bar of the theme up to date, and the wheel steps carry their speed
 * (lists accelerate). Left and right are the settings' dec/inc. */
static const struct button_mapping radio_keys[] = {
    { ACTION_STD_PREV,            BUTTON_SCROLL_BACK,                BUTTON_NONE },
    { ACTION_STD_PREVREPEAT,      BUTTON_SCROLL_BACK|BUTTON_REPEAT,  BUTTON_NONE },
    { ACTION_STD_NEXT,            BUTTON_SCROLL_FWD,                 BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT,      BUTTON_SCROLL_FWD|BUTTON_REPEAT,   BUTTON_NONE },
    { ACTION_STD_OK,              BUTTON_SELECT,                     BUTTON_NONE },
    { ACTION_STD_CANCEL,          BUTTON_MENU,                       BUTTON_NONE },
    { ACTION_WPS_PLAY,            BUTTON_PLAY,                       BUTTON_NONE },
    { ACTION_SETTINGS_DEC,        BUTTON_LEFT,                       BUTTON_NONE },
    { ACTION_SETTINGS_DECREPEAT,  BUTTON_LEFT|BUTTON_REPEAT,         BUTTON_NONE },
    { ACTION_SETTINGS_INC,        BUTTON_RIGHT,                      BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT,  BUTTON_RIGHT|BUTTON_REPEAT,        BUTTON_NONE },
    LAST_ITEM_IN_LIST
};

static const struct button_mapping *radio_key_map(int context)
{
    (void)context;
    return radio_keys;
}

static int get_key(int timeout)
{
    return rb->get_custom_action(CONTEXT_PLUGIN, timeout, radio_key_map);
}

/* ------------------------------------------------- screens of 0.1.0 */

static void label(int x, int y, unsigned color, const char *str)
{
    rb->lcd_set_foreground(color);
    rb->lcd_putsxy(x, y, str);
}

static void rule(int y)
{
    rb->lcd_set_foreground(LINE);
    rb->lcd_hline(16, 303, y);
}

static void frame(const char *heading)
{
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->lcd_setfont(FONT_SYSFIXED);
    rb->lcd_set_background(BLACK);
    rb->lcd_clear_display();
    rb->lcd_set_foreground(HEADER);
    rb->lcd_fillrect(0, 0, LCD_WIDTH, 31);
    label(16, 11, GREEN, "ROCKBOX RADIO");
    label(208, 11, DIM, heading);
    rule(31);
    rule(216);
}

static void classic_tuning(bool indexing)
{
    unsigned int phase = (unsigned long)*rb->current_tick / (HZ / 12);
    char count[48];
    frame("TUNER");
    label(24, 63, GREEN, station_for(pending));
    if (is_era(pending))
        label(24, 80, DIM, TXT(era_label[pending - ERA_70]));
    label(24, 110, AMBER, TXT(indexing ? LANG_RBRADIO_INDEXING : LANG_RBRADIO_TUNING));
    if (indexing)
    {
        rb->snprintf(count, sizeof(count), "%u %s", library_count,
                     TXT(LANG_RBRADIO_TRACKS_READ));
        label(24, 126, PALE, count);
    }
    int marker = phase % 38;
    for (int i = 0; i < 38; ++i)
    {
        rb->lcd_set_foreground(i == marker ? AMBER : i % 5 == 0 ? GREEN : LINE);
        rb->lcd_fillrect(24 + 7 * i, 151, 2, i % 5 == 0 ? 18 : 11);
    }
    label(16, 224, DIM, "MENU  Cancel");
    rb->lcd_update();
}

static void draw_tuning(bool indexing)
{
#ifdef IPOD_6G
    if (gs_active)
    {
        gs_tuning_step(indexing);
        return;
    }
#endif
    classic_tuning(indexing);
}

static void tuning_pulse(void)
{
#ifdef IPOD_6G
    if (gs_active && pending >= 0 &&
        !TIME_BEFORE(*rb->current_tick,
                     tuning_pulse_tick + GS_NEEDLE_FRAME_TICKS))
    {
        draw_tuning(false);
        tuning_pulse_tick = *rb->current_tick;
    }
#endif
}

/* ------------------------------------------------------------ catalog */

static uint32_t artist_key(const char *tag)
{
    if (!tag[0] || !rb->strcmp(tag, UNTAGGED))
        return 0;

    uint32_t key = 2166136261u;
    while (*tag)
    {
        unsigned char c = *tag++;
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        key = (key ^ c) * 16777619u;
    }
    return key ? key : 1;
}

static uint8_t track_bands(long release_year)
{
    uint8_t bands = 1u << RANDOM_FM;
    if (release_year >= 1970 && release_year <= 2019)
        bands |= 1u << (ERA_70 + (release_year - 1970) / 10);
    if (release_year >= 1990 && release_year <= 2009)
        bands |= 1u << NINETIES;
    return bands;
}

static void discard_catalog(void)
{
    if (catalog >= 0)
        rb->close(catalog);
    catalog = -1;
    rb->remove(CATALOG_PATH);
    library_count = 0;
    catalog_fill = 0;
}

static bool catalog_flush(void)
{
    bool ok = !catalog_fill ||
        rb->write(catalog, catalog_buf, catalog_fill) == (ssize_t)catalog_fill;
    catalog_fill = 0;
    return ok;
}

static bool catalog_write(const char *data, size_t size)
{
    if (catalog_fill + size > sizeof(catalog_buf) && !catalog_flush())
        return false;
    rb->memcpy(catalog_buf + catalog_fill, data, size);
    catalog_fill += size;
    return true;
}

/* The database search returns music only: in the fork the search of a
 * plugin returns one media type, music unless it asks for another
 * (docs/ipod6g-database-media-types.md), so podcasts and audiobooks are
 * never played as music. */
static bool read_catalog(void)
{
    char filename[TAGCACHE_BUFSZ], tag[TAGCACHE_BUFSZ];
    uint32_t offset = 0;
    bool ok = true;

    if (!rb->tagcache_get_stat()->ready || !rb->tagcache_search(&search, tag_filename))
    {
        rb->tagcache_search_finish(&search);
        notice(LANG_RBRADIO_NO_DATABASE);
        return false;
    }

    catalog = rb->open(CATALOG_PATH, O_CREAT | O_TRUNC | O_RDWR, 0666);
    if (catalog < 0)
    {
        rb->tagcache_search_finish(&search);
        notice(LANG_RBRADIO_NO_DATA);
        return false;
    }
    catalog_fill = 0;

    long refresh = *rb->current_tick;
    while (rb->tagcache_get_next(&search, filename, sizeof(filename)))
    {
        if (!TIME_BEFORE(*rb->current_tick, refresh))
        {
            draw_tuning(true);
            int interval = HZ / 8;
#ifdef IPOD_6G
            if (gs_active)
                interval = GS_NEEDLE_FRAME_TICKS;
#endif
            refresh = *rb->current_tick + interval;
            int action = get_key(TIMEOUT_NOBLOCK);
            if (action == ACTION_STD_CANCEL || action == SYS_USB_CONNECTED)
            {
                rb->tagcache_search_finish(&search);
                discard_catalog();
                if (action == SYS_USB_CONNECTED)
                    handle_usb(action);
                return false;
            }
            rb->yield();
        }

        size_t size = rb->strlen(filename) + 1;
        if (filename[0] != '/' || size > MAX_PATH ||
            rb->strchr(filename, '\n') || rb->strchr(filename, '\r'))
            continue;
        if (library_count == capacity)
        {
            notice(LANG_RBRADIO_CAPACITY);
            ok = false;
            break;
        }

        long release_year = rb->tagcache_get_numeric(&search, tag_year);
        bool tagged = rb->tagcache_retrieve(&search, search.idx_id, tag_artist,
                                           tag, sizeof(tag));
        if (!catalog_write(filename, size))
        {
            notice(LANG_RBRADIO_NO_CATALOG);
            ok = false;
            break;
        }
        library[library_count++] = (struct library_track) {
            offset, tagged ? artist_key(tag) : 0, track_bands(release_year), 0
        };
        offset += size;
    }
    rb->tagcache_search_finish(&search);
    if (ok && !catalog_flush())
    {
        notice(LANG_RBRADIO_NO_CATALOG);
        ok = false;
    }

    if (!ok || !library_count)
    {
        if (ok)
            notice(LANG_RBRADIO_NO_MUSIC);
        discard_catalog();
        return false;
    }
    catalog_ready = true;
    return true;
}

static bool build_catalog(void)
{
    if (catalog_ready)
        return true;
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    /* once per start of the radio: the sooner it is done, the better */
    rb->cpu_boost(true);
#endif
    bool ok = read_catalog();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    return ok;
}

static bool read_path(int track)
{
    off_t offset = library[track].offset;
    if (rb->lseek(catalog, offset, SEEK_SET) != offset)
        return false;
    ssize_t count = rb->read(catalog, path, sizeof(path));
    return count > 0 && rb->memchr(path, '\0', count) != NULL;
}

static unsigned int collect(uint8_t mask, bool reset)
{
    unsigned int count = 0;
    for (unsigned int i = 0; i < library_count; ++i)
    {
        if ((i & 511) == 0)
            tuning_pulse();
        if (reset)
            library[i].played &= ~mask;
        if ((library[i].bands & mask) && !(library[i].played & mask))
            candidates[count++] = i;
    }
    return count;
}

static unsigned int candidate_at(unsigned int count, int last)
{
    unsigned int start = pick(count);
    if (last < 0 || count == 1)
        return start;

    uint32_t previous = settings[DIFFERENT_ARTIST] ? library[last].artist : 0;
    if (candidates[start] != last &&
        (!previous || library[candidates[start]].artist != previous))
        return start;

    unsigned int fallback = start, preferred = start;
    unsigned int alternatives = 0, different = 0;
    for (unsigned int pos = 0; pos < count; ++pos)
    {
        if ((pos & 511) == 0)
            tuning_pulse();
        int track = candidates[pos];
        if (track == last)
            continue;
        if (pick(++alternatives) == 0)
            fallback = pos;
        if ((!previous || library[track].artist != previous) &&
            pick(++different) == 0)
            preferred = pos;
    }
    return different ? preferred : fallback;
}

static bool fill_queue(int band)
{
    struct station_queue *queue = &queues[band];
    uint8_t mask = 1u << band;
    queue->length = queue->next = 0;
    int last = queue->last;
    int limit = MIN(BATCH_SIZE, rb->global_settings->max_files_in_playlist);
    bool reset = !settings[FULL_CYCLE];

    for (;;)
    {
        unsigned int count = collect(mask, reset);
        while (count && queue->length < limit)
        {
            unsigned int pos = candidate_at(count, last);
            int track = candidates[pos];
            candidates[pos] = candidates[--count];

            if (!read_path(track) || !rb->file_exists(path))
            {
                library[track].bands = 0;
                tuning_pulse();
                continue;
            }
            queue->track[queue->length++] = track;
            library[track].played |= mask;
            last = track;
            tuning_pulse();
        }
        if (queue->length || reset)
            return queue->length > 0;
        reset = true;
    }
}

/* ----------------------------------------------------------- playback */

static void remember_position(void)
{
    if (active >= 0 && position >= 0)
    {
        struct station_queue *queue = &queues[active];
        queue->last = queue->track[position];
        queue->next = position + 1;
    }
}

static void clear_track(void)
{
    now_path[0] = '\0';
    elapsed = duration = 0;
    year = 0;
}

static unsigned long random_elapsed(int track)
{
    if (!settings[RANDOM_POSITION] || !read_path(track))
        return 0;
    int fd = rb->open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    bool valid = rb->get_metadata(&probe, fd, path);
    rb->close(fd);
    if (!valid || probe.length < 10000)
        return 0;

    /* Resume by time. Keep at least 10% at each end and avoid overflow. */
    return (probe.length / 100) * (10 + pick(81));
}

static void start_at(int index, unsigned long start)
{
    position = index;
    clear_track();
    play_deadline = *rb->current_tick + 8 * HZ;
    rb->playlist_start(index, start, 0);
}

static bool load_queue(int band, bool surprise, bool defer_playback)
{
#ifndef IPOD_6G
    (void)defer_playback;
#endif
    struct station_queue *queue = &queues[band];
    unsigned long start = 0;
    if (queue->next >= queue->length && !fill_queue(band))
    {
        notice(band == RANDOM_FM ? LANG_RBRADIO_NO_TRACKS :
                                   LANG_RBRADIO_NO_ERA_TRACKS);
        return false;
    }

    /* Write to the file the core is not using. Its current playlist may
       still be playing after a previous Radio session. */
    const struct playlist_info *current = rb->playlist_get_current();
    const char *file = queue_files[0];
    if (!rb->strcmp(current->filename, RADIO_DIR "/queue-a.m3u8"))
        file = queue_files[1];

    char list_path[MAX_PATH];
    rb->snprintf(list_path, sizeof(list_path), RADIO_DIR "/%s", file);
    int fd = rb->open(list_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
    {
        notice(LANG_RBRADIO_NO_QUEUE);
        return false;
    }

    /* Reuse the catalog's completed write buffer: one write per path could
     * keep the tuner still while the disk handled the whole queue. */
    bool ok = true;
    size_t list_fill = 0;
    for (int i = 0; i < queue->length; ++i)
    {
        if (!read_path(queue->track[i]))
        {
            ok = false;
            break;
        }
        size_t length = rb->strlen(path);
        if (list_fill + length + 1 > sizeof(catalog_buf))
        {
            if (rb->write(fd, catalog_buf, list_fill) != (ssize_t)list_fill)
            {
                ok = false;
                break;
            }
            list_fill = 0;
        }
        rb->memcpy(catalog_buf + list_fill, path, length);
        list_fill += length;
        catalog_buf[list_fill++] = '\n';
        tuning_pulse();
    }
    if (ok && list_fill && rb->write(fd, catalog_buf, list_fill) != (ssize_t)list_fill)
        ok = false;
    if (rb->close(fd) < 0)
        ok = false;
    tuning_pulse();
    if (!ok)
    {
        notice(LANG_RBRADIO_NO_QUEUE);
        return false;
    }
    if (surprise)
        start = random_elapsed(queue->track[queue->next]);

    rb->audio_stop();
    tuning_pulse();
    if (!repeat_overridden)
    {
        saved_repeat = rb->global_settings->repeat_mode;
        repeat_overridden = true;
        rb->global_settings->repeat_mode = REPEAT_OFF;
    }
    if (rb->playlist_create(RADIO_DIR, file) < 0 ||
        rb->playlist_amount() != queue->length)
    {
        active = -1;
        clear_track();
        restore_repeat();
        notice(LANG_RBRADIO_QUEUE_FAILED);
        return false;
    }
    tuning_pulse();

    active = band;
    batch_has_played = false;
    message = -1;
#ifdef IPOD_6G
    if (defer_playback)
    {
        deferred_index = queue->next;
        deferred_start = start;
    }
    else
#endif
        start_at(queue->next, start);
    return true;
}

static void begin_tune(int band, bool surprise)
{
    screen = RADIO;
    pending = band;
#ifdef IPOD_6G
    needle_arriving = false;
#endif
    pending_surprise = surprise;
    unsigned int delay = surprise ? settings[DELAY_MIN] +
        pick(settings[DELAY_MAX] - settings[DELAY_MIN] + 1) : 0;
    tune_deadline = *rb->current_tick + delay * HZ;
    message = -1;
}

static void tune(void)
{
#ifdef IPOD_6G
    if (needle_arriving)
    {
        if (TIME_BEFORE(*rb->current_tick,
                        needle_arrival_tick + needle_arrival_ticks))
            return;
        /* Put the needle on the station before playback starts. */
        draw_tuning(false);
        needle_arriving = false;
        pending = -1;
        start_at(deferred_index, deferred_start);
        if (!save_settings())
            notice(LANG_RBRADIO_NOT_SAVED);
        return;
    }
#endif
    if (!build_catalog())
    {
        pending = -1;
        return;
    }
    if (TIME_BEFORE(*rb->current_tick, tune_deadline))
        return;

    int band = pending;
    if (band == active)
    {
        pending = -1;
        return;
    }
    draw_tuning(false);
#ifdef IPOD_6G
    tuning_pulse_tick = *rb->current_tick;
#endif
    if (is_era(band))
    {
        settings[SAVED_ERA] = band;
        dirty = true;
    }
    remember_position();
    queues[band].failed_batches = 0;
    bool loaded = load_queue(band, pending_surprise,
#ifdef IPOD_6G
                   gs_active
#else
                   false
#endif
                   );
    if (loaded)
    {
        settings[SAVED_BAND] = band;
        dirty = true;
    }
#ifdef IPOD_6G
    if (loaded && gs_active)
    {
        /* Finish loading on a current sweep frame. The arrival starts
         * at that exact position and keeps the same speed. */
        draw_tuning(false);
        needle_from_x = gs_shown_needle_x;
        needle_final_x = gs_needle_x(station_freq[station_of(band)]);
        if (needle_from_x < 0)
            needle_from_x = needle_final_x;
        needle_direction = gs_sweep_right ? 1 : -1;
        bool target_ahead = gs_sweep_right ?
                            needle_final_x >= needle_from_x :
                            needle_final_x <= needle_from_x;
        needle_to_x = target_ahead ? needle_final_x :
                      (gs_sweep_right ? 294 : 26);
        needle_turn_pending = needle_to_x != needle_final_x;
        needle_first_distance = needle_to_x - needle_from_x;
        if (needle_first_distance < 0)
            needle_first_distance = -needle_first_distance;
        int total_distance = needle_first_distance;
        if (needle_turn_pending)
        {
            int second_distance = needle_final_x - needle_to_x;
            total_distance += second_distance < 0 ?
                              -second_distance : second_distance;
        }
        needle_turn_ticks = needle_first_distance ?
                            gs_needle_travel_ticks(needle_first_distance) : 0;
        if (total_distance)
        {
            needle_arrival_ticks = gs_needle_travel_ticks(total_distance);
            needle_arrival_tick = *rb->current_tick;
            needle_arriving = true;
        }
        else
            start_at(deferred_index, deferred_start);
    }
#endif
#ifdef IPOD_6G
    if (!needle_arriving)
#endif
    {
        pending = -1;
        if (!save_settings())
            notice(LANG_RBRADIO_NOT_SAVED);
    }
}

static const char *track_basename(const char *name)
{
    const char *slash = rb->strrchr(name, '/');
    return slash ? slash + 1 : name;
}

static const char *tag_or(const char *value, const char *fallback)
{
    return value && *value ? value : fallback;
}

static void capture_track(void)
{
    struct mp3entry *id3 = rb->audio_current_track();
    if (!id3 || !id3->path[0])
        return;

    struct station_queue *queue = &queues[active];
    int index = rb->playlist_get_display_index() - 1;
    if (index < 0 || index >= queue->length)
        return;
    if (index != position || rb->strcmp(now_path, id3->path))
    {
        /* without tags as in the database */
        const char *untagged = TXT(LANG_TAGNAVI_UNTAGGED);
        position = index;
        rb->strlcpy(now_path, id3->path, sizeof(now_path));
        rb->strlcpy(title, tag_or(id3->title, track_basename(now_path)), sizeof(title));
        rb->strlcpy(artist, tag_or(id3->artist, untagged), sizeof(artist));
        rb->strlcpy(album, tag_or(id3->album, untagged), sizeof(album));
        year = id3->year;
        track_since = *rb->current_tick;
        track_serial++;
    }
    elapsed = id3->elapsed;
    duration = id3->length;
    batch_has_played = true;
    queue->failed_batches = 0;
}

static void leave_station(int reason)
{
    active = -1;
    clear_track();
    restore_repeat();
    if (reason >= 0)
        notice(reason);
}

static void advance_batch(void)
{
    int band = active;
    struct station_queue *queue = &queues[band];
    remember_position();
    queue->next = queue->length;
    if (!load_queue(band, false, false))
        leave_station(-1);
}

static void poll_audio(void)
{
#ifdef IPOD_6G
    if (needle_arriving)
        return;
#endif
    if (active < 0)
        return;

    int status = rb->audio_status();
    if (status & AUDIO_STATUS_PLAY)
    {
        capture_track();
        if (now_path[0] || (status & AUDIO_STATUS_PAUSE) ||
            TIME_BEFORE(*rb->current_tick, play_deadline))
            return;
    }
    else if (TIME_BEFORE(*rb->current_tick, play_deadline) && !now_path[0])
        return;

    struct station_queue *queue = &queues[active];
    int index = rb->playlist_get_display_index() - 1;
    position = MAX(position, MIN(index, queue->length - 1));
    if (position + 1 < queue->length)
    {
        start_at(position + 1, 0);
        return;
    }
    if (!batch_has_played && ++queue->failed_batches >= 2)
    {
        rb->audio_stop();
        queue->next = queue->length;
        leave_station(LANG_RBRADIO_PLAY_FAILED);
        return;
    }
    advance_batch();
}

/* ------------------------------------------- screens of 0.1.0, cont. */

static void draw_track(int y, unsigned color, const char *value)
{
    struct viewport vp;
    rb->viewport_set_defaults(&vp, SCREEN_MAIN);
    vp.x = 24;
    vp.y = y;
    vp.width = 272;
    vp.height = 12;
    vp.font = FONT_SYSFIXED;
    vp.drawmode = DRMODE_SOLID;
    vp.fg_pattern = color;
    vp.bg_pattern = BLACK;
    rb->lcd_set_viewport(&vp);
    int width;
    rb->lcd_getstringsize(value, &width, NULL);
    int offset = 0;
    long age = *rb->current_tick - track_since;
    if (width > vp.width && age > HZ)
    {
        int end = width - vp.width;
        offset = ((age - HZ) / (HZ / 16)) % (2 * end + 32);
        offset = MIN(offset, MAX(0, 2 * end + 32 - offset));
        offset = MIN(offset, end);
    }
    rb->lcd_putsxy(-offset, 0, value);
    rb->lcd_set_viewport(NULL);
}

static void classic_radio(void)
{
    int band = shown_band();
    bool paused = active >= 0 && (rb->audio_status() & AUDIO_STATUS_PAUSE);
    bool playing = active >= 0 && now_path[0] && !paused;
    char frequency[16];
    format_mhz(frequency, sizeof(frequency), station_freq[station_of(band)]);
    frame("FM RECEIVER");
    rb->lcd_set_foreground(HEADER);
    rb->lcd_fillrect(16, 42, 288, 39);
    label(24, 48, GREEN, station_for(band));
    label(24, 63, DIM, is_era(band) ? TXT(era_label[band - ERA_70]) : frequency);
    label(238, 48, AMBER, TXT(playing ? LANG_RBRADIO_ON_AIR :
                                  paused ? LANG_RBRADIO_PAUSED :
                                  active >= 0 ? LANG_RBRADIO_LOADING :
                                  LANG_RBRADIO_STANDBY));
    if (is_era(band))
        label(238, 63, DIM, frequency);

    if (message >= 0)
    {
        label(24, 101, AMBER, TXT(message));
        if (active < 0)
            label(24, 120, DIM, TXT(LANG_RBRADIO_HINT_SELECT));
    }
    else if (now_path[0])
    {
        draw_track(105, PALE, title);
        draw_track(120, GREEN, artist);
        draw_track(135, DIM, album);
    }
    else
    {
        label(24, 101, DIM, TXT(active >= 0 ? LANG_RBRADIO_WAITING :
                                                  LANG_RBRADIO_HINT_SELECT));
    }

    unsigned int phase = (unsigned long)*rb->current_tick / (HZ / 12);
    for (int i = 0; i < 24; ++i)
    {
        int h = playing ? 3 + ((phase * (i % 3 + 1) + i * i) % 12) : 1;
        rb->lcd_set_foreground(i % 6 == 5 ? AMBER : playing ? GREEN : LINE);
        rb->lcd_fillrect(24 + i * 11, 171 - h, 7, h);
    }
    rb->lcd_set_foreground(LINE);
    rb->lcd_fillrect(24, 180, 264, 2);
    if (duration)
    {
        char time[52];
        unsigned long seconds = elapsed / 1000, total = duration / 1000;
        unsigned long part = duration / 264 + 1;
        rb->lcd_set_foreground(GREEN);
        rb->lcd_fillrect(24, 180, MIN(264ul, elapsed / part), 2);
        rb->snprintf(time, sizeof(time), "%lu:%02lu / %lu:%02lu",
                     seconds / 60, seconds % 60, total / 60, total % 60);
        label(24, 189, DIM, time);
        if (year > 0)
        {
            rb->snprintf(time, sizeof(time), "%d", year);
            label(264, 189, DIM, time);
        }
    }
    label(16, 205, DIM, "PLAY  Pause / Resume");
    label(16, 224, DIM, "<< Restart  >> Next  SELECT Stations  MENU Exit");
    rb->lcd_update();
}

static int menu_length(void)
{
    if (screen == SETTINGS)
        return SAVED_BAND;
    if (screen == ERAS)
        return 5;
#ifdef IPOD_6G
    /* the lists of the theme have no "Exit": Menu leaves the radio */
    if (gs_active)
        return 4;
#endif
    return 5;
}

static void classic_menu(void)
{
    frame(screen == SETTINGS ? "SETTINGS" : screen == ERAS ? "CUSTOM ERA FM" : "STATIONS");
    int step = screen == SETTINGS ? 21 : 28;
    for (int i = 0; i < menu_length(); ++i)
    {
        int y = 42 + step * i;
        unsigned color = i == selected ? AMBER : PALE;
        if (i == selected)
        {
            rb->lcd_set_foreground(HEADER);
            rb->lcd_fillrect(16, y, 288, step - 2);
            rb->lcd_set_foreground(AMBER);
            rb->lcd_fillrect(16, y, 2, step - 2);
        }
        if (screen == SETTINGS)
        {
            char value[16];
            if (i == DELAY_MIN || i == DELAY_MAX)
                rb->snprintf(value, sizeof(value), "%u s", (unsigned)settings[i]);
            else
                rb->strlcpy(value, TXT(settings[i] ? LANG_ON : LANG_OFF), sizeof(value));
            label(26, y + 5, color, TXT(setting_label[i]));
            label(228, y + 5, color, value);
        }
        else if (screen == ERAS)
            label(26, y + 8, color, TXT(era_label[i]));
        else
            label(26, y + 8, color, i < 3 ? station_label[i] :
                  TXT(i == 3 ? LANG_SETTINGS : LANG_MENU_QUIT));
    }
    label(16, 224, DIM, screen == SETTINGS ? "WHEEL Move   << / >>  Adjust   MENU Back" :
                                            "WHEEL Move   SELECT Choose    MENU Back");
    rb->lcd_update();
}

#ifdef IPOD_6G
/* ------------------------------------------------------- GlossySlate */
/*
 * The look of the theme (GlossySlate/DESIGN.md 5.15). The parts are bitmaps
 * of the theme (tools/build_radio.py) in .rockbox/wps/<status bar skin>/,
 * loaded into the plugin buffer while the radio is open (before the index);
 * the texts are set with the theme's fonts, shared with the status bar skin
 * (font_load_ex()). The status bar is the theme's: with the tuner the full
 * one (the plugin's activity), with the lists the half one and the sidebar
 * of the main menu in the backdrop (ACTIVITY_RADIOLIST, %cs = 23); the
 * plugin draws the tile, the title and the value on it, and clears them
 * from that backdrop. The light and the dark theme differ only in their
 * bitmaps.
 *
 * Drawing: the tuner once when its state changes, then only the changing
 * parts with lcd_update_rect(): progress and times once a second, the
 * needle while tuning; long titles scroll with the scrolling engine, which
 * draws their line itself (gs_scroller()). Nothing is drawn while the key
 * lock shows the theme's lock screen.
 */
enum gs_part {
    GS_TUNER, GS_NEEDLE, GS_LAMP_ON_AIR, GS_LAMP_BUSY, GS_LAMP_STANDBY,
    GS_LAMP_PAUSE, GS_VALUE_LEFT, GS_VALUE_RIGHT,
    GS_TILE_STATION_0, GS_TILE_STATION_1, GS_TILE_STATION_2,
    GS_TILE_ERA_0, GS_TILE_ERA_1, GS_TILE_ERA_2, GS_TILE_ERA_3, GS_TILE_ERA_4,
    GS_TILE_SETTINGS, GS_TILE_SURPRISE, GS_TILE_DELAY, GS_TILE_SEEK,
    GS_TILE_REMEMBER, GS_TILE_CYCLE, GS_TILE_ARTISTS, GS_TILE_ARTISTS_OFF,
    /* radio track, then the fill and cap of the now playing screen */
    GS_TRACK, GS_FILL_L, GS_FILL_R, GS_CAP,
    GS_VOL_LOW, GS_VOL_HIGH,
    GS_PART_COUNT
};
#define GS_RADIO_PARTS GS_FILL_L        /* the parts in radio/ */
static const char *const gs_part_names[GS_PART_COUNT] = {
    "tuner", "needle", "lamp_on_air", "lamp_busy", "lamp_standby",
    "lamp_pause", "value_left", "value_right",
    "tile_station_0", "tile_station_1", "tile_station_2",
    "tile_era_0", "tile_era_1", "tile_era_2", "tile_era_3", "tile_era_4",
    "tile_settings", "tile_surprise", "tile_delay", "tile_seek",
    "tile_remember", "tile_cycle", "tile_artists", "tile_artists_off",
    "track", "wps_fill_l", "wps_fill_r", "wps_cap",
    "wps_vol_low", "wps_vol_high",
};
static struct bitmap gs_bm[GS_PART_COUNT];
/* the tile of each setting */
static const unsigned char gs_setting_tile[] = {
    GS_TILE_SURPRISE, GS_TILE_DELAY, GS_TILE_DELAY, GS_TILE_SEEK,
    GS_TILE_REMEMBER, GS_TILE_CYCLE, GS_TILE_ARTISTS,
};

enum gs_font { GS_F17, GS_F13, GS_F11, GS_FONT_COUNT };
static const char *const gs_font_names[GS_FONT_COUNT] = {
    FONT_DIR "/20-GlossySlate-Bold17.fnt", FONT_DIR "/16-GlossySlate-Bold13.fnt",
    FONT_DIR "/14-GlossySlate-Bold11.fnt",
};
#define GS_FONT_GLYPHS 160              /* the glyph cache the skin loads them with */
static int gs_fonts[GS_FONT_COUNT];
static bool gs_font_loaded[GS_FONT_COUNT];

/* texts on the blue field and the sidebar: the same in light and dark */
#define GS_WHITE  LCD_RGBPACK(0xff, 0xff, 0xff)
#define GS_SUB    LCD_RGBPACK(0xdc, 0xe6, 0xf2)
#define GS_SYMBOL LCD_RGBPACK(0xdf, 0xe6, 0xf3)
#define GS_DOT    "\xc2\xb7"            /* U+00B7 */
#define GS_MINUS  "\xe2\x88\x92"        /* U+2212 */
#define GS_DASH   "\xe2\x80\x93"        /* U+2013 */

#define GS_TUNER_Y 22                   /* the tuner lies below the status bar */
#define GS_NEEDLE_Y 74
#define GS_TEXT_X 14                    /* titles, notices: centred in 14..306 */
#define GS_TEXT_W 292
#define GS_PROG_Y 200                   /* progress bar and times: 200..231 */
#define GS_PROG_H 32

enum gs_status { GS_ON_AIR, GS_PAUSED, GS_LOADING, GS_TUNING, GS_INDEXING, GS_STANDBY };
enum gs_body { GS_BODY_TRACK, GS_BODY_WAIT, GS_BODY_LINES, GS_BODY_NOTICE };

static struct viewport gs_line_vp[3];   /* title, artist, album: may scroll */
static struct viewport gs_clip_vp;      /* texts clipped to a box */
static unsigned long gs_shown_key;      /* state of the tuner on the screen */
static bool gs_redraw = true;           /* draw the whole screen again */
static long gs_shown_second = -1;       /* progress drawn for this second */
static bool gs_shown_volume;
static int gs_shown_volume_value;
static unsigned gs_shown_count;         /* "n tracks read" drawn */
static long gs_count_tick;
static bool gs_was_locked;
static bool gs_events;                  /* gs_ui_update() is registered */
static struct gui_synclist gs_list;
static bool gs_in_list;                 /* ACTIVITY_RADIOLIST is pushed */
static int gs_busy;                     /* the radio is drawing or switching */

static void gs_unload(void)
{
    for (int i = 0; i < GS_FONT_COUNT; i++)
    {
        /* a shared font only loses this reference */
        if (gs_font_loaded[i])
            rb->font_unload(gs_fonts[i]);
        gs_font_loaded[i] = false;
        gs_fonts[i] = FONT_UI;
    }
}

/* parts and fonts of the theme at the start of buf; returns the bytes used,
 * 0: no GlossySlate (the screens of 0.1.0) */
static size_t gs_load(unsigned char *buf, size_t size)
{
    char path[MAX_PATH];
    const char *skin = (const char *)rb->global_settings->sbs_file;
    unsigned char *start = buf;

    for (int i = 0; i < GS_FONT_COUNT; i++)
    {
        gs_fonts[i] = FONT_UI;
        gs_font_loaded[i] = false;
    }
    if (!buf || !skin[0] || skin[0] == '-')
        return 0;

    for (int i = 0; i < GS_PART_COUNT; i++)
    {
        rb->snprintf(path, sizeof(path), WPS_DIR "/%s/%s%s.bmp", skin,
                     i < GS_RADIO_PARTS ? "radio/" : "", gs_part_names[i]);
        gs_bm[i].data = buf;
        int n = rb->read_bmp_file(path, &gs_bm[i], size,
                                  FORMAT_NATIVE | FORMAT_TRANSPARENT, NULL);
        if (n <= 0)
            return 0;
        n = ALIGN_UP(n, 4);
        if ((size_t)n > size)
            return 0;
        buf += n;
        size -= n;
    }
    if (gs_bm[GS_TUNER].width != LCD_WIDTH ||
        gs_bm[GS_TUNER].height != LCD_HEIGHT - GS_TUNER_Y)
        return 0;

    for (int i = 0; i < GS_FONT_COUNT; i++)
    {
        int id = rb->font_load_ex(gs_font_names[i], 0, GS_FONT_GLYPHS);
        gs_font_loaded[i] = id >= 0;
        gs_fonts[i] = id >= 0 ? id : FONT_UI;
    }
    return buf - start;
}

static bool gs_locked(void)
{
    /* the key lock "Lock Screen": the skin shows its lock screen */
    return rb->button_hold() && rb->global_settings->battery_display == 0;
}

static int gs_width(int font, const char *s)
{
    int w = 0;
    rb->font_getstringsize((const unsigned char *)s, &w, NULL, font);
    return w;
}

static int gs_font_height(int font)
{
    return rb->font_get(font)->height;
}

static void gs_bmp(int part, int x, int y)
{
    /* DRMODE_FG: a part with alpha is blended over the screen; with
     * DRMODE_SOLID its transparent pixels took the backdrop (the white
     * ground of the skin below the tuner) or the background colour */
    const struct bitmap *bm = &gs_bm[part];
    rb->lcd_set_drawmode(DRMODE_FG);
    rb->lcd_bmp_part(bm, 0, 0, x, y, bm->width, bm->height);
    rb->lcd_set_drawmode(DRMODE_SOLID);
}

/* the tuner's field under a rectangle of the screen (y >= GS_TUNER_Y) */
static void gs_restore(int x, int y, int w, int h)
{
    rb->lcd_bmp_part(&gs_bm[GS_TUNER], x, y - GS_TUNER_Y, x, y, w, h);
}

/* a text in a box x..x+w (clipped), left or centred */
static void gs_text(int font, unsigned colour, int x, int y, int w,
                    const char *s, bool centred)
{
    struct viewport *vp = &gs_clip_vp;
    /* not viewport_set_defaults(): that asks the status bar skin for its UI
     * viewport and, after a change of it, makes the skin draw itself again
     * in the middle of this */
    rb->viewport_set_fullscreen(vp, SCREEN_MAIN);
    vp->x = x;
    vp->y = y;
    vp->width = w;
    vp->height = gs_font_height(font);
    vp->font = font;
    vp->fg_pattern = colour;
    vp->drawmode = DRMODE_FG;
    rb->lcd_set_viewport(vp);
    int tw = gs_width(font, s);
    rb->lcd_putsxy(centred && tw < w ? (w - tw) / 2 : 0, 0, (const unsigned char *)s);
    rb->lcd_set_viewport(NULL);
}

/* the scrolling engine draws a long title, artist or album: the field under
 * the line from the tuner, then the text at its offset */
static void gs_scroller(struct scrollinfo *s)
{
    if (!s->line)
        return;
    rb->lcd_bmp_part(&gs_bm[GS_TUNER], s->vp->x + s->x,
                     s->vp->y + s->y - GS_TUNER_Y, s->x, s->y, s->width, s->height);
    rb->lcd_set_drawmode(DRMODE_FG);
    rb->lcd_putsxy(s->x - s->offset, s->y, s->line);
}

static void gs_stop_lines(void)
{
    for (int i = 0; i < 3; i++)
        if (gs_line_vp[i].width)
            rb->screens[SCREEN_MAIN]->scroll_stop_viewport(&gs_line_vp[i]);
}

/* line i of the track: centred in 14..306 if it fits, else it scrolls */
static void gs_line(int i, int font, unsigned colour, int y, const char *s)
{
    struct viewport *vp = &gs_line_vp[i];
    /* not viewport_set_defaults(): that asks the status bar skin for its UI
     * viewport and, after a change of it, makes the skin draw itself again
     * in the middle of this */
    rb->viewport_set_fullscreen(vp, SCREEN_MAIN);
    vp->x = GS_TEXT_X;
    vp->y = y;
    vp->width = GS_TEXT_W;
    vp->height = gs_font_height(font);
    vp->font = font;
    vp->fg_pattern = colour;
    vp->drawmode = DRMODE_FG;
    rb->lcd_set_viewport(vp);
    int w = gs_width(font, s);
    if (w <= vp->width)
        rb->lcd_putsxy((vp->width - w) / 2, 0, (const unsigned char *)s);
    else
        rb->screens[SCREEN_MAIN]->putsxy_scroll_func(0, 0, (const unsigned char *)s,
                                                     gs_scroller, NULL, 0);
    rb->lcd_set_viewport(NULL);
}

static int gs_needle_x(int f10)
{
    /* 87.5 - 108 MHz over x 26 - 294 */
    return 26 + ((f10 - 875) * 268 + 102) / 205;
}

/* the needle while tuning: over the whole dial and back, 2.4 s each way */
static int gs_sweep_x(void)
{
    int t = (unsigned long)*rb->current_tick % (48 * HZ / 10);
    int half = 24 * HZ / 10;
    gs_sweep_right = t < half;
    return 26 + (t < half ? t : 2 * half - t) * 268 / half;
}

static long gs_needle_travel_ticks(int distance)
{
    /* Continue at the sweep's 268 px per 2.4 s. */
    return MAX(1, (distance * (24 * HZ / 10) + 267) / 268);
}

static int gs_tuning_needle_x(void)
{
    if (!needle_arriving)
        return gs_sweep_x();
    long elapsed_ticks = *rb->current_tick - needle_arrival_tick;
    if (elapsed_ticks >= needle_arrival_ticks)
        return needle_final_x;
    if (needle_turn_pending && elapsed_ticks == needle_turn_ticks)
        return needle_to_x;
    int distance = elapsed_ticks * 268 / (24 * HZ / 10);
    if (!needle_turn_pending || distance <= needle_first_distance)
        return needle_from_x + needle_direction * distance;
    return needle_to_x - needle_direction * (distance - needle_first_distance);
}

static void gs_frequency(char *buf, size_t size, int band)
{
    char mhz[16];
    format_mhz(mhz, sizeof(mhz), station_freq[station_of(band)]);
    if (is_era(band))
        rb->snprintf(buf, size, "%s " GS_DOT " %s", TXT(era_label[band - ERA_70]), mhz);
    else
        rb->strlcpy(buf, mhz, size);
}

static enum gs_status gs_status(void)
{
    if (pending >= 0)
        return catalog_ready ? GS_TUNING : GS_INDEXING;
    if (active < 0)
        return GS_STANDBY;
    if (rb->audio_status() & AUDIO_STATUS_PAUSE)
        return GS_PAUSED;
    return now_path[0] ? GS_ON_AIR : GS_LOADING;
}

static enum gs_body gs_body(enum gs_status st)
{
    if (message >= 0)
        return GS_BODY_NOTICE;
    if (st == GS_TUNING || st == GS_INDEXING || st == GS_STANDBY)
        return GS_BODY_LINES;
    return now_path[0] ? GS_BODY_TRACK : GS_BODY_WAIT;
}

/* the dial: frequency (era first) and the needle; the frequency line is
 * drawn together with the needle, its comma reaches into the needle's rows */
static void gs_dial(int needle_x)
{
    char buf[48];
    gs_frequency(buf, sizeof(buf), shown_band());
    gs_text(gs_fonts[GS_F13], GS_SUB, 26, 60, 268, buf, false);
    gs_bmp(GS_NEEDLE, needle_x - 4, GS_NEEDLE_Y);   /* the stroke's centre */
    gs_shown_needle_x = needle_x;
    gs_shown_needle_tick = *rb->current_tick;
}

/* On moving frames only the old and new needle columns are restored. Draw
 * the frequency through the same clipping rectangle, so its translucent
 * glyph edges are never blended repeatedly over the untouched columns. */
static void gs_dial_clip(int needle_x, int left, int width)
{
    char buf[48];
    gs_frequency(buf, sizeof(buf), shown_band());
    struct viewport *vp = &gs_clip_vp;
    rb->viewport_set_fullscreen(vp, SCREEN_MAIN);
    vp->x = left;
    vp->y = 60;
    vp->width = width;
    vp->height = gs_font_height(gs_fonts[GS_F13]);
    vp->font = gs_fonts[GS_F13];
    vp->fg_pattern = GS_SUB;
    vp->drawmode = DRMODE_FG;
    rb->lcd_set_viewport(vp);
    rb->lcd_putsxy(26 - left, 0, (const unsigned char *)buf);
    rb->lcd_set_viewport(NULL);
    gs_bmp(GS_NEEDLE, needle_x - 4, GS_NEEDLE_Y);
    gs_shown_needle_x = needle_x;
    gs_shown_needle_tick = *rb->current_tick;
}

/* Same 1.5 s volume display and perceptual bar position as the WPS. The
 * iPod 6G codec reports whole dB, so its normalization factor is 60. */
static bool gs_volume_visible(void)
{
    long changed = rb->global_status->last_volume_change;
    return changed && TIME_BEFORE(*rb->current_tick, changed + 3 * HZ / 2);
}

static long gs_fp_mul(long a, long b)
{
    return (long)(((int64_t)a * b) >> 16);
}

static long gs_fp_div(long a, long b)
{
    return (long)(((int64_t)a * 65536) / b);
}

/* fp_exp10() from the fixed-point library, specialized for a negative
 * exponent in 16.16 format. It gives the WPS volume bar the same scale. */
static long gs_exp10(long x)
{
    if (x == 0)
        return 65536;
    x = gs_fp_mul(x, 150902);       /* ln(10) */
    long k = -((gs_fp_mul(-x, 94548) + 32768) & ~65535);
    x -= gs_fp_mul(k, 45426);
    long z = gs_fp_mul(x, x);
    long r = 131072 + gs_fp_mul(z, 10922 + gs_fp_mul(z,
                             -183 + gs_fp_mul(z, 3)));
    long xp = 65536 + gs_fp_div(gs_fp_mul(131072, x), r - x);
    return gs_fp_mul(65536 >> (-k >> 16), xp);
}

static int gs_volume_fill(void)
{
    int min = rb->sound_min(SOUND_VOLUME);
    int max = MIN(rb->sound_max(SOUND_VOLUME), rb->global_settings->volume_limit);
    if (max <= min)
        return 0;
    int vol = MIN(MAX(rb->global_status->volume, min), max);
    long base = gs_exp10(((long)(min - max) * 65536) / 60);
    long level = gs_exp10(((long)(vol - max) * 65536) / 60);
    long normalized = gs_fp_div(level - base, 65536 - base);
    int end = gs_fp_mul(normalized, 1000L << 16) >> 16;
    return 277 * end / 1000;       /* 287 px minus the 10 px slider */
}

static void gs_volume(void)
{
    char buf[24];
    int n = gs_volume_fill();
    int value = rb->global_status->volume;
    gs_restore(GS_TEXT_X, GS_PROG_Y, GS_TEXT_W, GS_PROG_H);
    gs_bmp(GS_TRACK, 14, GS_PROG_Y);
    gs_bmp(GS_FILL_L, 14, GS_PROG_Y);
    rb->lcd_set_drawmode(DRMODE_FG);
    rb->lcd_bmp_part(&gs_bm[GS_FILL_R], 0, 0, 19, GS_PROG_Y, n, 9);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    gs_bmp(GS_CAP, 19 + n, GS_PROG_Y);
    gs_bmp(GS_VOL_LOW, 14, 215);
    gs_bmp(GS_VOL_HIGH, 290, 214);
    rb->snprintf(buf, sizeof(buf), "%d dB", rb->sound_val2phys(SOUND_VOLUME, value));
    gs_text(gs_fonts[GS_F11], GS_SUB, GS_TEXT_X, 215, GS_TEXT_W, buf, true);
    gs_shown_volume = true;
    gs_shown_volume_value = value;
}

static void gs_progress(void)
{
    char buf[24];
    gs_restore(GS_TEXT_X, GS_PROG_Y, GS_TEXT_W, GS_PROG_H);
    if (duration)
    {
        /* as %pb with the cap as slider on the now playing screen */
        int room = 287 - gs_bm[GS_CAP].width;
        int n = (int)MIN((uint64_t)elapsed * room / duration, (uint64_t)room);
        gs_bmp(GS_TRACK, 14, GS_PROG_Y);
        gs_bmp(GS_FILL_L, 14, GS_PROG_Y);
        rb->lcd_set_drawmode(DRMODE_FG);
        rb->lcd_bmp_part(&gs_bm[GS_FILL_R], 0, 0, 19, GS_PROG_Y, n,
                         gs_bm[GS_FILL_R].height);
        rb->lcd_set_drawmode(DRMODE_SOLID);
        gs_bmp(GS_CAP, 19 + n, GS_PROG_Y);

        unsigned long e = elapsed / 1000, r = (duration - MIN(elapsed, duration)) / 1000;
        if (e >= 3600)
            rb->snprintf(buf, sizeof(buf), "%lu:%02lu:%02lu", e / 3600, e / 60 % 60, e % 60);
        else
            rb->snprintf(buf, sizeof(buf), "%lu:%02lu", e / 60, e % 60);
        gs_text(gs_fonts[GS_F11], GS_SUB, GS_TEXT_X, 215, 140, buf, false);
        if (r >= 3600)
            rb->snprintf(buf, sizeof(buf), GS_MINUS "%lu:%02lu:%02lu", r / 3600, r / 60 % 60, r % 60);
        else
            rb->snprintf(buf, sizeof(buf), GS_MINUS "%lu:%02lu", r / 60, r % 60);
        int w = gs_width(gs_fonts[GS_F11], buf);
        gs_text(gs_fonts[GS_F11], GS_SUB, 306 - w, 215, w, buf, false);
    }
    gs_shown_second = elapsed / 1000;
    gs_shown_volume = false;
}

/* "12408 tracks read" below "Reading the database" */
static void gs_count(void)
{
    char buf[48];
    rb->snprintf(buf, sizeof(buf), "%u %s", library_count, TXT(LANG_RBRADIO_TRACKS_READ));
    gs_text(gs_fonts[GS_F11], GS_SUB, GS_TEXT_X, 172, GS_TEXT_W, buf, true);
    gs_shown_count = library_count;
    gs_count_tick = *rb->current_tick;
}

/* up to two lines of a notice, then what Select does */
static void gs_notice(const char *s)
{
    int font = gs_fonts[GS_F13];
    char first[128];
    const char *rest = NULL;
    if (gs_width(font, s) > GS_TEXT_W)
    {
        /* break at the last space where the first line still fits */
        const char *brk = NULL;
        for (const char *p = rb->strchr(s, ' '); p; p = rb->strchr(p + 1, ' '))
        {
            size_t n = MIN((size_t)(p - s), sizeof(first) - 1);
            rb->memcpy(first, s, n);
            first[n] = '\0';
            if (brk && gs_width(font, first) > GS_TEXT_W)
                break;
            brk = p;
        }
        if (brk)
        {
            size_t n = MIN((size_t)(brk - s), sizeof(first) - 1);
            rb->memcpy(first, s, n);
            first[n] = '\0';
            rest = brk + 1;
        }
    }
    int y = rest ? 146 : 154;
    gs_text(font, GS_WHITE, GS_TEXT_X, y, GS_TEXT_W, rest ? first : s, true);
    if (rest)
        gs_text(font, GS_WHITE, GS_TEXT_X, y += 16, GS_TEXT_W, rest, true);
    gs_text(gs_fonts[GS_F11], GS_SUB, GS_TEXT_X, y + 22, GS_TEXT_W,
            TXT(LANG_RBRADIO_HINT_SELECT), true);
}

/* what the tuner shows: station, status, body and its notice or track; a
 * change draws it again */
static unsigned long gs_key(enum gs_status st, enum gs_body body)
{
    unsigned long key = shown_band();               /* < 8 */
    key = key * 8 + st;
    key = key * 4 + body;
    return key * 65536 + (body == GS_BODY_NOTICE ? (unsigned)message :
                          track_serial) % 65536;
}

/* the whole tuner (below the status bar) */
static void gs_tuner(void)
{
    enum gs_status st = gs_status();
    enum gs_body body = gs_body(st);
    int band = shown_band();
    static const unsigned char lamp[] = {
        [GS_ON_AIR] = GS_LAMP_ON_AIR, [GS_PAUSED] = GS_LAMP_PAUSE,
        [GS_LOADING] = GS_LAMP_BUSY, [GS_TUNING] = GS_LAMP_BUSY,
        [GS_INDEXING] = GS_LAMP_BUSY, [GS_STANDBY] = GS_LAMP_STANDBY,
    };
    static const short word[] = {
        [GS_ON_AIR] = LANG_RBRADIO_ON_AIR, [GS_PAUSED] = LANG_RBRADIO_PAUSED,
        [GS_LOADING] = LANG_RBRADIO_LOADING, [GS_TUNING] = LANG_RBRADIO_TUNING,
        [GS_INDEXING] = LANG_RBRADIO_INDEXING, [GS_STANDBY] = LANG_RBRADIO_STANDBY,
    };

    gs_stop_lines();
    rb->lcd_set_viewport(NULL);
    gs_bmp(GS_TUNER, 0, GS_TUNER_Y);

    /* in the dial: station, frequency, status word with its lamp, needle */
    gs_text(gs_fonts[GS_F17], GS_WHITE, 26, 39, 194, station_for(band), false);
    const char *w = TXT(word[st]);
    int ww = gs_width(gs_fonts[GS_F11], w);
    gs_text(gs_fonts[GS_F11], GS_SYMBOL, 294 - ww, 42, ww, w, false);
    gs_bmp(lamp[st], 294 - ww - 6 - gs_bm[lamp[st]].width, 45);
    bool sweep = st == GS_TUNING || st == GS_INDEXING;
    gs_dial(sweep ? gs_tuning_needle_x() :
                   gs_needle_x(station_freq[station_of(band)]));

    switch (body)
    {
        case GS_BODY_TRACK:
        {
            char buf[MAX_PATH + 16];
            gs_line(0, gs_fonts[GS_F17], GS_WHITE, 140, title);
            gs_line(1, gs_fonts[GS_F13], GS_WHITE, 161, artist);
            if (year > 0)
                rb->snprintf(buf, sizeof(buf), "%s " GS_DOT " %d", album, year);
            else
                rb->strlcpy(buf, album, sizeof(buf));
            gs_line(2, gs_fonts[GS_F11], GS_SUB, 178, buf);
            if (!gs_volume_visible())
                gs_progress();
            break;
        }
        case GS_BODY_WAIT:
            gs_text(gs_fonts[GS_F13], GS_SUB, GS_TEXT_X, 161, GS_TEXT_W,
                    TXT(LANG_RBRADIO_WAITING), true);
            break;
        case GS_BODY_LINES:
            if (st == GS_STANDBY)
            {
                char hint[96];
                rb->snprintf(hint, sizeof(hint), "%s " GS_DOT " %s",
                             TXT(LANG_RBRADIO_HINT_PLAY), TXT(LANG_RBRADIO_HINT_SELECT));
                gs_text(gs_fonts[GS_F17], GS_WHITE, GS_TEXT_X, 150, GS_TEXT_W,
                        TXT(LANG_RBRADIO_OFF), true);
                gs_text(gs_fonts[GS_F11], GS_SUB, GS_TEXT_X, 172, GS_TEXT_W, hint, true);
            }
            else
            {
                gs_text(gs_fonts[GS_F17], GS_WHITE, GS_TEXT_X, 150, GS_TEXT_W,
                        TXT(st == GS_INDEXING ? LANG_RBRADIO_READING :
                                                    LANG_RBRADIO_TUNING_IN), true);
                if (st == GS_INDEXING)
                    gs_count();
            }
            break;
        case GS_BODY_NOTICE:
            gs_notice(TXT(message));
            break;
    }
    if (gs_volume_visible())
        gs_volume();
    else if (body != GS_BODY_TRACK)
        gs_shown_volume = false;
    gs_shown_key = gs_key(st, body);
    if (body != GS_BODY_TRACK)
        gs_shown_second = -1;
    rb->lcd_update_rect(0, GS_TUNER_Y, LCD_WIDTH, LCD_HEIGHT - GS_TUNER_Y);
}

/* the parts that move while tuning: the needle (with the frequency line it
 * overlaps) and the number of tracks read */
static void gs_list_close(void);
static void gs_tuning_step_now(bool indexing);
static void gs_tuning_step(bool indexing)
{
    gs_busy++;
    gs_tuning_step_now(indexing);
    gs_busy--;
}

static void gs_tuning_step_now(bool indexing)
{
    if (gs_locked() || !rb->is_backlight_on(false))
        return;
    /* a station chosen in a list: the tuner with the full status bar */
    gs_list_close();
    enum gs_status st = gs_status();
    if (gs_redraw || gs_key(st, gs_body(st)) != gs_shown_key)
    {
        gs_redraw = false;
        gs_tuner();
        return;
    }
    int needle_x = gs_tuning_needle_x();
    if (needle_x != gs_shown_needle_x)
    {
        int old_x = gs_shown_needle_x < 0 ? needle_x : gs_shown_needle_x;
        int left = MIN(old_x, needle_x) - 4;
        int right = MAX(old_x, needle_x) - 4 + gs_bm[GS_NEEDLE].width;
        int top = 60;
        int bottom = MAX(GS_NEEDLE_Y + gs_bm[GS_NEEDLE].height,
                         60 + gs_font_height(gs_fonts[GS_F13]));
        rb->lcd_set_viewport(NULL);
        gs_restore(left, top, right - left, bottom - top);
        gs_dial_clip(needle_x, left, right - left);
        rb->lcd_update_rect(left, top, right - left, bottom - top);
    }
    if (indexing && message < 0 && library_count != gs_shown_count &&
        !TIME_BEFORE(*rb->current_tick, gs_count_tick + HZ / 8))
    {
        int h = gs_font_height(gs_fonts[GS_F11]);
        gs_restore(GS_TEXT_X, 172, GS_TEXT_W, h);
        gs_count();
        rb->lcd_update_rect(GS_TEXT_X, 172, GS_TEXT_W, h);
    }
}

static void gs_draw_radio(void)
{
    enum gs_status st = gs_status();
    enum gs_body body = gs_body(st);
    if (gs_redraw || gs_key(st, body) != gs_shown_key)
    {
        gs_redraw = false;
        gs_tuner();
    }
    else
    {
        if (st == GS_TUNING || st == GS_INDEXING)
            gs_tuning_step(st == GS_INDEXING);
        if (gs_volume_visible() != gs_shown_volume ||
            (gs_shown_volume && rb->global_status->volume != gs_shown_volume_value))
        {
            rb->lcd_set_viewport(NULL);
            if (gs_volume_visible())
                gs_volume();
            else if (body == GS_BODY_TRACK)
                gs_progress();
            else
            {
                gs_restore(GS_TEXT_X, GS_PROG_Y, GS_TEXT_W, GS_PROG_H);
                gs_shown_volume = false;
            }
            rb->lcd_update_rect(GS_TEXT_X, GS_PROG_Y, GS_TEXT_W, GS_PROG_H);
        }
        else if (body == GS_BODY_TRACK && !gs_shown_volume &&
                 (long)(elapsed / 1000) != gs_shown_second)
        {
            rb->lcd_set_viewport(NULL);
            gs_progress();
            rb->lcd_update_rect(GS_TEXT_X, GS_PROG_Y, GS_TEXT_W, GS_PROG_H);
        }
    }
}

/* --- the lists: firmware lists of the fork with the sidebar */

static const char *gs_list_name(int item, void *data, char *buf, size_t len)
{
    (void)data; (void)buf; (void)len;
    if (screen == SETTINGS)
        return TXT(setting_label[item]);
    if (screen == ERAS)
        return TXT(era_label[item]);
    return item < 3 ? station_label[item] : TXT(LANG_SETTINGS);
}

static bool gs_list_opens(int item, void *data)
{
    (void)item; (void)data;
    return screen != SETTINGS;
}

static const char *gs_list_value(int item, void *data, char *buf, size_t len)
{
    (void)data;
    if (screen != SETTINGS)
        return NULL;
    if (item == DELAY_MIN || item == DELAY_MAX)
    {
        rb->snprintf(buf, len, "%u s", (unsigned)settings[item]);
        return buf;
    }
    return TXT(settings[item] ? LANG_ON : LANG_OFF);
}

static int gs_list_mark(int item, void *data)
{
    (void)data;
    if (active < 0)
        return LIST_MARK_NONE;
    if (screen == STATIONS && item == station_of(active))
        return LIST_MARK_PLAYING;
    if (screen == ERAS && is_era(active) && item == active - ERA_70)
        return LIST_MARK_PLAYING;
    return LIST_MARK_NONE;
}

/* tile, title and value of the selected row on the sidebar; no update */
static void gs_side(void)
{
    char buf[48];
    const char *name, *value = NULL;
    int tile;
    bool arrows = false;

    if (screen == SETTINGS)
    {
        tile = gs_setting_tile[selected];
        /* Mix Artists off: the arrows straight, as Shuffle in the settings */
        if (selected == DIFFERENT_ARTIST && !settings[DIFFERENT_ARTIST])
            tile = GS_TILE_ARTISTS_OFF;
        name = TXT(setting_label[selected]);
        if (selected == DELAY_MIN || selected == DELAY_MAX)
        {
            rb->snprintf(buf, sizeof(buf), "%u s", (unsigned)settings[selected]);
            value = buf;
            arrows = true;
        }
    }
    else if (screen == ERAS)
    {
        tile = GS_TILE_ERA_0 + selected;
        name = TXT(era_label[selected]);
        rb->snprintf(buf, sizeof(buf), "%d" GS_DASH "%d",
                     1970 + 10 * selected, 1979 + 10 * selected);
        value = buf;
    }
    else if (selected < 3)
    {
        tile = GS_TILE_STATION_0 + selected;
        name = station_label[selected];
        gs_frequency(buf, sizeof(buf), selected == 1 ? settings[SAVED_ERA] :
                                       selected == 2 ? NINETIES : RANDOM_FM);
        value = buf;
    }
    else
    {
        tile = GS_TILE_SETTINGS;
        name = TXT(LANG_SETTINGS);
    }

    rb->lcd_set_viewport(NULL);
    /* the old title and value go: the sidebar is in the skin's backdrop */
    rb->lcd_set_drawmode(DRMODE_SOLID | DRMODE_INVERSEVID);
    rb->lcd_fillrect(160, 17, 160, gs_font_height(gs_fonts[GS_F17]));
    rb->lcd_fillrect(160, 198, 160, 24);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    gs_bmp(tile, 201, 79);
    gs_text(gs_fonts[GS_F17], GS_WHITE, 165, 17, 150, name, true);
    if (value)
    {
        int vw = gs_width(gs_fonts[GS_F13], value);
        int x = 165 + MAX(0, (150 - vw) / 2);
        gs_text(gs_fonts[GS_F13], GS_WHITE, x, 202, MIN(vw, 150), value, false);
        if (arrows)
        {
            gs_bmp(GS_VALUE_LEFT, x - 8 - gs_bm[GS_VALUE_LEFT].width, 206);
            gs_bmp(GS_VALUE_RIGHT, x + vw + 8, 206);
        }
    }
}

static void gs_draw_side(void)
{
    gs_side();
    rb->lcd_update_rect(160, 0, 160, LCD_HEIGHT);
}

static void gs_list_draw(void)
{
    rb->gui_synclist_draw(&gs_list);
    gs_draw_side();
}

/* the list of the current screen with the row selected */
static void gs_list_open(void)
{
    static const int titles[] = {
        [STATIONS] = LANG_RBRADIO_STATIONS, [SETTINGS] = LANG_SETTINGS,
    };
    if (!gs_in_list)
    {
        gs_stop_lines();
        /* the status bar skin: half bar and the sidebar (%cs = 23) */
        rb->push_current_activity(ACTIVITY_RADIOLIST);
        gs_in_list = true;
    }
    else
        rb->gui_synclist_scroll_stop(&gs_list);
    rb->gui_synclist_init(&gs_list, gs_list_name, NULL, false, 1, NULL);
    gs_list.callback_item_opens = gs_list_opens;
    gs_list.callback_get_item_value = gs_list_value;
    gs_list.callback_item_mark = gs_list_mark;
    rb->gui_synclist_set_nb_items(&gs_list, menu_length());
    rb->gui_synclist_set_title(&gs_list, screen == ERAS ? station_label[1] :
                               TXT(titles[screen]), Icon_NOICON);
    rb->gui_synclist_select_item(&gs_list, selected);
    gs_redraw = true;
}

/* back to the tuner */
static void gs_list_close(void)
{
    if (!gs_in_list)
        return;
    rb->gui_synclist_scroll_stop(&gs_list);
    rb->sb_set_title_text(TXT(LANG_RBRADIO), Icon_NOICON, SCREEN_MAIN);
    rb->pop_current_activity();
    gs_in_list = false;
    gs_redraw = true;
}

/* after a full update of the status bar skin (track change, the end of the
 * key lock, ...): around the list it put its backdrop on the screen, over
 * the sidebar; the screen goes to the LCD after this */
static void gs_ui_update(unsigned short id, void *data)
{
    (void)id; (void)data;
    /* While the radio itself draws or changes the activity, the skin's
     * update comes from inside that (a list asking for its viewport, the
     * activity): the radio draws everything afterwards anyway, nothing is
     * drawn in between. Only an update of the skin on its own (track change,
     * end of the key lock) gets the sidebar at once. */
    if (gs_busy || gs_locked() || screen == RADIO || !gs_in_list)
    {
        gs_redraw = true;
        return;
    }
    gs_busy++;
    gs_side();
    gs_busy--;
}

/* nothing of the radio draws any more (USB, the end) */
static void gs_suspend(void)
{
    if (!gs_active)
        return;
    gs_stop_lines();
    if (gs_in_list)
        rb->gui_synclist_scroll_stop(&gs_list);
    if (gs_events)
        rb->remove_event(GUI_EVENT_NEED_UI_UPDATE, gs_ui_update);
    gs_events = false;
}

static void gs_start(void)
{
    rb->viewportmanager_theme_enable(SCREEN_MAIN, true, NULL);
    rb->sb_set_title_text(TXT(LANG_RBRADIO), Icon_NOICON, SCREEN_MAIN);
    gs_events = rb->add_event(GUI_EVENT_NEED_UI_UPDATE, gs_ui_update);
    gs_redraw = true;
}

static void gs_end(void)
{
    gs_suspend();
    if (gs_in_list)
    {
        rb->pop_current_activity();
        gs_in_list = false;
    }
    rb->viewportmanager_theme_undo(SCREEN_MAIN, false);
    gs_unload();
}

/* one round of drawing in the look of the theme */
static void gs_draw_now(void);
static void gs_draw(void)
{
    gs_busy++;
    gs_draw_now();
    gs_busy--;
}

static void gs_draw_now(void)
{
    static int shown_active = -1;
    /* the lock screen of the theme, or a dark display: nothing is drawn,
     * no line scrolls over the lock screen; everything when it is over */
    bool hidden = gs_locked() || !rb->is_backlight_on(false);
    if (hidden)
    {
        if (!gs_was_locked)
        {
            gs_stop_lines();
            if (gs_in_list)
                rb->gui_synclist_scroll_stop(&gs_list);
        }
        gs_was_locked = true;
        return;
    }
    if (gs_was_locked)
        gs_redraw = true;
    gs_was_locked = false;

    if (screen == RADIO)
    {
        gs_list_close();
        gs_draw_radio();
    }
    else
    {
        if (active != shown_active)
            gs_redraw = true;           /* the speaker at another row */
        if (gs_redraw)
        {
            gs_redraw = false;
            gs_list_draw();
        }
    }
    shown_active = active;
}
#endif /* IPOD_6G */

/* ------------------------------------------------------------- input */

static void change_setting(int delta)
{
    int index = selected;
    if (index == DELAY_MIN || index == DELAY_MAX)
    {
        settings[index] = MIN(MAX((int)settings[index] + delta, 0), MAX_DELAY);
        if (settings[DELAY_MIN] > settings[DELAY_MAX])
            settings[index == DELAY_MIN ? DELAY_MAX : DELAY_MIN] = settings[index];
    }
    else
        settings[index] ^= 1;
    dirty = true;
}

/* the list of the current screen shows another row or other values */
static void menu_changed(bool reopen)
{
#ifdef IPOD_6G
    if (gs_active)
    {
        if (reopen)
            gs_list_open();
        else
        {
            rb->gui_synclist_select_item(&gs_list, selected);
            gs_redraw = true;
        }
    }
#else
    (void)reopen;
#endif
}

static void go_menu(enum radio_screen to, int row)
{
    screen = to;
    selected = row;
    menu_changed(true);
}

static bool input(int action)
{
    if (screen == RADIO && (action == ACTION_STD_PREV ||
                            action == ACTION_STD_PREVREPEAT ||
                            action == ACTION_STD_NEXT ||
                            action == ACTION_STD_NEXTREPEAT))
    {
        rb->adjust_volume(action == ACTION_STD_NEXT ||
                          action == ACTION_STD_NEXTREPEAT ? 1 : -1);
        return true;
    }
    if (pending >= 0)
    {
        if (action == ACTION_STD_CANCEL)
        {
#ifdef IPOD_6G
            if (needle_arriving)
            {
                needle_arriving = false;
                active = -1;
                clear_track();
                restore_repeat();
                if (!save_settings())
                    notice(LANG_RBRADIO_NOT_SAVED);
            }
#endif
            pending = -1;
        }
        return true;
    }
    if (screen == RADIO)
    {
        switch (action)
        {
        case ACTION_STD_CANCEL:
            return false;
        case ACTION_STD_OK:
            go_menu(STATIONS, active >= 0 ? station_of(active) : 0);
            break;
        case ACTION_WPS_PLAY:
            if (active < 0)
                begin_tune(settings[REMEMBER] ? settings[SAVED_BAND] : RANDOM_FM, false);
            else if (rb->audio_status() & AUDIO_STATUS_PAUSE)
                rb->audio_resume();
            else
                rb->audio_pause();
            break;
        case ACTION_SETTINGS_DEC:
            if (active >= 0 && now_path[0])
                rb->audio_ff_rewind(0);
            break;
        case ACTION_SETTINGS_INC:
            if (active >= 0)
            {
                if (position + 1 < queues[active].length)
                    start_at(position + 1, 0);
                else
                    advance_batch();
            }
            break;
        }
        return true;
    }

    int length = menu_length();
    bool delay_row = screen == SETTINGS &&
                     (selected == DELAY_MIN || selected == DELAY_MAX);
    bool left_right = action == ACTION_SETTINGS_DEC || action == ACTION_SETTINGS_INC ||
                      action == ACTION_SETTINGS_DECREPEAT ||
                      action == ACTION_SETTINGS_INCREPEAT;
#ifdef IPOD_6G
    /* Left and right change only the waits (Earliest, Latest; their arrows
     * say so). In every other row the track buttons do what they do in the
     * fork's lists: with "Back Button: Rockbox" back and confirm, with
     * "Original" nothing. Before, they switched the on/off settings, and
     * with "Rockbox" the settings could not be left with the back button. */
    if (left_right && !delay_row)
    {
        if (rb->global_settings->back_button != 0)
            return true;
        if (action == ACTION_SETTINGS_DEC)
            action = ACTION_STD_CANCEL;
        else if (action == ACTION_SETTINGS_INC)
            action = ACTION_STD_OK;
        else
            return true;                /* held: nothing */
    }
    if (gs_active && !gs_locked() &&
        (action == ACTION_STD_PREV || action == ACTION_STD_PREVREPEAT ||
         action == ACTION_STD_NEXT || action == ACTION_STD_NEXTREPEAT))
    {
        rb->gui_synclist_do_button(&gs_list, &action);
        int sel = rb->gui_synclist_get_sel_pos(&gs_list);
        if (sel != selected)
        {
            selected = sel;
            gs_draw_side();
        }
        return true;
    }
#endif
    if (action == ACTION_STD_NEXT || action == ACTION_STD_NEXTREPEAT)
    {
        selected = (selected + 1) % length;
        menu_changed(false);
    }
    else if (action == ACTION_STD_PREV || action == ACTION_STD_PREVREPEAT)
    {
        selected = (selected + length - 1) % length;
        menu_changed(false);
    }
    else if (action == ACTION_STD_CANCEL)
    {
        if (screen == ERAS || screen == SETTINGS)
        {
            if (!save_settings())
                notice(LANG_RBRADIO_NOT_SAVED);
            go_menu(STATIONS, screen == ERAS ? 1 : 3);
        }
        else
            screen = RADIO;
    }
    else if (screen == SETTINGS && (action == ACTION_STD_OK ||
                                    (left_right && delay_row)))
    {
        change_setting(action == ACTION_SETTINGS_DEC ||
                       action == ACTION_SETTINGS_DECREPEAT ? -1 : 1);
        menu_changed(false);
    }
    else if (action == ACTION_STD_OK)
    {
        if (screen == ERAS)
            begin_tune(ERA_70 + selected, false);
        else if (selected == 0 || selected == 2)
            begin_tune(selected == 0 ? RANDOM_FM : NINETIES, false);
        else if (selected == 1)
            go_menu(ERAS, settings[SAVED_ERA] - ERA_70);
        else if (selected == 3)
            go_menu(SETTINGS, 0);
        else
            return false;
    }
    return true;
}

/* -------------------------------------------------------------- main */

static void draw(void)
{
#ifdef IPOD_6G
    if (gs_active)
    {
        gs_draw();
        return;
    }
#endif
    if (pending >= 0)
        classic_tuning(!catalog_ready);
    else if (screen == RADIO)
        classic_radio();
    else
        classic_menu();
}

/* how long to wait for a key: as long as nothing on the screen moves */
static int wait_ticks(void)
{
#ifdef IPOD_6G
    if (gs_active)
    {
        if (pending >= 0)
        {
            if (gs_locked() || !rb->is_backlight_on(false))
                return HZ / 4;
            int wait = GS_NEEDLE_FRAME_TICKS;
            long frame_until = gs_shown_needle_tick + wait -
                               *rb->current_tick;
            if (frame_until <= 0)
                wait = 1;
            else if (frame_until < wait)
                wait = frame_until;
            if (needle_arriving)
            {
                long until = needle_arrival_tick + needle_arrival_ticks -
                             *rb->current_tick;
                if (until > 0 && until < wait)
                    wait = until;
                if (needle_turn_pending)
                {
                    until = needle_arrival_tick + needle_turn_ticks -
                            *rb->current_tick;
                    if (until > 0 && until < wait)
                        wait = until;
                }
            }
            return wait;
        }
        if (active >= 0)
            return HZ / 4;              /* the time, the end of a track */
        return message >= 0 ? HZ / 4 : HZ / 2;
    }
#endif
    return HZ / 12;
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    size_t bytes = 0;
    unsigned char *buf = rb->plugin_get_buffer(&bytes);

#ifdef IPOD_6G
    /* the parts of the theme first, the index takes the rest */
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
    size_t used = gs_load(buf, bytes);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    gs_active = used > 0;
    if (gs_active)
    {
        buf += used;
        bytes -= used;
    }
    else
        gs_unload();
#endif
    library = (struct library_track *)ALIGN_UP((uintptr_t)buf, 4);
    bytes -= MIN(bytes, (size_t)((unsigned char *)library - buf));
    capacity = MIN(bytes / (sizeof(*library) + sizeof(*candidates)), 65535u);
    if (!buf || !capacity)
    {
#ifdef IPOD_6G
        if (gs_active)
            gs_unload();
#endif
        rb->splash(2 * HZ, TXT(LANG_RBRADIO_NO_MEMORY));
        return PLUGIN_ERROR;
    }
    candidates = (uint16_t *)(library + capacity);
    for (int band = 0; band < BAND_COUNT; ++band)
        queues[band].last = -1;
    random_state = (uint32_t)*rb->current_tick ^ 0xa8b4135fu;
    if (!random_state)
        random_state = 1;

    rb->mkdir(PLUGIN_APPS_DATA_DIR);
    rb->mkdir(RADIO_DIR);
    load_settings();
#ifdef IPOD_6G
    if (gs_active)
        gs_start();
    else
#endif
        rb->lcd_set_backdrop(NULL);

    if (settings[SURPRISE])
        begin_tune(settings[REMEMBER] ? settings[SAVED_BAND] : RANDOM_FM, true);

    while (!usb)
    {
        poll_audio();
        if (message >= 0 && TIME_AFTER(*rb->current_tick, message_until))
            message = -1;

        if (pending >= 0)
            tune();
        if (usb)
            break;
        draw();

        int action = get_key(wait_ticks());
        if (action == SYS_USB_CONNECTED)
            handle_usb(action);
        else if (action == SYS_POWEROFF || action == SYS_REBOOT)
        {
            save_settings();
            if (rb->default_event_handler(action) == action)
                break;
        }
        else if (IS_SYSEVENT(action))
            rb->default_event_handler(action);
        else if (action == ACTION_REDRAW)
        {
#ifdef IPOD_6G
            gs_redraw = true;
#endif
        }
        else if (action != ACTION_NONE && !input(action))
            break;
    }

    rb->lcd_scroll_stop();              /* gs_scroller() lives in the plugin */
#ifdef IPOD_6G
    if (gs_active)
        gs_end();
#endif
    restore_repeat();
    if (catalog >= 0)
        discard_catalog();
    if (!usb && !save_settings())
        rb->splash(HZ, TXT(LANG_RBRADIO_NOT_SAVED));
    return usb ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
}
