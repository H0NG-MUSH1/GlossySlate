/***************************************************************************
 * The header above the tracks of a podcast or audiobook in the database
 * browser (iPod Classic 6G, docs/ipod6g-podcasts-audiobooks.md).
 * Copyright (C) 2026 Rockbox contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License, version 2 or later.
 ***************************************************************************/
#ifndef MEDIA_HEADER_H
#define MEDIA_HEADER_H

#ifdef IPOD_6G
#include <stdbool.h>
#include "albumart_list.h"
#include "screen_access.h"

/* y 22 to 95 of GlossySlate: 73 rows of ground and a line; six rows of the
 * list fit below it */
#define MEDIA_HEADER_HEIGHT 74

struct media_header {
    struct albumart_list_key key; /* the cover in the album list's cache */
    const char *title;            /* of the podcast or audiobook (album) */
    const char *author;           /* album artist or artist, "" if none */
    const char *list_title;       /* of the level above: "Audiobooks" */
    int media;                    /* TAGCACHE_MEDIA_PODCAST or _AUDIOBOOK */
    int tracks;
    int unheard;                  /* episodes not heard yet, podcasts only */
    unsigned long seconds;        /* of all tracks, 0 unless each has one */
};

/* Whether the header can be drawn: the theme's status bar loaded the fonts
 * it uses (GlossySlate). It loads none itself. */
bool media_header_available(void);
/* Draws the header into vp, the current viewport (list_draw_header) */
void media_header_draw(struct screen *display, struct viewport *vp,
                       const struct media_header *h);
#endif

#endif
