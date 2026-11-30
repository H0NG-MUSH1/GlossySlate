/***************************************************************************
 * The header above the tracks of a podcast or audiobook in the database
 * browser (iPod Classic 6G, docs/ipod6g-podcasts-audiobooks.md).
 * Copyright (C) 2026 Rockbox contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 2 or later.
 ***************************************************************************/

/* The layout is the one of GlossySlate/DESIGN.md ("List header"): ground
 * and a dithered fade (like %dr), a line, the cover of the album list in a
 * 1 px frame, and up to three lines of text in fonts that the theme's
 * status bar loaded already. Nothing is loaded for it, and it holds no
 * bitmap of its own. Coordinates are relative to the header's viewport,
 * which starts at y 22 of the screen. */

#include "config.h"
#ifdef IPOD_6G
#include <stdio.h>
#include <string.h>
#include "string-extra.h"
#include "media_header.h"
#include "font.h"
#include "lcd.h"
#include "lang.h"
#include "language.h"
#include "rbpaths.h"
#include "settings.h"
#include "tagcache.h"
#include "skin_engine/skin_engine.h"

#define FLAT_H        42 /* y 22-63: one colour */
#define FADE_H        31 /* y 64-94: the fade */
#define LINE_Y        73 /* y 95 */
#define COVER_X        8
#define COVER_Y       11 /* y 33-84 */
#define TEXT_X        72 /* 12 pixels right of the cover */
#define TEXT_W       240 /* to x 312 */
#define TITLE_Y        8 /* y 30: capitals level with the cover's top */
#define TITLE2_Y      27 /* y 49: second line of a long title */
#define AUTHOR_Y      31 /* y 53 */
#define INFO_Y        52 /* y 74: baseline level with the cover's bottom */
#define LONE_TITLE_Y  18 /* y 40: without an author, the block is centred */
#define LONE_INFO_Y   42 /* y 64 */

#define ELLIPSIS  "\xe2\x80\xa6"     /* … */
#define SEPARATOR " \xc2\xb7 "       /* " · " */
#define TEXT_BUF  160

/* light and dark (glossy_dark()) */
static const struct header_colours {
    unsigned ground, fade, line, frame, title, author, info;
} colours[2] = {
    { 0xffffff, 0xebeef2, 0xc9cfd8, 0xd5dae1, 0x0d0f13, 0x2e3644, 0x5b6371 },
    { 0x1b1e24, 0x17191e, 0x0a0b0d, 0x2b2f36, 0xf1f4f8, 0xc3cad5, 0x8f98a7 },
};
#define RGB24(c) LCD_RGBPACK(((c) >> 16) & 0xff, ((c) >> 8) & 0xff, (c) & 0xff)

/* the fonts of the title, the author and the info line: %Fl(3), %Fl(2) and
 * %Fl(4) of GlossySlate's status bar */
enum { FONT_TITLE, FONT_AUTHOR, FONT_INFO, FONT_COUNT };
static const char * const font_files[FONT_COUNT] = {
    "20-GlossySlate-Bold17.fnt",
    "16-GlossySlate-Bold13.fnt",
    "14-GlossySlate-Bold11.fnt",
};

/* the ids of the fonts if they are loaded, without loading them */
static bool find_fonts(int ids[FONT_COUNT])
{
    char path[MAX_PATH];
    for (int f = 0; f < FONT_COUNT; f++)
    {
        snprintf(path, sizeof path, FONT_DIR "/%s", font_files[f]);
        ids[f] = -1;
        for (int id = FONT_FIRSTUSERFONT; id < MAXFONTS && ids[f] < 0; id++)
        {
            if (font_filename_matches_loaded_id(id, path))
                ids[f] = id;
        }
        if (ids[f] < 0)
            return false;
    }
    return true;
}

bool media_header_available(void)
{
    int ids[FONT_COUNT];
    return find_fonts(ids);
}

static int text_width(const char *text, int font)
{
    int w = 0;
    font_getstringsize((const unsigned char *)text, &w, NULL, font);
    return w;
}

/* the bytes of text that fit into width w */
static size_t fitting_bytes(const char *text, int font, int w)
{
    if (w <= 0)
        return 0;
    return font_measurestring((const unsigned char *)text, (size_t)-1,
                              w, NULL, NULL, font);
}

/* text, or as much of it as fits into width w with "…" after it (in buf) */
static const char *fit(const char *text, int font, int w,
                       char *buf, size_t size)
{
    if (text_width(text, font) <= w)
        return text;
    size_t n = fitting_bytes(text, font, w - text_width(ELLIPSIS, font));
    if (n + sizeof(ELLIPSIS) > size)
    {
        n = size - sizeof(ELLIPSIS);
        while (n > 0 && (text[n] & 0xc0) == 0x80) /* not in a character */
            n--;
    }
    while (n > 0 && text[n - 1] == ' ')
        n--;
    memcpy(buf, text, n);
    strcpy(buf + n, ELLIPSIS);
    return buf;
}

/* The title in one line, or in two: broken after the last word that fits,
 * or after the last character if its first word is too wide; the second
 * line ends in "…" if it is too long too. Returns the number of lines. */
static int title_lines(const char *title, int font, const char *lines[2],
                       char bufs[2][TEXT_BUF])
{
    lines[0] = title;
    if (text_width(title, font) <= TEXT_W)
        return 1;

    size_t n = fitting_bytes(title, font, TEXT_W);
    size_t cut = n, next = n;
    if (title[n] != ' ')
    {
        size_t space = n;
        while (space > 0 && title[space - 1] != ' ')
            space--;
        if (space > 0) /* the word that does not fit goes down */
            cut = next = space;
    }
    while (cut > 0 && title[cut - 1] == ' ')
        cut--;
    while (title[next] == ' ')
        next++;
    if (cut == 0 || !title[next])
        return 1;

    strmemccpy(bufs[0], title, MIN(cut + 1, (size_t)TEXT_BUF));
    lines[0] = bufs[0];
    lines[1] = fit(title + next, font, TEXT_W, bufs[1], TEXT_BUF);
    return 2;
}

/* appends fmt with value to the text in buf */
static void append_value(char *buf, size_t size, const char *fmt, int value)
{
    size_t len = strlen(buf);
    if (len + 1 < size)
        snprintf(buf + len, size - len, fmt, value);
}

/* "48 Min.", "5 Std. 12 Min.", "5 Std.", from 10 hours "21 Std." */
static void append_duration(char *buf, size_t size, unsigned long seconds)
{
    unsigned long minutes = MAX((seconds + 30) / 60, 1UL);
    if (minutes < 60)
    {
        append_value(buf, size, str(LANG_MEDIA_HEADER_MINUTES), minutes);
        return;
    }
    unsigned long hours = minutes < 600 ? minutes / 60 : (minutes + 30) / 60;
    append_value(buf, size, str(LANG_MEDIA_HEADER_HOURS), hours);
    if (minutes < 600 && minutes % 60)
    {
        strlcat(buf, " ", size);
        append_value(buf, size, str(LANG_MEDIA_HEADER_MINUTES), minutes % 60);
    }
}

/* "6 Teile · 5 Std. 12 Min.", "24 Folgen · 3 neu", "6 Teile" */
static void info_text(const struct media_header *h, char *buf, size_t size)
{
    bool podcast = h->media == TAGCACHE_MEDIA_PODCAST;
    int phrase = podcast ? (h->tracks == 1 ? LANG_MEDIA_HEADER_EPISODE
                                           : LANG_MEDIA_HEADER_EPISODES)
                         : (h->tracks == 1 ? LANG_MEDIA_HEADER_PART
                                           : LANG_MEDIA_HEADER_PARTS);
    buf[0] = '\0';
    append_value(buf, size, str(phrase), h->tracks);
    if (podcast && h->unheard > 0)
    {
        strlcat(buf, SEPARATOR, size);
        append_value(buf, size, str(LANG_MEDIA_HEADER_NEW), h->unheard);
    }
    else if (h->seconds > 0)
    {
        strlcat(buf, SEPARATOR, size);
        append_duration(buf, size, h->seconds);
    }
}

static void put_text(struct screen *display, struct viewport *vp, int font,
                     unsigned colour, int y, const char *text)
{
    static char buf[TEXT_BUF];
    vp->font = font;
    display->set_foreground(RGB24(colour));
    display->putsxy(0, y, (const unsigned char *)fit(text, font, vp->width,
                                                       buf, sizeof buf));
}

void media_header_draw(struct screen *display, struct viewport *vp,
                       const struct media_header *h)
{
    /* the UI thread only: static, not on its stack */
    static char info[64], meta[TEXT_BUF + 64], author_buf[TEXT_BUF];
    static char title_bufs[2][TEXT_BUF];
    const struct header_colours *c = &colours[glossy_dark() ? 1 : 0];
    unsigned fg = display->get_foreground();
    int fonts[FONT_COUNT];

    /* ground, fade and the line */
    display->set_drawmode(DRMODE_SOLID);
    display->set_foreground(RGB24(c->ground));
    display->fillrect(0, 0, vp->width, FLAT_H);
    skin_gradient_dithered(display, vp, 0, FLAT_H, vp->width, FADE_H,
                           c->ground, c->fade);
    display->set_foreground(RGB24(c->line));
    display->hline(0, vp->width - 1, LINE_Y);

    /* the cover (square, also with "album art corners") in its frame */
    display->set_foreground(RGB24(c->frame));
    display->drawrect(COVER_X - 1, COVER_Y - 1,
                      ALBUMART_LIST_SIZE + 2, ALBUMART_LIST_SIZE + 2);
    albumart_list_draw(&h->key, COVER_X, COVER_Y);

    if (find_fonts(fonts) && vp->width > TEXT_X)
    {
        struct viewport text_vp = *vp;
        text_vp.x += TEXT_X;
        text_vp.width = MIN(TEXT_W, vp->width - TEXT_X);
        display->set_viewport(&text_vp);
        display->set_drawmode(DRMODE_FG);

        const bool has_author = h->author && h->author[0];
        const char *lines[2];
        int nlines = title_lines(h->title ? h->title : "",
                                 fonts[FONT_TITLE], lines, title_bufs);
        info_text(h, info, sizeof info);

        if (nlines == 2)
        {
            put_text(display, &text_vp, fonts[FONT_TITLE], c->title,
                     TITLE_Y, lines[0]);
            put_text(display, &text_vp, fonts[FONT_TITLE], c->title,
                     TITLE2_Y, lines[1]);
            /* "author · info" in the third line; only the author is cut */
            const char *third = info;
            int room = text_vp.width -
                       text_width(SEPARATOR, fonts[FONT_INFO]) -
                       text_width(info, fonts[FONT_INFO]);
            if (has_author && room > text_width(ELLIPSIS, fonts[FONT_INFO]))
            {
                snprintf(meta, sizeof meta, "%s" SEPARATOR "%s",
                         fit(h->author, fonts[FONT_INFO], room,
                             author_buf, sizeof author_buf), info);
                third = meta;
            }
            put_text(display, &text_vp, fonts[FONT_INFO], c->info,
                     INFO_Y, third);
        }
        else if (has_author)
        {
            put_text(display, &text_vp, fonts[FONT_TITLE], c->title,
                     TITLE_Y, lines[0]);
            put_text(display, &text_vp, fonts[FONT_AUTHOR], c->author,
                     AUTHOR_Y, h->author);
            put_text(display, &text_vp, fonts[FONT_INFO], c->info,
                     INFO_Y, info);
        }
        else
        {
            put_text(display, &text_vp, fonts[FONT_TITLE], c->title,
                     LONE_TITLE_Y, lines[0]);
            put_text(display, &text_vp, fonts[FONT_INFO], c->info,
                     LONE_INFO_Y, info);
        }
        display->set_viewport(vp);
    }
    display->set_drawmode(DRMODE_SOLID);
    display->set_foreground(fg);
}
#endif /* IPOD_6G */
