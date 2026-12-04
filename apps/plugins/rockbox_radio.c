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
 * 0.1.0. From Rockbox Radio 1.3.0 (commit 5d7f661 of 1 December 2026) and
 * 1.4.0 (e5e4985) the own stations: Manage Stations with up to eight
 * stations of their own by years, genre and composer (the composer's labels
 * folded as Unicode 15.1 does), the presets renamed, hidden or changed, the
 * preview of a station, and restarting a track from its start. Not taken:
 * playlist stations, Live Dial, tuner themes, the second interface, packs
 * and station IDs (docs/ipod6g-radio.md).
 ***************************************************************************/
#include "plugin.h"

#define BATCH_SIZE 24
#define MAX_DELAY 30
/* a text of the language files */
#define TXT(id) ((const char *)rb->str(id))
#define RADIO_DIR PLUGIN_APPS_DATA_DIR "/rockbox-radio"
#define CONFIG_PATH RADIO_DIR "/settings"
#define STATIONS_PATH RADIO_DIR "/stations"
#define CATALOG_PATH RADIO_DIR "/catalog.tmp"
#define STATION_NAME_SIZE 33
#define CUSTOM_STATIONS 8
/* in library_track.bands: the file was found when a queue was filled */
#define TRACK_AVAILABLE (1u << 15)
/* the years of the year lists, after "Any" */
#define YEAR_FIRST 1900
#define YEAR_LAST 2099
#define PREVIEW_SAMPLES 5
#define MENU_ROWS 8                     /* rows of the lists of 0.1.0 */
/* colours of the screens of 0.1.0 (other themes) */
#define HEADER LCD_RGBPACK(12, 21, 20)
#define BLACK LCD_RGBPACK(5, 12, 11)
#define GREEN LCD_RGBPACK(130, 239, 164)
#define AMBER LCD_RGBPACK(255, 184, 86)
#define PALE LCD_RGBPACK(223, 240, 217)
#define DIM LCD_RGBPACK(121, 159, 145)
#define LINE LCD_RGBPACK(39, 76, 61)

enum band {
    RANDOM_FM, ERA_70, ERA_80, ERA_90, ERA_00, ERA_10, NINETIES,
    FIRST_CUSTOM, BAND_COUNT = FIRST_CUSTOM + CUSTOM_STATIONS
};
enum radio_screen {
    RADIO, STATIONS, ERAS, SETTINGS, MANAGE, EDIT, NAME_OPTIONS, EDIT_YEAR,
    CONFIRM_DELETE, PICK_TAG, PREVIEW
};
/* rows of the lists besides the stations (band numbers) */
enum menu_item {
    ERA_GROUP = BAND_COUNT, OPEN_SETTINGS, MANAGE_STATIONS, EXIT_RADIO,
    ADD_STATION
};
enum edit_item {
    EDIT_NAME, FROM_YEAR, TO_YEAR, GENRE, COMPOSER, VISIBLE, PREVIEW_STATION,
    SAVE_STATION, RESET_DELETE
};
enum name_option { USE_SUGGESTION, OWN_NAME };
enum confirm_option { KEEP_STATION, DELETE_STATION };
enum setting {
    SURPRISE, DELAY_MIN, DELAY_MAX, RANDOM_POSITION, REMEMBER, FULL_CYCLE,
    DIFFERENT_ARTIST, SAVED_BAND, SAVED_ERA, SETTING_COUNT
};

/* the names of the stations are not translated (DESIGN.md 5.15); the
 * frequencies (tenths of MHz) are only for show */
static const char *const station_label[] = {"Random FM", "Custom Era FM", "90s & 00s FM"};
static const int era_label[] = {
    LANG_RBRADIO_1970S, LANG_RBRADIO_1980S, LANG_RBRADIO_1990S,
    LANG_RBRADIO_2000S, LANG_RBRADIO_2010S
};
static const int setting_label[] = {
    LANG_RBRADIO_SURPRISE, LANG_RBRADIO_EARLIEST, LANG_RBRADIO_LATEST,
    LANG_RBRADIO_RANDOM_SEEK, LANG_RBRADIO_LAST_STATION,
    LANG_RBRADIO_FULL_CYCLE, LANG_RBRADIO_MIX_ARTISTS
};
static const int edit_label[] = {
    LANG_RBRADIO_NAME, LANG_RBRADIO_FROM_YEAR, LANG_RBRADIO_TO_YEAR,
    LANG_ID3_GENRE, LANG_ID3_COMPOSER, LANG_RBRADIO_SHOW_IN_LIST,
    LANG_RBRADIO_PREVIEW, LANG_RBRADIO_SAVE_STATION
};
static const char *const queue_files[] = {"queue-a.m3u8", "queue-b.m3u8"};
static const uint8_t defaults[] = {1, 0, 8, 0, 1, 1, 1, RANDOM_FM, ERA_90};
static uint8_t settings[SETTING_COUNT];

/* A station of the dial: the presets with their filters, the own stations
 * (name empty: a free slot). A preset without a name shows its own label. */
struct station {
    uint16_t from, to;                  /* years, inclusive; 0: open */
    bool visible;
    char name[STATION_NAME_SIZE];
    char genre[TAGCACHE_BUFSZ];
    char composer[TAGCACHE_BUFSZ];      /* one label of the composer tag */
};

struct library_track {
    uint32_t offset;
    uint32_t artist;
    uint16_t bands;                     /* stations, TRACK_AVAILABLE */
    uint16_t played;
};

struct station_queue {
    uint16_t track[BATCH_SIZE];
    int length;
    int next;
    int last;
    int failed_batches;
};

static struct station_queue queues[BAND_COUNT];
static struct station stations[BAND_COUNT], draft;
/* stations whose tracks the catalog's years do not give: matched in the
 * database before they play */
static uint16_t stale_bands;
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
/* the rows of the short lists (bands, menu_item, edit_item, ...) */
static int menu_items[BAND_COUNT + 5], menu_count;
static int edit_band;                   /* the station in the editor */
static int year_item;                   /* FROM_YEAR or TO_YEAR in EDIT_YEAR */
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

/* ----------------------------------------------------------- stations */

static bool is_era(int band)
{
    return band >= ERA_70 && band <= ERA_10;
}

static void default_station(int band, struct station *station)
{
    rb->memset(station, 0, sizeof(*station));
    if (band >= FIRST_CUSTOM)
        return;

    station->visible = true;
    if (is_era(band))
    {
        station->from = 1970 + 10 * (band - ERA_70);
        station->to = station->from + 9;
    }
    else if (band == NINETIES)
    {
        station->from = 1990;
        station->to = 2009;
    }
}

/* a preset's own label: the decades translated, the stations English */
static const char *preset_label(int band)
{
    if (is_era(band))
        return TXT(era_label[band - ERA_70]);
    return station_label[band == NINETIES ? 2 : 0];
}

/* the name in the lists: an own name, else the preset's label */
static const char *station_name(int band)
{
    if (stations[band].name[0] || band >= FIRST_CUSTOM)
        return stations[band].name;
    return preset_label(band);
}

/* the name on the tuner: the decades as Custom Era FM, the decade beside
 * the frequency */
static const char *tuner_name(int band)
{
    return is_era(band) ? station_label[1] : station_name(band);
}

/* tenths of MHz: Random FM 87.9, the decades 93.5, 90s & 00s FM 99.9, the
 * own stations 93.3 to 100.3 */
static int band_freq(int band)
{
    if (band >= FIRST_CUSTOM)
        return 933 + 10 * (band - FIRST_CUSTOM);
    return band == RANDOM_FM ? 879 : band == NINETIES ? 999 : 935;
}

/* "87,9 MHz" with the decimal separator of the language */
static void format_mhz(char *buf, size_t size, int f10)
{
    rb->snprintf(buf, size, "%d%s%d MHz", f10 / 10,
                 TXT(LANG_DECIMAL_SEPARATOR), f10 % 10);
}

static bool same_filters(const struct station *a, const struct station *b)
{
    return a->from == b->from && a->to == b->to &&
           !rb->strcasecmp(a->genre, b->genre) &&
           !rb->strcasecmp(a->composer, b->composer);
}

static bool valid_years(const struct station *station)
{
    return station->from <= 9999 && station->to <= 9999 &&
           (!station->from || !station->to || station->from <= station->to);
}

static bool station_exists(int band)
{
    return band >= 0 && band < BAND_COUNT &&
           (band < FIRST_CUSTOM || stations[band].name[0]);
}

static bool visible_station(int band)
{
    return station_exists(band) && stations[band].visible;
}

/* the station Play and Autostart tune in; -1: every station hidden */
static int preferred_station(void)
{
    if (settings[REMEMBER] && visible_station(settings[SAVED_BAND]))
        return settings[SAVED_BAND];
    for (int band = 0; band < BAND_COUNT; ++band)
        if (visible_station(band))
            return band;
    return -1;
}

/* the band shown on the tuner */
static int shown_band(void)
{
    if (pending >= 0)
        return pending;
    if (active >= 0)
        return active;
    int band = preferred_station();
    return band >= 0 ? band : RANDOM_FM;
}

/* Each record is five fixed bytes (years, visible) and the three texts, as
 * in 1.3.0; a preset may have an empty name (its own label). */
static void load_stations(void)
{
    char magic[4];
    int fd = rb->open(STATIONS_PATH, O_RDONLY);
    bool ok = fd >= 0 && rb->read(fd, magic, sizeof(magic)) == sizeof(magic) &&
              !rb->memcmp(magic, "RBS1", sizeof(magic));

    for (int band = 0; band < BAND_COUNT; ++band)
    {
        struct station *station = &stations[band];
        default_station(band, station);
        if (!ok)
            continue;

        uint8_t data[5];
        rb->memset(&draft, 0, sizeof(draft));
        ok = rb->read(fd, data, sizeof(data)) == sizeof(data) &&
             rb->read(fd, draft.name, sizeof(draft.name)) == sizeof(draft.name) &&
             rb->read(fd, draft.genre, sizeof(draft.genre)) == sizeof(draft.genre) &&
             rb->read(fd, draft.composer, sizeof(draft.composer)) == sizeof(draft.composer);
        if (!ok)
            continue;
        draft.from = data[0] | (data[1] << 8);
        draft.to = data[2] | (data[3] << 8);
        draft.visible = data[4] != 0;
        if (!rb->memchr(draft.name, '\0', sizeof(draft.name)) ||
            !rb->memchr(draft.genre, '\0', sizeof(draft.genre)) ||
            !rb->memchr(draft.composer, '\0', sizeof(draft.composer)) ||
            !valid_years(&draft))
            continue;
        if (band >= FIRST_CUSTOM ? draft.name[0] != '\0' : !same_filters(station, &draft))
            stale_bands |= 1u << band;
        *station = draft;
    }
    if (fd >= 0)
        rb->close(fd);
}

static bool save_stations(int changed, const struct station *replacement)
{
    int fd = rb->open(STATIONS_PATH ".tmp", O_CREAT | O_TRUNC | O_WRONLY, 0666);
    if (fd < 0)
        return false;
    bool ok = rb->write(fd, "RBS1", 4) == 4;
    for (int band = 0; ok && band < BAND_COUNT; ++band)
    {
        const struct station *station = band == changed ? replacement : &stations[band];
        uint8_t data[] = {station->from, station->from >> 8,
                          station->to, station->to >> 8, station->visible};
        ok = rb->write(fd, data, sizeof(data)) == sizeof(data) &&
             rb->write(fd, station->name, sizeof(station->name)) == sizeof(station->name) &&
             rb->write(fd, station->genre, sizeof(station->genre)) == sizeof(station->genre) &&
             rb->write(fd, station->composer, sizeof(station->composer)) == sizeof(station->composer);
    }
    if (rb->close(fd) < 0)
        ok = false;
    if (ok && rb->rename(STATIONS_PATH ".tmp", STATIONS_PATH) == 0)
        return true;
    rb->remove(STATIONS_PATH ".tmp");
    return false;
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
    label(24, 63, GREEN, tuner_name(pending));
    if (is_era(pending))
        label(24, 80, DIM, station_name(pending));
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

/* the presets with their own filters; the other stations are matched in
 * the database (stale_bands) */
static uint16_t track_bands(long release_year)
{
    uint16_t bands = TRACK_AVAILABLE | 1u << RANDOM_FM;
    if (release_year >= 1970 && release_year <= 2019)
        bands |= 1u << (ERA_70 + (release_year - 1970) / 10);
    if (release_year >= 1990 && release_year <= 2009)
        bands |= 1u << NINETIES;
    return bands;
}

static bool catalog_filename(const char *filename, size_t size)
{
    return filename[0] == '/' && size <= MAX_PATH &&
           !rb->strchr(filename, '\n') && !rb->strchr(filename, '\r');
}

/* Matching a track to a station, from 1.3.0 unchanged: the years, the
 * genre (case ignored) and one label of the composer tag (labels split
 * at ";", compared with Unicode 15.1 case folding). */
struct label_span {
    const unsigned char *text;
    size_t size;
};

struct fold_range {
    uint32_t first, last;
    int32_t delta;
    uint8_t step;
};

struct fold_expansion {
    uint32_t code, folded[3];
};

/* Fold tables: begin */
/* Unicode 15.1.0 default case folding. */
static const struct fold_range fold_ranges[] = {
    {0xb5, 0xb5, 775, 1},
    {0xc0, 0xd6, 32, 1},
    {0xd8, 0xde, 32, 1},
    {0x100, 0x12e, 1, 2},
    {0x132, 0x136, 1, 2},
    {0x139, 0x147, 1, 2},
    {0x14a, 0x176, 1, 2},
    {0x178, 0x178, -121, 1},
    {0x179, 0x17d, 1, 2},
    {0x17f, 0x17f, -268, 1},
    {0x181, 0x181, 210, 1},
    {0x182, 0x184, 1, 2},
    {0x186, 0x186, 206, 1},
    {0x187, 0x187, 1, 1},
    {0x189, 0x18a, 205, 1},
    {0x18b, 0x18b, 1, 1},
    {0x18e, 0x18e, 79, 1},
    {0x18f, 0x18f, 202, 1},
    {0x190, 0x190, 203, 1},
    {0x191, 0x191, 1, 1},
    {0x193, 0x193, 205, 1},
    {0x194, 0x194, 207, 1},
    {0x196, 0x196, 211, 1},
    {0x197, 0x197, 209, 1},
    {0x198, 0x198, 1, 1},
    {0x19c, 0x19c, 211, 1},
    {0x19d, 0x19d, 213, 1},
    {0x19f, 0x19f, 214, 1},
    {0x1a0, 0x1a4, 1, 2},
    {0x1a6, 0x1a6, 218, 1},
    {0x1a7, 0x1a7, 1, 1},
    {0x1a9, 0x1a9, 218, 1},
    {0x1ac, 0x1ac, 1, 1},
    {0x1ae, 0x1ae, 218, 1},
    {0x1af, 0x1af, 1, 1},
    {0x1b1, 0x1b2, 217, 1},
    {0x1b3, 0x1b5, 1, 2},
    {0x1b7, 0x1b7, 219, 1},
    {0x1b8, 0x1b8, 1, 1},
    {0x1bc, 0x1bc, 1, 1},
    {0x1c4, 0x1c4, 2, 1},
    {0x1c5, 0x1c5, 1, 1},
    {0x1c7, 0x1c7, 2, 1},
    {0x1c8, 0x1c8, 1, 1},
    {0x1ca, 0x1ca, 2, 1},
    {0x1cb, 0x1db, 1, 2},
    {0x1de, 0x1ee, 1, 2},
    {0x1f1, 0x1f1, 2, 1},
    {0x1f2, 0x1f4, 1, 2},
    {0x1f6, 0x1f6, -97, 1},
    {0x1f7, 0x1f7, -56, 1},
    {0x1f8, 0x21e, 1, 2},
    {0x220, 0x220, -130, 1},
    {0x222, 0x232, 1, 2},
    {0x23a, 0x23a, 10795, 1},
    {0x23b, 0x23b, 1, 1},
    {0x23d, 0x23d, -163, 1},
    {0x23e, 0x23e, 10792, 1},
    {0x241, 0x241, 1, 1},
    {0x243, 0x243, -195, 1},
    {0x244, 0x244, 69, 1},
    {0x245, 0x245, 71, 1},
    {0x246, 0x24e, 1, 2},
    {0x345, 0x345, 116, 1},
    {0x370, 0x372, 1, 2},
    {0x376, 0x376, 1, 1},
    {0x37f, 0x37f, 116, 1},
    {0x386, 0x386, 38, 1},
    {0x388, 0x38a, 37, 1},
    {0x38c, 0x38c, 64, 1},
    {0x38e, 0x38f, 63, 1},
    {0x391, 0x3a1, 32, 1},
    {0x3a3, 0x3ab, 32, 1},
    {0x3c2, 0x3c2, 1, 1},
    {0x3cf, 0x3cf, 8, 1},
    {0x3d0, 0x3d0, -30, 1},
    {0x3d1, 0x3d1, -25, 1},
    {0x3d5, 0x3d5, -15, 1},
    {0x3d6, 0x3d6, -22, 1},
    {0x3d8, 0x3ee, 1, 2},
    {0x3f0, 0x3f0, -54, 1},
    {0x3f1, 0x3f1, -48, 1},
    {0x3f4, 0x3f4, -60, 1},
    {0x3f5, 0x3f5, -64, 1},
    {0x3f7, 0x3f7, 1, 1},
    {0x3f9, 0x3f9, -7, 1},
    {0x3fa, 0x3fa, 1, 1},
    {0x3fd, 0x3ff, -130, 1},
    {0x400, 0x40f, 80, 1},
    {0x410, 0x42f, 32, 1},
    {0x460, 0x480, 1, 2},
    {0x48a, 0x4be, 1, 2},
    {0x4c0, 0x4c0, 15, 1},
    {0x4c1, 0x4cd, 1, 2},
    {0x4d0, 0x52e, 1, 2},
    {0x531, 0x556, 48, 1},
    {0x10a0, 0x10c5, 7264, 1},
    {0x10c7, 0x10c7, 7264, 1},
    {0x10cd, 0x10cd, 7264, 1},
    {0x13f8, 0x13fd, -8, 1},
    {0x1c80, 0x1c80, -6222, 1},
    {0x1c81, 0x1c81, -6221, 1},
    {0x1c82, 0x1c82, -6212, 1},
    {0x1c83, 0x1c84, -6210, 1},
    {0x1c85, 0x1c85, -6211, 1},
    {0x1c86, 0x1c86, -6204, 1},
    {0x1c87, 0x1c87, -6180, 1},
    {0x1c88, 0x1c88, 35267, 1},
    {0x1c90, 0x1cba, -3008, 1},
    {0x1cbd, 0x1cbf, -3008, 1},
    {0x1e00, 0x1e94, 1, 2},
    {0x1e9b, 0x1e9b, -58, 1},
    {0x1ea0, 0x1efe, 1, 2},
    {0x1f08, 0x1f0f, -8, 1},
    {0x1f18, 0x1f1d, -8, 1},
    {0x1f28, 0x1f2f, -8, 1},
    {0x1f38, 0x1f3f, -8, 1},
    {0x1f48, 0x1f4d, -8, 1},
    {0x1f59, 0x1f5f, -8, 2},
    {0x1f68, 0x1f6f, -8, 1},
    {0x1fb8, 0x1fb9, -8, 1},
    {0x1fba, 0x1fbb, -74, 1},
    {0x1fbe, 0x1fbe, -7173, 1},
    {0x1fc8, 0x1fcb, -86, 1},
    {0x1fd8, 0x1fd9, -8, 1},
    {0x1fda, 0x1fdb, -100, 1},
    {0x1fe8, 0x1fe9, -8, 1},
    {0x1fea, 0x1feb, -112, 1},
    {0x1fec, 0x1fec, -7, 1},
    {0x1ff8, 0x1ff9, -128, 1},
    {0x1ffa, 0x1ffb, -126, 1},
    {0x2126, 0x2126, -7517, 1},
    {0x212a, 0x212a, -8383, 1},
    {0x212b, 0x212b, -8262, 1},
    {0x2132, 0x2132, 28, 1},
    {0x2160, 0x216f, 16, 1},
    {0x2183, 0x2183, 1, 1},
    {0x24b6, 0x24cf, 26, 1},
    {0x2c00, 0x2c2f, 48, 1},
    {0x2c60, 0x2c60, 1, 1},
    {0x2c62, 0x2c62, -10743, 1},
    {0x2c63, 0x2c63, -3814, 1},
    {0x2c64, 0x2c64, -10727, 1},
    {0x2c67, 0x2c6b, 1, 2},
    {0x2c6d, 0x2c6d, -10780, 1},
    {0x2c6e, 0x2c6e, -10749, 1},
    {0x2c6f, 0x2c6f, -10783, 1},
    {0x2c70, 0x2c70, -10782, 1},
    {0x2c72, 0x2c72, 1, 1},
    {0x2c75, 0x2c75, 1, 1},
    {0x2c7e, 0x2c7f, -10815, 1},
    {0x2c80, 0x2ce2, 1, 2},
    {0x2ceb, 0x2ced, 1, 2},
    {0x2cf2, 0x2cf2, 1, 1},
    {0xa640, 0xa66c, 1, 2},
    {0xa680, 0xa69a, 1, 2},
    {0xa722, 0xa72e, 1, 2},
    {0xa732, 0xa76e, 1, 2},
    {0xa779, 0xa77b, 1, 2},
    {0xa77d, 0xa77d, -35332, 1},
    {0xa77e, 0xa786, 1, 2},
    {0xa78b, 0xa78b, 1, 1},
    {0xa78d, 0xa78d, -42280, 1},
    {0xa790, 0xa792, 1, 2},
    {0xa796, 0xa7a8, 1, 2},
    {0xa7aa, 0xa7aa, -42308, 1},
    {0xa7ab, 0xa7ab, -42319, 1},
    {0xa7ac, 0xa7ac, -42315, 1},
    {0xa7ad, 0xa7ad, -42305, 1},
    {0xa7ae, 0xa7ae, -42308, 1},
    {0xa7b0, 0xa7b0, -42258, 1},
    {0xa7b1, 0xa7b1, -42282, 1},
    {0xa7b2, 0xa7b2, -42261, 1},
    {0xa7b3, 0xa7b3, 928, 1},
    {0xa7b4, 0xa7c2, 1, 2},
    {0xa7c4, 0xa7c4, -48, 1},
    {0xa7c5, 0xa7c5, -42307, 1},
    {0xa7c6, 0xa7c6, -35384, 1},
    {0xa7c7, 0xa7c9, 1, 2},
    {0xa7d0, 0xa7d0, 1, 1},
    {0xa7d6, 0xa7d8, 1, 2},
    {0xa7f5, 0xa7f5, 1, 1},
    {0xab70, 0xabbf, -38864, 1},
    {0xff21, 0xff3a, 32, 1},
    {0x10400, 0x10427, 40, 1},
    {0x104b0, 0x104d3, 40, 1},
    {0x10570, 0x1057a, 39, 1},
    {0x1057c, 0x1058a, 39, 1},
    {0x1058c, 0x10592, 39, 1},
    {0x10594, 0x10595, 39, 1},
    {0x10c80, 0x10cb2, 64, 1},
    {0x118a0, 0x118bf, 32, 1},
    {0x16e40, 0x16e5f, 32, 1},
    {0x1e900, 0x1e921, 34, 1},
};

static const struct fold_expansion fold_expansions[] = {
    {0xdf, {0x73, 0x73, 0x0}},
    {0x130, {0x69, 0x307, 0x0}},
    {0x149, {0x2bc, 0x6e, 0x0}},
    {0x1f0, {0x6a, 0x30c, 0x0}},
    {0x390, {0x3b9, 0x308, 0x301}},
    {0x3b0, {0x3c5, 0x308, 0x301}},
    {0x587, {0x565, 0x582, 0x0}},
    {0x1e96, {0x68, 0x331, 0x0}},
    {0x1e97, {0x74, 0x308, 0x0}},
    {0x1e98, {0x77, 0x30a, 0x0}},
    {0x1e99, {0x79, 0x30a, 0x0}},
    {0x1e9a, {0x61, 0x2be, 0x0}},
    {0x1e9e, {0x73, 0x73, 0x0}},
    {0x1f50, {0x3c5, 0x313, 0x0}},
    {0x1f52, {0x3c5, 0x313, 0x300}},
    {0x1f54, {0x3c5, 0x313, 0x301}},
    {0x1f56, {0x3c5, 0x313, 0x342}},
    {0x1f80, {0x1f00, 0x3b9, 0x0}},
    {0x1f81, {0x1f01, 0x3b9, 0x0}},
    {0x1f82, {0x1f02, 0x3b9, 0x0}},
    {0x1f83, {0x1f03, 0x3b9, 0x0}},
    {0x1f84, {0x1f04, 0x3b9, 0x0}},
    {0x1f85, {0x1f05, 0x3b9, 0x0}},
    {0x1f86, {0x1f06, 0x3b9, 0x0}},
    {0x1f87, {0x1f07, 0x3b9, 0x0}},
    {0x1f88, {0x1f00, 0x3b9, 0x0}},
    {0x1f89, {0x1f01, 0x3b9, 0x0}},
    {0x1f8a, {0x1f02, 0x3b9, 0x0}},
    {0x1f8b, {0x1f03, 0x3b9, 0x0}},
    {0x1f8c, {0x1f04, 0x3b9, 0x0}},
    {0x1f8d, {0x1f05, 0x3b9, 0x0}},
    {0x1f8e, {0x1f06, 0x3b9, 0x0}},
    {0x1f8f, {0x1f07, 0x3b9, 0x0}},
    {0x1f90, {0x1f20, 0x3b9, 0x0}},
    {0x1f91, {0x1f21, 0x3b9, 0x0}},
    {0x1f92, {0x1f22, 0x3b9, 0x0}},
    {0x1f93, {0x1f23, 0x3b9, 0x0}},
    {0x1f94, {0x1f24, 0x3b9, 0x0}},
    {0x1f95, {0x1f25, 0x3b9, 0x0}},
    {0x1f96, {0x1f26, 0x3b9, 0x0}},
    {0x1f97, {0x1f27, 0x3b9, 0x0}},
    {0x1f98, {0x1f20, 0x3b9, 0x0}},
    {0x1f99, {0x1f21, 0x3b9, 0x0}},
    {0x1f9a, {0x1f22, 0x3b9, 0x0}},
    {0x1f9b, {0x1f23, 0x3b9, 0x0}},
    {0x1f9c, {0x1f24, 0x3b9, 0x0}},
    {0x1f9d, {0x1f25, 0x3b9, 0x0}},
    {0x1f9e, {0x1f26, 0x3b9, 0x0}},
    {0x1f9f, {0x1f27, 0x3b9, 0x0}},
    {0x1fa0, {0x1f60, 0x3b9, 0x0}},
    {0x1fa1, {0x1f61, 0x3b9, 0x0}},
    {0x1fa2, {0x1f62, 0x3b9, 0x0}},
    {0x1fa3, {0x1f63, 0x3b9, 0x0}},
    {0x1fa4, {0x1f64, 0x3b9, 0x0}},
    {0x1fa5, {0x1f65, 0x3b9, 0x0}},
    {0x1fa6, {0x1f66, 0x3b9, 0x0}},
    {0x1fa7, {0x1f67, 0x3b9, 0x0}},
    {0x1fa8, {0x1f60, 0x3b9, 0x0}},
    {0x1fa9, {0x1f61, 0x3b9, 0x0}},
    {0x1faa, {0x1f62, 0x3b9, 0x0}},
    {0x1fab, {0x1f63, 0x3b9, 0x0}},
    {0x1fac, {0x1f64, 0x3b9, 0x0}},
    {0x1fad, {0x1f65, 0x3b9, 0x0}},
    {0x1fae, {0x1f66, 0x3b9, 0x0}},
    {0x1faf, {0x1f67, 0x3b9, 0x0}},
    {0x1fb2, {0x1f70, 0x3b9, 0x0}},
    {0x1fb3, {0x3b1, 0x3b9, 0x0}},
    {0x1fb4, {0x3ac, 0x3b9, 0x0}},
    {0x1fb6, {0x3b1, 0x342, 0x0}},
    {0x1fb7, {0x3b1, 0x342, 0x3b9}},
    {0x1fbc, {0x3b1, 0x3b9, 0x0}},
    {0x1fc2, {0x1f74, 0x3b9, 0x0}},
    {0x1fc3, {0x3b7, 0x3b9, 0x0}},
    {0x1fc4, {0x3ae, 0x3b9, 0x0}},
    {0x1fc6, {0x3b7, 0x342, 0x0}},
    {0x1fc7, {0x3b7, 0x342, 0x3b9}},
    {0x1fcc, {0x3b7, 0x3b9, 0x0}},
    {0x1fd2, {0x3b9, 0x308, 0x300}},
    {0x1fd3, {0x3b9, 0x308, 0x301}},
    {0x1fd6, {0x3b9, 0x342, 0x0}},
    {0x1fd7, {0x3b9, 0x308, 0x342}},
    {0x1fe2, {0x3c5, 0x308, 0x300}},
    {0x1fe3, {0x3c5, 0x308, 0x301}},
    {0x1fe4, {0x3c1, 0x313, 0x0}},
    {0x1fe6, {0x3c5, 0x342, 0x0}},
    {0x1fe7, {0x3c5, 0x308, 0x342}},
    {0x1ff2, {0x1f7c, 0x3b9, 0x0}},
    {0x1ff3, {0x3c9, 0x3b9, 0x0}},
    {0x1ff4, {0x3ce, 0x3b9, 0x0}},
    {0x1ff6, {0x3c9, 0x342, 0x0}},
    {0x1ff7, {0x3c9, 0x342, 0x3b9}},
    {0x1ffc, {0x3c9, 0x3b9, 0x0}},
    {0xfb00, {0x66, 0x66, 0x0}},
    {0xfb01, {0x66, 0x69, 0x0}},
    {0xfb02, {0x66, 0x6c, 0x0}},
    {0xfb03, {0x66, 0x66, 0x69}},
    {0xfb04, {0x66, 0x66, 0x6c}},
    {0xfb05, {0x73, 0x74, 0x0}},
    {0xfb06, {0x73, 0x74, 0x0}},
    {0xfb13, {0x574, 0x576, 0x0}},
    {0xfb14, {0x574, 0x565, 0x0}},
    {0xfb15, {0x574, 0x56b, 0x0}},
    {0xfb16, {0x57e, 0x576, 0x0}},
    {0xfb17, {0x574, 0x56d, 0x0}},
};
/* Fold tables: end */

static uint32_t read_utf8(const unsigned char **cursor, const unsigned char *end)
{
    const unsigned char *text = *cursor;
    unsigned first = *text++;
    *cursor = text;
    if (first < 0x80)
        return first;

    /* Preserve malformed bytes individually so unrelated labels stay distinct. */
    uint32_t invalid = 0x110000 + first;
    if (first < 0xc2 || first > 0xf4)
        return invalid;
    unsigned count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    if ((size_t)(end - text) < count)
        return invalid;
    uint32_t code = first & (0x7f >> (count + 1));
    for (unsigned i = 0; i < count; ++i)
    {
        if ((text[i] & 0xc0) != 0x80)
            return invalid;
        code = (code << 6) | (text[i] & 0x3f);
    }
    if ((count == 2 && code < 0x800) || (count == 3 && code < 0x10000) ||
        code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
        return invalid;
    *cursor = text + count;
    return code;
}

static bool label_space(uint32_t code)
{
    return code == ' ' || (code >= '\t' && code <= '\r') || code == 0x85 ||
           code == 0xa0 || code == 0x1680 || (code >= 0x2000 && code <= 0x200a) ||
           code == 0x2028 || code == 0x2029 || code == 0x202f ||
           code == 0x205f || code == 0x3000;
}

static struct label_span trimmed_label(const char *text, size_t size)
{
    const unsigned char *start = (const unsigned char *)text;
    const unsigned char *end = start + size;
    while (start < end)
    {
        const unsigned char *next = start;
        if (!label_space(read_utf8(&next, end)))
            break;
        start = next;
    }
    while (end > start)
    {
        const unsigned char *last = end - 1;
        while (last > start && (*last & 0xc0) == 0x80)
            --last;
        const unsigned char *next = last;
        if (!label_space(read_utf8(&next, end)) || next != end)
            break;
        end = last;
    }
    return (struct label_span) {start, end - start};
}

static struct label_span raw_label(const char *text)
{
    return (struct label_span) {(const unsigned char *)text, rb->strlen(text)};
}

static bool missing_label(struct label_span label)
{
    return !label.size ||
           (label.size == sizeof(UNTAGGED) - 1 &&
            !rb->strncasecmp((const char *)label.text, UNTAGGED, label.size));
}

struct fold_cursor {
    const unsigned char *next, *end;
    uint32_t pending[2];
};

static struct fold_cursor fold_label(struct label_span label)
{
    return (struct fold_cursor) {.next = label.text, .end = label.text + label.size};
}

static uint32_t next_folded(struct fold_cursor *cursor)
{
    if (cursor->pending[0])
    {
        uint32_t code = cursor->pending[0];
        cursor->pending[0] = cursor->pending[1];
        cursor->pending[1] = 0;
        return code;
    }
    if (cursor->next == cursor->end)
        return 0;

    uint32_t code = read_utf8(&cursor->next, cursor->end);
    if (code < 128)
        return code >= 'A' && code <= 'Z' ? code + ('a' - 'A') : code;

    size_t low = 0, high = ARRAYLEN(fold_ranges);
    while (low < high)
    {
        size_t mid = low + (high - low) / 2;
        const struct fold_range *range = &fold_ranges[mid];
        if (code < range->first)
            high = mid;
        else if (code > range->last)
            low = mid + 1;
        else if (range->step == 1 || ((code - range->first) & 1) == 0)
            return code + range->delta;
        else
            break;
    }

    low = 0;
    high = ARRAYLEN(fold_expansions);
    while (low < high)
    {
        size_t mid = low + (high - low) / 2;
        const struct fold_expansion *entry = &fold_expansions[mid];
        if (code < entry->code)
            high = mid;
        else if (code > entry->code)
            low = mid + 1;
        else
        {
            cursor->pending[0] = entry->folded[1];
            cursor->pending[1] = entry->folded[2];
            return entry->folded[0];
        }
    }
    return code;
}

static int compare_labels(struct label_span a, struct label_span b)
{
    struct fold_cursor left = fold_label(a), right = fold_label(b);
    for (;;)
    {
        uint32_t x = next_folded(&left), y = next_folded(&right);
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            return 0;
    }
}

static bool next_composer_label(const char **cursor, struct label_span *label)
{
    while (*cursor)
    {
        const char *start = *cursor;
        const char *separator = rb->strchr(start, ';');
        size_t size = separator ? (size_t)(separator - start) : rb->strlen(start);
        *cursor = separator ? separator + 1 : NULL;
        *label = trimmed_label(start, size);
        if (!missing_label(*label))
            return true;
    }
    return false;
}

static bool composer_matches(const char *composer, const char *filter)
{
    struct label_span wanted = trimmed_label(filter, rb->strlen(filter));
    if (missing_label(wanted))
        return false;

    /* Older versions let users save the whole value, including any separators. */
    if (rb->strchr(filter, ';'))
        return !compare_labels(trimmed_label(composer, rb->strlen(composer)), wanted);

    struct label_span label;
    while (next_composer_label(&composer, &label))
        if (!compare_labels(label, wanted))
            return true;
    return false;
}

static bool station_matches(const struct station *station, long release_year, char *tag)
{
    if ((station->from || station->to) &&
        (release_year <= 0 || (station->from && release_year < station->from) ||
                              (station->to && release_year > station->to)))
        return false;
    if (station->genre[0] &&
        (!rb->tagcache_retrieve(&search, search.idx_id, tag_genre, tag, TAGCACHE_BUFSZ) ||
         !rb->strcmp(tag, UNTAGGED) || rb->strcasecmp(tag, station->genre)))
        return false;
    return !station->composer[0] ||
           (rb->tagcache_retrieve(&search, search.idx_id, tag_composer, tag, TAGCACHE_BUFSZ) &&
            composer_matches(tag, station->composer));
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

/* While the database is read: the tuner moves while it tunes in, and with
 * cancel Menu stops the reading. Returns the action that stops it, else 0. */
static int scan_event(long *refresh, bool indexing, bool cancel)
{
    if (TIME_BEFORE(*rb->current_tick, *refresh))
        return 0;
    int interval = HZ / 8;
    if (pending >= 0)
    {
        draw_tuning(indexing);
#ifdef IPOD_6G
        if (gs_active)
            interval = GS_NEEDLE_FRAME_TICKS;
#endif
    }
    *refresh = *rb->current_tick + interval;
    int action = cancel ? get_key(TIMEOUT_NOBLOCK) : ACTION_NONE;
    rb->yield();
    return action == ACTION_STD_CANCEL || action == SYS_USB_CONNECTED ? action : 0;
}

/* The database search returns music only: in the fork the search of a
 * plugin returns one media type, music unless it asks for another
 * (docs/ipod6g-database-media-types.md), so podcasts and audiobooks are
 * never played as music. A station being tuned in that the years alone do
 * not give is matched in the same pass. */
static bool read_catalog(void)
{
    char filename[TAGCACHE_BUFSZ], tag[TAGCACHE_BUFSZ];
    uint32_t offset = 0;
    uint16_t tune_mask = pending >= 0 ? stale_bands & (1u << pending) : 0;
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
        int action = scan_event(&refresh, true, true);
        if (action)
        {
            rb->tagcache_search_finish(&search);
            discard_catalog();
            if (action == SYS_USB_CONNECTED)
                handle_usb(action);
            return false;
        }

        size_t size = rb->strlen(filename) + 1;
        if (!catalog_filename(filename, size))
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
        uint32_t key = tagged ? artist_key(tag) : 0;
        uint16_t bands = track_bands(release_year);
        if (tune_mask)
        {
            bands &= ~tune_mask;
            if (station_matches(&stations[pending], release_year, tag))
                bands |= tune_mask;
        }
        if (!catalog_write(filename, size))
        {
            notice(LANG_RBRADIO_NO_CATALOG);
            ok = false;
            break;
        }
        library[library_count++] = (struct library_track) {offset, key, bands, 0};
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
    stale_bands &= ~tune_mask;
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

/* The tracks of a station the catalog's years do not give: the database
 * read again in the catalog's order (candidates hold the matches for a
 * moment). A database changed since the catalog keeps the old queue. */
static bool refresh_station(int band)
{
    const struct station *station = &stations[band];
    uint16_t mask = 1u << band;
    if (!station->from && !station->to && !station->genre[0] && !station->composer[0])
    {
        for (unsigned int i = 0; i < library_count; ++i)
            candidates[i] = 1;
    }
    else
    {
        if (!rb->tagcache_get_stat()->ready || !rb->tagcache_search(&search, tag_filename))
        {
            rb->tagcache_search_finish(&search);
            notice(LANG_RBRADIO_NO_DATABASE);
            return false;
        }

        char filename[TAGCACHE_BUFSZ], tag[TAGCACHE_BUFSZ];
        unsigned int i = 0;
        bool matches_catalog = true;
        long refresh = *rb->current_tick;
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(true);
#endif
        while (rb->tagcache_get_next(&search, filename, sizeof(filename)))
        {
            /* Menu cancels only while tuning in: at the end of a batch the
             * keys belong to the screen */
            int action = scan_event(&refresh, false, pending >= 0);
            if (action)
            {
                rb->tagcache_search_finish(&search);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
                rb->cpu_boost(false);
#endif
                if (action == SYS_USB_CONNECTED)
                    handle_usb(action);
                return false;
            }
            if (!catalog_filename(filename, rb->strlen(filename) + 1))
                continue;

            /* A Database update may change the order or number of entries.
               Keep the old station queue if this is a different snapshot. */
            if (i == library_count || !read_path(i) || rb->strcmp(path, filename))
            {
                matches_catalog = false;
                break;
            }

            long release_year = rb->tagcache_get_numeric(&search, tag_year);
            candidates[i++] = station_matches(station, release_year, tag);
        }
        rb->tagcache_search_finish(&search);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
        rb->cpu_boost(false);
#endif
        if (!matches_catalog || i != library_count)
        {
            notice(LANG_RBRADIO_DB_CHANGED);
            return false;
        }
    }

    for (unsigned int i = 0; i < library_count; ++i)
    {
        library[i].bands &= ~mask;
        if (candidates[i] && (library[i].bands & TRACK_AVAILABLE))
            library[i].bands |= mask;
        library[i].played &= ~mask;
    }
    stale_bands &= ~mask;
    queues[band] = (struct station_queue) {.last = -1};
    return true;
}

static unsigned int collect(uint16_t mask, bool reset)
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
    uint16_t mask = 1u << band;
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

/* from 1.3.0: a seamless rewind (audio_ff_rewind(0)) could leave the old
 * audio playing from the PCM buffer; the track starts again, paused if it
 * was */
static void restart_track(void)
{
    if (active < 0 || !now_path[0])
        return;

    bool paused = (rb->audio_status() & AUDIO_STATUS_PAUSE) != 0;
    start_at(position, 0);
    if (paused)
        rb->audio_pause();
}

static bool start_queue(int band, bool surprise, bool defer_playback)
{
#ifndef IPOD_6G
    (void)defer_playback;
#endif
    struct station_queue *queue = &queues[band];
    unsigned long start = 0;
    if (queue->next >= queue->length && !fill_queue(band))
    {
        notice(band == RANDOM_FM ? LANG_RBRADIO_NO_TRACKS :
               is_era(band) ? LANG_RBRADIO_NO_ERA_TRACKS : LANG_RBRADIO_NO_MATCH);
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

static void capture_track(void);

/* a station changed in the editor is matched again first */
static bool load_queue(int band, bool surprise, bool defer_playback)
{
    uint16_t mask = 1u << band;
    if (!(stale_bands & mask))
        return start_queue(band, surprise, defer_playback);

    struct station_queue previous = queues[band];
    if (!refresh_station(band))
        return false;
    if (start_queue(band, surprise, defer_playback))
        return true;
    if (active == band)
    {
        /* A failed retune leaves the current Rockbox playlist running. */
        queues[band] = previous;
        stale_bands |= mask;
    }
    return false;
}

static void begin_tune(int band, bool surprise)
{
    screen = RADIO;
    if (band < 0)
    {
        notice(LANG_RBRADIO_NO_VISIBLE);
        return;
    }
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
    if (band == active && !(stale_bands & (1u << band)))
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
    /* from 1.4.0: the track playing now, not the one seen last */
    if (active >= 0)
        capture_track();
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
        needle_final_x = gs_needle_x(band_freq(band));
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
    format_mhz(frequency, sizeof(frequency), band_freq(band));
    frame("FM RECEIVER");
    rb->lcd_set_foreground(HEADER);
    rb->lcd_fillrect(16, 42, 288, 39);
    label(24, 48, GREEN, tuner_name(band));
    label(24, 63, DIM, is_era(band) ? station_name(band) : frequency);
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

/* ----------------------------------------------------------- the lists */

/* Names from 1.3.0: the name a station gets from its filters. Like the
 * presets' names they stay English (DESIGN.md 5.15). */
static bool has_text(const char *text)
{
    return trimmed_label(text, rb->strlen(text)).size != 0;
}

static bool has_filters(const struct station *station)
{
    return station->from || station->to || has_text(station->genre) || has_text(station->composer);
}

static size_t append_name(char *name, struct label_span label, size_t budget)
{
    size_t size = MIN(label.size, budget);
    while (size && size < label.size && (label.text[size] & 0xc0) == 0x80)
        --size;
    while (size && label.text[size - 1] == ' ')
        --size;
    rb->memcpy(name, label.text, size);
    name[size] = '\0';
    return size;
}

static void suggest_name(char *name)
{
    char years[20] = "";
    if (draft.from && draft.to && draft.from != draft.to)
        rb->snprintf(years, sizeof(years), "%u-%u", (unsigned)draft.from, (unsigned)draft.to);
    else if (draft.from && draft.to)
        rb->snprintf(years, sizeof(years), "%u", (unsigned)draft.from);
    else if (draft.from)
        rb->snprintf(years, sizeof(years), "From %u", (unsigned)draft.from);
    else if (draft.to)
        rb->snprintf(years, sizeof(years), "Through %u", (unsigned)draft.to);

    struct label_span composer = trimmed_label(draft.composer, rb->strlen(draft.composer));
    struct label_span genre = trimmed_label(draft.genre, rb->strlen(draft.genre));
    if (!composer.size && !genre.size)
    {
        rb->snprintf(name, STATION_NAME_SIZE, "%s FM", years[0] ? years : "Library");
        return;
    }

    char suffix[24];
    if (years[0])
        rb->snprintf(suffix, sizeof(suffix), " %s%s", years, composer.size ? "" : " FM");
    else
        rb->strlcpy(suffix, composer.size ? "" : " FM", sizeof(suffix));

    size_t available = STATION_NAME_SIZE - 1 - rb->strlen(suffix);
    size_t written;
    if (composer.size && genre.size)
    {
        size_t genre_room = MIN(genre.size, (available - 3) / 3);
        written = append_name(name, composer, available - 3 - genre_room);
        rb->memcpy(name + written, " / ", 3);
        written += 3;
        written += append_name(name + written, genre, available - written);
    }
    else
        written = append_name(name, composer.size ? composer : genre, available);
    rb->strlcpy(name + written, suffix, STATION_NAME_SIZE - written);
}
/* the name of the station in the editor: its own, the preset's label,
 * else the one from its filters */
static const char *draft_name(char *buf)
{
    if (draft.name[0])
        return draft.name;
    if (edit_band < FIRST_CUSTOM)
        return preset_label(edit_band);
    if (!has_filters(&draft))
        return TXT(LANG_RBRADIO_AUTOMATIC);
    suggest_name(buf);
    return buf;
}

/* what "Use Suggestion" gives: a preset with its own filters keeps its
 * label */
static const char *name_suggestion(char *buf)
{
    if (edit_band < FIRST_CUSTOM)
    {
        struct station preset;
        default_station(edit_band, &preset);
        if (same_filters(&draft, &preset))
            return preset_label(edit_band);
    }
    suggest_name(buf);
    return buf;
}

/* The values of the genre or the composer tag (1.3.0): the labels are kept
 * in the candidates, which no queue uses while the list is open (see
 * plugin_start()); the composer's labels without doubles (by a hash). */
struct tag_picker {
    uint16_t *items;
    size_t tail;
    unsigned count, slots;
};
static struct tag_picker picker;
static int picker_tag;                  /* tag_genre or tag_composer */

static const char *picker_label(uint16_t offset)
{
    return (const char *)candidates + offset;
}

/* the preview of a station (1.4.0): how many tracks match, five titles */
struct station_preview {
    unsigned int count;
    unsigned int samples;
    char titles[PREVIEW_SAMPLES][96];
};
static struct station_preview preview;

static int menu_length(void)
{
    switch (screen)
    {
    case EDIT_YEAR:
        return 2 + YEAR_LAST - YEAR_FIRST;
    case PICK_TAG:
        return picker.count + 2;
    case PREVIEW:
        return preview.samples + 1;
    default:
        return menu_count;
    }
}

/* the item of a row (a band, menu_item, edit_item, ...); in the long lists
 * (years, tags, preview) the row itself */
static int menu_item(int row)
{
    if (screen == EDIT_YEAR || screen == PICK_TAG || screen == PREVIEW)
        return row;
    return row >= 0 && row < menu_count ? menu_items[row] : -1;
}

/* the rows of a list and the selected one: focus is an item, in the year
 * list the year (0 "Any"), in the other long lists the row */
static void build_menu(enum radio_screen view, int focus)
{
    screen = view;
    menu_count = 0;
    switch (view)
    {
    case STATIONS:
        if (visible_station(RANDOM_FM))
            menu_items[menu_count++] = RANDOM_FM;
        for (int band = ERA_70; band <= ERA_10; ++band)
            if (visible_station(band))
            {
                menu_items[menu_count++] = ERA_GROUP;
                break;
            }
        for (int band = NINETIES; band < BAND_COUNT; ++band)
            if (visible_station(band))
                menu_items[menu_count++] = band;
        menu_items[menu_count++] = OPEN_SETTINGS;
        menu_items[menu_count++] = MANAGE_STATIONS;
#ifdef IPOD_6G
        /* the lists of the theme have no "Exit": Menu leaves the radio */
        if (!gs_active)
#endif
            menu_items[menu_count++] = EXIT_RADIO;
        if (is_era(focus))
            focus = ERA_GROUP;
        break;
    case ERAS:
        for (int band = ERA_70; band <= ERA_10; ++band)
            if (visible_station(band))
                menu_items[menu_count++] = band;
        break;
    case SETTINGS:
        for (int i = 0; i < SAVED_BAND; ++i)
            menu_items[menu_count++] = i;
        break;
    case MANAGE:
        menu_items[menu_count++] = ADD_STATION;
        for (int band = 0; band < BAND_COUNT; ++band)
            if (station_exists(band))
                menu_items[menu_count++] = band;
        break;
    case EDIT:
    {
        int last = station_exists(edit_band) ? RESET_DELETE : SAVE_STATION;
        for (int i = 0; i <= last; ++i)
            menu_items[menu_count++] = i;
        break;
    }
    case NAME_OPTIONS:
        menu_items[menu_count++] = USE_SUGGESTION;
        menu_items[menu_count++] = OWN_NAME;
        break;
    case CONFIRM_DELETE:
        menu_items[menu_count++] = KEEP_STATION;
        menu_items[menu_count++] = DELETE_STATION;
        break;
    case EDIT_YEAR:
        focus = focus >= YEAR_FIRST && focus <= YEAR_LAST ?
                focus - YEAR_FIRST + 1 : 0;
        break;
    default:
        break;
    }

    selected = 0;
    if (view == EDIT_YEAR || view == PICK_TAG || view == PREVIEW)
        selected = MIN(MAX(focus, 0), menu_length() - 1);
    else
        for (int i = 0; i < menu_count; ++i)
            if (menu_items[i] == focus)
                selected = i;
}

static const char *row_text(int row, char *buf, size_t len)
{
    int item = menu_item(row);
    switch (screen)
    {
    case SETTINGS:
        return TXT(setting_label[item]);
    case ERAS:
        return station_name(item);
    case EDIT:
        if (item == RESET_DELETE)
            return TXT(edit_band < FIRST_CUSTOM ? LANG_RBRADIO_RESTORE :
                                                  LANG_RBRADIO_DELETE);
        return TXT(edit_label[item]);
    case NAME_OPTIONS:
        return TXT(item == USE_SUGGESTION ? LANG_RBRADIO_USE_SUGGESTION :
                                            LANG_RBRADIO_OWN_NAME);
    case CONFIRM_DELETE:
        return TXT(item == KEEP_STATION ? LANG_CANCEL_0 : LANG_RBRADIO_DELETE);
    case EDIT_YEAR:
        if (!row)
            return TXT(LANG_RBRADIO_ANY);
        rb->snprintf(buf, len, "%d", YEAR_FIRST + row - 1);
        return buf;
    case PICK_TAG:
        if (row < 2)
            return TXT(row ? LANG_RBRADIO_TYPE_TAG : LANG_RBRADIO_ANY);
        return picker_label(picker.items[row - 2]);
    case PREVIEW:
        if (row)
            return preview.titles[row - 1];
        rb->snprintf(buf, len, "%u %s", preview.count,
                     TXT(preview.count == 1 ? LANG_RBRADIO_MATCH :
                                              LANG_RBRADIO_MATCHES));
        return buf;
    default:
        switch (item)
        {
        case ERA_GROUP: return station_label[1];
        case OPEN_SETTINGS: return TXT(LANG_SETTINGS);
        case MANAGE_STATIONS: return TXT(LANG_RBRADIO_MANAGE);
        case EXIT_RADIO: return TXT(LANG_MENU_QUIT);
        case ADD_STATION: return TXT(LANG_RBRADIO_NEW_STATION);
        default: return station_name(item);
        }
    }
}

/* the value in a row: settings, shown or hidden, the editor's fields */
static const char *row_value(int row, char *buf, size_t len)
{
    int item = menu_item(row);
    if (screen == SETTINGS)
    {
        if (item == DELAY_MIN || item == DELAY_MAX)
        {
            rb->snprintf(buf, len, "%u s", (unsigned)settings[item]);
            return buf;
        }
        return TXT(settings[item] ? LANG_ON : LANG_OFF);
    }
    if (screen == MANAGE)
        return item < BAND_COUNT ?
               TXT(stations[item].visible ? LANG_RBRADIO_SHOWN : LANG_RBRADIO_HIDDEN) :
               NULL;
    if (screen != EDIT)
        return NULL;

    switch (item)
    {
    case EDIT_NAME:
    {
        static char name[STATION_NAME_SIZE];
        return draft_name(name);
    }
    case FROM_YEAR:
    case TO_YEAR:
    {
        unsigned bound = item == FROM_YEAR ? draft.from : draft.to;
        if (!bound)
            return TXT(LANG_RBRADIO_ANY);
        rb->snprintf(buf, len, "%u", bound);
        return buf;
    }
    case GENRE:
        return draft.genre[0] ? draft.genre : TXT(LANG_RBRADIO_ANY);
    case COMPOSER:
        return draft.composer[0] ? draft.composer : TXT(LANG_RBRADIO_ANY);
    case VISIBLE:
        return TXT(draft.visible ? LANG_SET_BOOL_YES : LANG_SET_BOOL_NO);
    default:
        return NULL;
    }
}

/* -------------------------------------------- lists of 0.1.0, as 1.3.0 */

static void menu_value(int x, int y, const char *value, bool highlighted)
{
    struct viewport vp;
    rb->viewport_set_defaults(&vp, SCREEN_MAIN);
    vp.x = x;
    vp.y = y;
    vp.width = 298 - x;
    vp.height = 12;
    vp.font = FONT_SYSFIXED;
    vp.drawmode = DRMODE_SOLID;
    vp.fg_pattern = highlighted ? AMBER : DIM;
    vp.bg_pattern = highlighted ? HEADER : BLACK;
    rb->lcd_set_viewport(&vp);
    rb->lcd_putsxy(0, 0, value);
    rb->lcd_set_viewport(NULL);
}

static void classic_menu(void)
{
    static const char *const headings[] = {
        [STATIONS] = "STATIONS", [ERAS] = "CUSTOM ERA FM",
        [SETTINGS] = "SETTINGS", [MANAGE] = "MANAGE STATIONS",
        [EDIT] = "EDIT STATION", [NAME_OPTIONS] = "STATION NAME",
        [EDIT_YEAR] = "FROM YEAR", [CONFIRM_DELETE] = "DELETE STATION",
        [PICK_TAG] = "GENRE", [PREVIEW] = "STATION PREVIEW",
    };
    const char *heading = headings[screen];
    if (screen == EDIT && !station_exists(edit_band))
        heading = "NEW STATION";
    else if (screen == EDIT_YEAR && year_item == TO_YEAR)
        heading = "TO YEAR";
    else if (screen == PICK_TAG && picker_tag == tag_composer)
        heading = "COMPOSER";
    frame(heading);

    int length = menu_length();
    int first = MAX(0, selected - MENU_ROWS + 1);
    for (int i = first; i < length && i < first + MENU_ROWS; ++i)
    {
        char text[48], number[48];
        int y = 40 + 20 * (i - first);
        bool highlighted = i == selected;
        if (highlighted)
        {
            rb->lcd_set_foreground(HEADER);
            rb->lcd_fillrect(16, y, 288, 18);
            rb->lcd_set_foreground(AMBER);
            rb->lcd_fillrect(16, y, 2, 18);
        }
        label(26, y + 5, highlighted ? AMBER : PALE, row_text(i, text, sizeof(text)));
        const char *value = row_value(i, number, sizeof(number));
        if (value)
            menu_value(screen == EDIT ? 168 : 228, y + 5, value, highlighted);
    }
    if (screen == NAME_OPTIONS)
    {
        char suggestion[STATION_NAME_SIZE];
        label(26, 101, DIM, "Suggested name");
        label(26, 116, GREEN, name_suggestion(suggestion));
    }
    if (length > MENU_ROWS)
    {
        int height = 158 * MENU_ROWS / length;
        int offset = (158 - height) * first / (length - MENU_ROWS);
        rb->lcd_set_foreground(LINE);
        rb->lcd_fillrect(307, 40, 2, 158);
        rb->lcd_set_foreground(DIM);
        rb->lcd_fillrect(307, 40 + offset, 2, height);
    }
    if (message >= 0)
        label(16, 204, AMBER, TXT(message));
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
    format_mhz(mhz, sizeof(mhz), band_freq(band));
    if (is_era(band))
        rb->snprintf(buf, size, "%s " GS_DOT " %s", station_name(band), mhz);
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
    unsigned long key = shown_band();               /* < 16 */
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
    gs_text(gs_fonts[GS_F17], GS_WHITE, 26, 39, 194, tuner_name(band), false);
    const char *w = TXT(word[st]);
    int ww = gs_width(gs_fonts[GS_F11], w);
    gs_text(gs_fonts[GS_F11], GS_SYMBOL, 294 - ww, 42, ww, w, false);
    gs_bmp(lamp[st], 294 - ww - 6 - gs_bm[lamp[st]].width, 45);
    bool sweep = st == GS_TUNING || st == GS_INDEXING;
    gs_dial(sweep ? gs_tuning_needle_x() : gs_needle_x(band_freq(band)));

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

static const char *gs_list_name(int row, void *data, char *buf, size_t len)
{
    (void)data;
    return row_text(row, buf, len);
}

/* the arrow: the row leads to a station or another list */
static bool gs_list_opens(int row, void *data)
{
    (void)data;
    int item = menu_item(row);
    switch (screen)
    {
    case STATIONS:
    case ERAS:
    case MANAGE:
        return true;
    case EDIT:
        return item <= COMPOSER || item == PREVIEW_STATION ||
               (item == RESET_DELETE && edit_band >= FIRST_CUSTOM);
    case NAME_OPTIONS:
        return item == OWN_NAME;
    case PICK_TAG:
        return row == 1;
    default:
        return false;
    }
}

static const char *gs_list_value(int row, void *data, char *buf, size_t len)
{
    (void)data;
    return row_value(row, buf, len);
}

static int gs_list_mark(int row, void *data)
{
    (void)data;
    int item = menu_item(row);
    if (active < 0 || (screen != STATIONS && screen != ERAS && screen != MANAGE))
        return LIST_MARK_NONE;
    if (item == active || (item == ERA_GROUP && is_era(active)))
        return LIST_MARK_PLAYING;
    return LIST_MARK_NONE;
}

/* the tile of a station: its decade, else the scale with the needle at the
 * preset nearest to its frequency */
static int gs_band_tile(int band)
{
    if (is_era(band))
        return GS_TILE_ERA_0 + band - ERA_70;
    int f10 = band_freq(band);
    return f10 < 907 ? GS_TILE_STATION_0 :
           f10 < 967 ? GS_TILE_STATION_1 : GS_TILE_STATION_2;
}

/* "1990–1999" under a decade; without both years its frequency */
static const char *gs_years(int band, char *buf, size_t size)
{
    const struct station *station = &stations[band];
    if (!station->from || !station->to)
        gs_frequency(buf, size, band);
    else if (station->from == station->to)
        rb->snprintf(buf, size, "%u", (unsigned)station->from);
    else
        rb->snprintf(buf, size, "%u" GS_DASH "%u", (unsigned)station->from,
                     (unsigned)station->to);
    return buf;
}

/* tile, title and value of the selected row on the sidebar; no update */
static void gs_side(void)
{
    char buf[64], text[48];
    const char *value = NULL;
    const char *name = row_text(selected, text, sizeof(text));
    int item = menu_item(selected);
    int tile = gs_band_tile(edit_band);
    bool arrows = false;

    switch (screen)
    {
    case SETTINGS:
        tile = gs_setting_tile[item];
        /* Mix Artists off: the arrows straight, as Shuffle in the settings */
        if (item == DIFFERENT_ARTIST && !settings[DIFFERENT_ARTIST])
            tile = GS_TILE_ARTISTS_OFF;
        if (item == DELAY_MIN || item == DELAY_MAX)
        {
            value = row_value(selected, buf, sizeof(buf));
            arrows = true;
        }
        break;
    case ERAS:
        tile = GS_TILE_ERA_0 + item - ERA_70;
        value = gs_years(item, buf, sizeof(buf));
        break;
    case STATIONS:
    case MANAGE:
        tile = GS_TILE_STATION_1;
        if (item == OPEN_SETTINGS)
            tile = GS_TILE_SETTINGS;
        else if (item == ERA_GROUP)
        {
            gs_frequency(buf, sizeof(buf), settings[SAVED_ERA]);
            value = buf;
        }
        else if (item < BAND_COUNT)
        {
            tile = gs_band_tile(item);
            gs_frequency(buf, sizeof(buf), item);
            value = buf;
        }
        break;
    case EDIT:
        /* on and off only in the row */
        if (item != VISIBLE)
            value = row_value(selected, buf, sizeof(buf));
        break;
    case NAME_OPTIONS:
        value = item == USE_SUGGESTION ? name_suggestion(buf) :
                draft.name[0] ? draft.name : NULL;
        break;
    case EDIT_YEAR:
    {
        int year = selected ? YEAR_FIRST + selected - 1 : 0;
        if (year >= 1970 && year <= 2019)
            tile = GS_TILE_ERA_0 + (year - 1970) / 10;
        value = name;
        name = TXT(edit_label[year_item]);
        break;
    }
    case CONFIRM_DELETE:
        name = station_name(edit_band);
        break;
    case PICK_TAG:
        if (selected != 1)
            value = name;
        name = TXT(picker_tag == tag_genre ? LANG_ID3_GENRE : LANG_ID3_COMPOSER);
        break;
    case PREVIEW:
        value = row_text(0, buf, sizeof(buf));
        name = draft_name(text);
        break;
    default:
        break;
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
    const char *title;
    switch (screen)
    {
    case STATIONS: title = TXT(LANG_RBRADIO_STATIONS); break;
    case ERAS: title = station_label[1]; break;
    case SETTINGS: title = TXT(LANG_SETTINGS); break;
    case MANAGE: title = TXT(LANG_RBRADIO_MANAGE); break;
    case EDIT:
        title = station_exists(edit_band) ? station_name(edit_band) :
                                            TXT(LANG_RBRADIO_NEW_STATION);
        break;
    case NAME_OPTIONS: title = TXT(LANG_RBRADIO_NAME); break;
    case EDIT_YEAR: title = TXT(edit_label[year_item]); break;
    case CONFIRM_DELETE: title = TXT(LANG_RBRADIO_DELETE_ASK); break;
    case PICK_TAG:
        title = TXT(picker_tag == tag_genre ? LANG_ID3_GENRE : LANG_ID3_COMPOSER);
        break;
    default: title = TXT(LANG_RBRADIO_PREVIEW); break;
    }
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
    rb->gui_synclist_set_title(&gs_list, title, Icon_NOICON);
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

/* After a screen of the firmware over the radio (the keyboard, a notice):
 * the skin draws itself whole, the radio everything after it. */
static void gs_overlay_done(void)
{
    gs_redraw = true;
    gs_busy++;
    rb->send_event(GUI_EVENT_ACTIONUPDATE, (void *)1);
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
    int index = menu_item(selected);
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

/* another list; focus as in build_menu() */
static void go_menu(enum radio_screen to, int focus)
{
    build_menu(to, focus);
    menu_changed(true);
}

/* after a screen of the firmware over the radio (keyboard, popup) */
static void overlay_done(void)
{
#ifdef IPOD_6G
    if (gs_active)
        gs_overlay_done();
#endif
}

/* A notice in a list: with the theme a popup (the tuner, where notices
 * stand, is not on the screen), else below the list. */
static void list_notice(int id)
{
#ifdef IPOD_6G
    if (gs_active)
    {
        rb->splash(2 * HZ, TXT(id));
        gs_overlay_done();
        return;
    }
#endif
    notice(id);
}

/* --- the editor of the stations (1.3.0, the preview 1.4.0) */

static void edit_station(int band)
{
    if (band == ADD_STATION)
    {
        for (band = FIRST_CUSTOM; band < BAND_COUNT; ++band)
            if (!stations[band].name[0])
                break;
        if (band == BAND_COUNT)
        {
            list_notice(LANG_RBRADIO_NO_SLOTS);
            return;
        }
        default_station(band, &draft);
        draft.visible = true;
    }
    else
        draft = stations[band];

    edit_band = band;
    message = -1;
    go_menu(EDIT, EDIT_NAME);
}

static void choose_name(int item)
{
    if (item == USE_SUGGESTION)
    {
        /* An own station takes the name of its filters when it is saved
         * (1.3.0); a preset gets it now, or its label back. */
        char suggestion[STATION_NAME_SIZE];
        draft.name[0] = '\0';
        if (edit_band < FIRST_CUSTOM && name_suggestion(suggestion) == suggestion)
            rb->strlcpy(draft.name, suggestion, sizeof(draft.name));
    }
    else
    {
        char name[STATION_NAME_SIZE], shown[STATION_NAME_SIZE];
        name[0] = '\0';
        if (draft.name[0] || edit_band < FIRST_CUSTOM || has_filters(&draft))
            rb->strlcpy(name, draft_name(shown), sizeof(name));
        int rc = rb->kbd_input(name, sizeof(name), NULL);
        overlay_done();
        if (rc != 0)
            return;
        if (!has_text(name))
        {
            list_notice(LANG_RBRADIO_ENTER_NAME);
            return;
        }
        rb->strlcpy(draft.name, name, sizeof(draft.name));
    }
    message = -1;
    go_menu(EDIT, EDIT_NAME);
}

static void choose_year(int row)
{
    unsigned year = row ? YEAR_FIRST + row - 1 : 0;
    if (year_item == FROM_YEAR)
        draft.from = year;
    else
        draft.to = year;
    message = -1;
    go_menu(EDIT, year_item);
}

/* the picker of 1.3.0: the labels from the end of the candidates down, a
 * hash table of the composer's labels at their start */
static bool add_picker_label(struct label_span label)
{
    unsigned slot = 0;
    if (picker.slots)
    {
        struct fold_cursor cursor = fold_label(label);
        uint32_t hash = 2166136261u, code;
        while ((code = next_folded(&cursor)))
            hash = (hash ^ code) * 16777619u;
        slot = hash & (picker.slots - 1);
        while (candidates[slot])
        {
            if (!compare_labels(raw_label(picker_label(candidates[slot])), label))
                return true;
            slot = (slot + 1) & (picker.slots - 1);
        }
        if (picker.count * 4 >= picker.slots * 3)
            return false;
    }

    size_t head = (picker.slots + picker.count + 1) * sizeof(*candidates);
    if (head + label.size + 1 > picker.tail)
        return false;
    picker.tail -= label.size + 1;
    char *text = (char *)candidates + picker.tail;
    rb->memcpy(text, label.text, label.size);
    text[label.size] = '\0';
    picker.items[picker.count++] = picker.tail;
    if (picker.slots)
        candidates[slot] = picker.tail;
    return true;
}

static int compare_picker_labels(const void *left, const void *right)
{
    return compare_labels(raw_label(picker_label(*(const uint16_t *)left)),
                          raw_label(picker_label(*(const uint16_t *)right)));
}

/* the values of a tag in the database; false: cancelled. *full: not all
 * fitted. */
static bool load_picker(int tag, bool *full)
{
    char text[TAGCACHE_BUFSZ];
    picker = (struct tag_picker) {.tail = MIN(capacity * sizeof(*candidates), UINT16_MAX)};
    if (tag == tag_composer && picker.tail >= 16)
    {
        picker.slots = 1;
        while (picker.slots < 4096 && (picker.slots * 2) * 8 <= picker.tail)
            picker.slots *= 2;
        rb->memset(candidates, 0, picker.slots * sizeof(*candidates));
    }
    picker.items = candidates + picker.slots;

    *full = false;
    int action = 0;
    long refresh = *rb->current_tick + HZ / 4;
    if (rb->tagcache_get_stat()->ready && rb->tagcache_search(&search, tag))
    {
        while (!*full && rb->tagcache_get_next(&search, text, sizeof(text)))
        {
            action = scan_event(&refresh, false, true);
            if (action)
                break;
            if (tag == tag_composer)
            {
                const char *cursor = text;
                struct label_span label;
                while (next_composer_label(&cursor, &label))
                    if (!add_picker_label(label))
                    {
                        *full = true;
                        break;
                    }
            }
            else if (!missing_label(raw_label(text)))
                *full = !add_picker_label(raw_label(text));
        }
    }
    rb->tagcache_search_finish(&search);
    if (action == SYS_USB_CONNECTED)
        handle_usb(action);
    if (action)
        return false;
    if (tag == tag_composer)
        rb->qsort(picker.items, picker.count, sizeof(*picker.items),
                  compare_picker_labels);
    return true;
}

/* the list of a tag's values; the queues wait while it is open */
static void edit_tag(int tag)
{
    const char *value = tag == tag_genre ? draft.genre : draft.composer;
    bool full;
    rb->splash(0, TXT(LANG_WAIT));
    bool ok = load_picker(tag, &full);
    overlay_done();
    if (!ok || usb)
        return;

    picker_tag = tag;
    int focus = value[0] ? 1 : 0;
    for (unsigned i = 0; value[0] && i < picker.count; ++i)
    {
        const char *entry = picker_label(picker.items[i]);
        bool matches = tag == tag_composer ?
            !compare_labels(raw_label(entry), trimmed_label(value, rb->strlen(value))) :
            !rb->strcasecmp(entry, value);
        if (matches)
        {
            focus = i + 2;
            break;
        }
    }
    message = -1;
    go_menu(PICK_TAG, focus);
    if (full)
        list_notice(LANG_RBRADIO_LIST_FULL);
}

static void choose_tag(int row)
{
    char *value = picker_tag == tag_genre ? draft.genre : draft.composer;
    if (row == 0)
        value[0] = '\0';
    else if (row == 1)
    {
        char text[TAGCACHE_BUFSZ];
        rb->strlcpy(text, value, sizeof(text));
        int rc = rb->kbd_input(text, sizeof(text), NULL);
        overlay_done();
        if (rc != 0)
            return;
        struct label_span label = trimmed_label(text, rb->strlen(text));
        if (picker_tag == tag_composer && rb->memchr(label.text, ';', label.size))
        {
            list_notice(LANG_RBRADIO_ONE_COMPOSER);
            return;
        }
        rb->memmove(value, label.text, label.size);
        value[label.size] = '\0';
    }
    else
        rb->strlcpy(value, picker_label(picker.items[row - 2]), TAGCACHE_BUFSZ);
    message = -1;
    go_menu(EDIT, picker_tag == tag_genre ? GENRE : COMPOSER);
}

static void preview_add(const char *name)
{
    ++preview.count;
    if (preview.samples < PREVIEW_SAMPLES)
    {
        char *title = preview.titles[preview.samples++];
        append_name(title, raw_label(name), sizeof(preview.titles[0]) - 1);
    }
}

/* how many tracks of the database the station in the editor matches */
static void preview_station(void)
{
    if (!valid_years(&draft))
    {
        list_notice(LANG_RBRADIO_BAD_YEARS);
        return;
    }
    if (!rb->tagcache_get_stat()->ready || !rb->tagcache_search(&search, tag_filename))
    {
        rb->tagcache_search_finish(&search);
        list_notice(LANG_RBRADIO_NO_DATABASE);
        return;
    }

    char filename[TAGCACHE_BUFSZ], tag[TAGCACHE_BUFSZ];
    long refresh = *rb->current_tick;
    int action = 0;
    rb->memset(&preview, 0, sizeof(preview));
    rb->splash(0, TXT(LANG_RBRADIO_CHECKING));
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
    while (rb->tagcache_get_next(&search, filename, sizeof(filename)))
    {
        action = scan_event(&refresh, false, true);
        if (action)
            break;
        bool matches = catalog_filename(filename, rb->strlen(filename) + 1) &&
                       station_matches(&draft, rb->tagcache_get_numeric(&search, tag_year), tag);
        if (!matches)
            continue;
        if (preview.samples == PREVIEW_SAMPLES)
            ++preview.count;
        else if (rb->tagcache_retrieve(&search, search.idx_id, tag_title, tag, sizeof(tag)) &&
                 !missing_label(raw_label(tag)))
            preview_add(tag);
        else
            preview_add(track_basename(filename));
    }
    rb->tagcache_search_finish(&search);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
    overlay_done();
    if (action == SYS_USB_CONNECTED)
        handle_usb(action);
    if (action)
        return;
    message = -1;
    go_menu(PREVIEW, 0);
}

static void finish_station_edit(bool deleting)
{
    bool automatic_name = false;
    if (!deleting)
    {
        if (!valid_years(&draft))
        {
            list_notice(LANG_RBRADIO_BAD_YEARS);
            return;
        }
        if (!station_exists(edit_band) && !has_filters(&draft))
        {
            list_notice(LANG_RBRADIO_NEED_FILTER);
            return;
        }
        automatic_name = edit_band >= FIRST_CUSTOM && !draft.name[0];
        if (automatic_name)
            suggest_name(draft.name);
    }
    struct station *station = &stations[edit_band];
    static const struct station empty;
    const struct station *replacement = deleting ? &empty : &draft;
    if (!save_stations(edit_band, replacement))
    {
        if (automatic_name)
            draft.name[0] = '\0';
        list_notice(LANG_RBRADIO_STATION_NOT_SAVED);
        return;
    }
    /* the playing station plays its new tracks from its next batch */
    if (deleting || !station_exists(edit_band) || !same_filters(station, &draft))
        stale_bands |= 1u << edit_band;
    *station = *replacement;

    if (deleting)
    {
        queues[edit_band] = (struct station_queue) {.last = -1};
        if (active == edit_band)
        {
            rb->audio_stop();
            leave_station(-1);
        }
        if (settings[SAVED_BAND] == edit_band)
        {
            settings[SAVED_BAND] = RANDOM_FM;
            dirty = true;
            save_settings();
        }
    }
    go_menu(MANAGE, deleting ? ADD_STATION : edit_band);
    list_notice(deleting ? LANG_RBRADIO_DELETED : LANG_RBRADIO_SAVED);
}

static void edit_action(int item)
{
    message = -1;
    switch (item)
    {
    case EDIT_NAME:
        go_menu(NAME_OPTIONS, draft.name[0] ? OWN_NAME : USE_SUGGESTION);
        break;
    case FROM_YEAR:
    case TO_YEAR:
        year_item = item;
        go_menu(EDIT_YEAR, item == FROM_YEAR ? draft.from : draft.to);
        break;
    case GENRE:
        edit_tag(tag_genre);
        break;
    case COMPOSER:
        edit_tag(tag_composer);
        break;
    case VISIBLE:
        draft.visible = !draft.visible;
        menu_changed(false);
        break;
    case PREVIEW_STATION:
        preview_station();
        break;
    case SAVE_STATION:
        finish_station_edit(false);
        break;
    case RESET_DELETE:
        if (edit_band < FIRST_CUSTOM)
        {
            default_station(edit_band, &draft);
            menu_changed(false);
            list_notice(LANG_RBRADIO_RESTORE_HINT);
        }
        else
            go_menu(CONFIRM_DELETE, KEEP_STATION);
        break;
    }
}

/* Menu in a list: one level up */
static void menu_back(void)
{
    message = -1;
    switch (screen)
    {
    case SETTINGS:
        if (!save_settings())
            notice(LANG_RBRADIO_NOT_SAVED);
        go_menu(STATIONS, OPEN_SETTINGS);
        break;
    case ERAS:
        go_menu(STATIONS, ERA_GROUP);
        break;
    case MANAGE:
        go_menu(STATIONS, MANAGE_STATIONS);
        break;
    case EDIT:
        /* the changes go */
        go_menu(MANAGE, station_exists(edit_band) ? edit_band : ADD_STATION);
        break;
    case NAME_OPTIONS:
        go_menu(EDIT, EDIT_NAME);
        break;
    case EDIT_YEAR:
        go_menu(EDIT, year_item);
        break;
    case CONFIRM_DELETE:
        go_menu(EDIT, RESET_DELETE);
        break;
    case PICK_TAG:
        go_menu(EDIT, picker_tag == tag_genre ? GENRE : COMPOSER);
        break;
    case PREVIEW:
        go_menu(EDIT, PREVIEW_STATION);
        break;
    default:
        screen = RADIO;
        break;
    }
}

/* Select in a list; false: leave the radio */
static bool menu_choose(void)
{
    int item = menu_item(selected);
    switch (screen)
    {
    case STATIONS:
        if (item < BAND_COUNT)
            begin_tune(item, false);
        else if (item == ERA_GROUP)
            go_menu(ERAS, settings[SAVED_ERA]);
        else if (item == OPEN_SETTINGS)
            go_menu(SETTINGS, 0);
        else if (item == MANAGE_STATIONS)
            go_menu(MANAGE, ADD_STATION);
        else if (item == EXIT_RADIO)
            return false;
        break;
    case ERAS:
        begin_tune(item, false);
        break;
    case MANAGE:
        edit_station(item);
        break;
    case EDIT:
        edit_action(item);
        break;
    case NAME_OPTIONS:
        choose_name(item);
        break;
    case EDIT_YEAR:
        choose_year(selected);
        break;
    case CONFIRM_DELETE:
        if (item == DELETE_STATION)
            finish_station_edit(true);
        else
            go_menu(EDIT, RESET_DELETE);
        break;
    case PICK_TAG:
        choose_tag(selected);
        break;
    case PREVIEW:
        go_menu(EDIT, PREVIEW_STATION);
        break;
    default:
        break;
    }
    return true;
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
            message = -1;
            go_menu(STATIONS, active >= 0 ? active : RANDOM_FM);
            break;
        case ACTION_WPS_PLAY:
            if (active < 0)
                begin_tune(preferred_station(), false);
            else if (rb->audio_status() & AUDIO_STATUS_PAUSE)
                rb->audio_resume();
            else
                rb->audio_pause();
            break;
        case ACTION_SETTINGS_DEC:
            restart_track();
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
    int item = menu_item(selected);
    bool delay_row = screen == SETTINGS && (item == DELAY_MIN || item == DELAY_MAX);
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
        menu_back();
    else if (screen == SETTINGS && (action == ACTION_STD_OK ||
                                    (left_right && delay_row)))
    {
        change_setting(action == ACTION_SETTINGS_DEC ||
                       action == ACTION_SETTINGS_DECREPEAT ? -1 : 1);
        menu_changed(false);
    }
    else if (action == ACTION_STD_OK)
        return menu_choose();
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
    load_stations();
#ifdef IPOD_6G
    if (gs_active)
        gs_start();
    else
#endif
        rb->lcd_set_backdrop(NULL);

    int station = preferred_station();
    if (settings[SURPRISE] && station >= 0)
        begin_tune(station, true);

    while (!usb)
    {
        /* The list of a tag keeps its labels in the candidates, which a new
         * batch needs (1.3.0 showed that list modal: the same). */
        if (screen != PICK_TAG)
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
