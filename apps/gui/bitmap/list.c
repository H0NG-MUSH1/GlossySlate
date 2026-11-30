/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2007 by Jonathan Gordon
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/* This file contains the code to draw the list widget on BITMAP LCDs. */

#include "config.h"
#include "system.h"
#include "lcd.h"
#include "font.h"
#include "button.h"
#include "string.h"
#include "settings.h"
#include "kernel.h"
#include "file.h"

#include "action.h"
#include "screen_access.h"
#include "list.h"
#include "scrollbar.h"
#include "lang.h"
#include "sound.h"
#include "misc.h"
#include "viewport.h"
#include "statusbar-skinned.h"
#include "debug.h"
#include "line.h"
#include "fixedpoint.h"

#define ICON_PADDING 1
#define ICON_PADDING_S "1"
#ifdef IPOD_6G
#include "albumart_list.h"
/* Lists on the main screen look like those of the original iPod firmware.
 * Rows and selection bars are square and span the whole list viewport,
 * which the theme places at the screen edges. A viewport at the left screen
 * edge keeps the content LIST_EDGE_INSET pixels from both of its ends
 * (setting "list edge inset" of the theme cfg, else 0).
 * The scrollbar lies on the list, in a strip at its edge: the text viewport
 * leaves the strip out, so scrolling text never covers the knob, and each
 * row continues its background into the strip under the semi-transparent
 * knob (gui_scrollbar_draw_overlay()). The right strip without a scrollbar
 * is LIST_EDGE_INSET wide and keeps the text away from the edge.
 * Album rows: the cover fills the row height at the left end of the row, the
 * selection bar starts right of it and both text lines follow ALBUM_TEXT_GAP
 * pixels after it. */
#define LIST_EDGE_INSET (global_settings.list_edge_inset)
#define ALBUM_TEXT_GAP 8

/* Rows that open another level end in an arrow if the theme asks for it
 * (setting "list arrows"): a chevron LIST_ARROW_W x LIST_ARROW_H, its middle
 * LIST_ARROW_CENTER pixels from the right end of the row. The text ends
 * LIST_ARROW_RESERVE pixels from there. */
#define LIST_ARROW_W 6
#define LIST_ARROW_H 10
#define LIST_ARROW_CENTER 12
#define LIST_ARROW_RESERVE 21
/* 4 bit alpha, 0 opaque .. 15 invisible, the first pixel in the lower
 * nibble: stroke 1.8 px with round ends, 16 x 16 supersampled */
static const unsigned char list_arrow_mask[LIST_ARROW_H * LIST_ARROW_W / 2]
    __attribute__((aligned(4))) =
{
    0x43, 0xfe, 0xff,
    0x04, 0xe4, 0xff,
    0x4e, 0x30, 0xfe,
    0xff, 0x05, 0xe3,
    0xff, 0x5f, 0x30,
    0xff, 0x5f, 0x30,
    0xff, 0x05, 0xe3,
    0x4e, 0x30, 0xfe,
    0x04, 0xe4, 0xff,
    0x43, 0xfe, 0xff,
};
/* Marks at the end of rows (callback_item_mark, enum list_item_mark), from
 * tools/ipod6g_list_marks.py: the speaker at the playing track in the arrow
 * column, the dot at unheard podcasts and audiobooks there or, in rows with
 * an arrow, LIST_MARK_BESIDE_ARROW pixels from the right end. Album rows of
 * a list with marks end LIST_MARK_ALBUM_RESERVE pixels from it. */
#define LIST_SPEAKER_W 14
#define LIST_SPEAKER_H 12
#define LIST_DOT_W 8
#define LIST_DOT_H 8
#define LIST_MARK_BESIDE_ARROW 26
#define LIST_MARK_ALBUM_RESERVE 35
static const unsigned char list_speaker_mask[LIST_SPEAKER_H * LIST_SPEAKER_W / 2]
    __attribute__((aligned(4))) =
{
    0xff, 0xff, 0xff, 0xff, 0xff, 0x56, 0xff,
    0xff, 0xff, 0xf7, 0xff, 0xdf, 0x1d, 0xfa,
    0xff, 0x7f, 0xf3, 0xff, 0x28, 0x8e, 0xf2,
    0xff, 0x0a, 0xf3, 0xbf, 0x2f, 0xe8, 0xb0,
    0x27, 0x00, 0xf3, 0x1b, 0x8e, 0xf3, 0x84,
    0x06, 0x00, 0xf3, 0x2f, 0xca, 0xf0, 0x66,
    0x06, 0x00, 0xf3, 0x2f, 0xca, 0xf0, 0x66,
    0x27, 0x00, 0xf3, 0x1b, 0x8e, 0xf3, 0x84,
    0xff, 0x0a, 0xf3, 0xbf, 0x2f, 0xe8, 0xb0,
    0xff, 0x7f, 0xf3, 0xff, 0x28, 0x8e, 0xf2,
    0xff, 0xff, 0xf7, 0xff, 0xdf, 0x1d, 0xfa,
    0xff, 0xff, 0xff, 0xff, 0xff, 0x56, 0xff,
};
static const unsigned char list_dot_mask[LIST_DOT_H * LIST_DOT_W / 2]
    __attribute__((aligned(4))) =
{
    0xff, 0x59, 0x95, 0xff,
    0x5f, 0x00, 0x00, 0xf5,
    0x09, 0x00, 0x00, 0x90,
    0x05, 0x00, 0x00, 0x50,
    0x05, 0x00, 0x00, 0x50,
    0x09, 0x00, 0x00, 0x90,
    0x5f, 0x00, 0x00, 0xf5,
    0xff, 0x59, 0x95, 0xff,
};
/* Values of settings stand right in their rows (callback_get_item_value),
 * LIST_VALUE_GAP pixels after the end of the name. The name of such a row
 * is written into a narrower viewport; value_sel_vp is the one of the
 * selected row, which keeps scrolling after list_draw(). */
#define LIST_VALUE_GAP 8
/* In lists with marks a value ends this much earlier: 8 pixels before the
 * dot, 5 before the speaker (GlossySlate/DESIGN.md, list header) */
#define LIST_VALUE_MARK_GAP 3
static struct viewport value_sel_vp, value_row_vp, value_vp;

extern void lcd_alpha_bitmap_part(const unsigned char *src, int src_x,
                                  int src_y, int stride, int x, int y,
                                  int width, int height);

/* the colours of artists, values and arrows: those of the theme cfg, else
 * its foreground colour */
static unsigned list_theme_color(int colour)
{
    return colour == LIST_COLOR_FROM_THEME ? (unsigned)global_settings.fg_color
                                           : (unsigned)colour;
}

/* The scrollbar strip as drawn without the knob. The knob fades out after
 * scrolling (gui_synclist_scrollbar_fade()); list_scrollbar_update() then
 * redraws only the strip from here, since drawing the whole list again
 * would restart the scrolling text of the selected row. */
#define SB_SAVED_WIDTH 40
static fb_data sb_saved[SB_SAVED_WIDTH * LCD_HEIGHT];
static struct gui_synclist *sb_saved_list; /* NULL if nothing is saved */
static struct viewport sb_saved_vp;
static int sb_saved_items, sb_saved_min, sb_saved_max;
static bool sb_saved_right;
static int sb_drawn_fade;

/* Copies the strip of sb_saved_vp (the current viewport) to sb_saved, or
 * back to the screen */
static void sb_saved_copy(bool save)
{
    for (int y = 0; y < sb_saved_vp.height; y++)
    {
        for (int x = 0; x < sb_saved_vp.width; x++)
        {
            fb_data *pixel = FBADDR(sb_saved_vp.x + x, sb_saved_vp.y + y);
            fb_data *saved = &sb_saved[y * SB_SAVED_WIDTH + x];
            if (save)
                *saved = *pixel;
            else
                *pixel = *saved;
        }
    }
}

/* Draws the knob of the strip in sb_saved_vp at the fade step of list now,
 * see list.h */
static void sb_saved_draw_knob(struct screen *display,
                               struct gui_synclist *list)
{
    sb_drawn_fade = gui_synclist_scrollbar_fade(list, NULL);
    gui_scrollbar_draw_overlay(display, 0, 0, sb_saved_vp.width,
                               sb_saved_vp.height, sb_saved_items,
                               sb_saved_min, sb_saved_max, sb_saved_right,
                               sb_drawn_fade);
}

void list_scrollbar_update(struct gui_synclist *list)
{
    if (list != sb_saved_list ||
        gui_synclist_scrollbar_fade(list, NULL) == sb_drawn_fade)
        return;
    struct screen *display = &screens[SCREEN_MAIN];
    struct viewport *last = display->set_viewport(&sb_saved_vp);
    sb_saved_copy(false);
    sb_saved_draw_knob(display, list);
    display->update_viewport();
    display->set_viewport(last);
}
#endif

#ifdef HAVE_TOUCHSCREEN
/* used in gui_synclist->scroll_mode */
enum {
    SCROLL_NONE = 0,        /* no scrolling */
    SCROLL_BAR,             /* scroll by using the scrollbar */
    SCROLL_SWIPE,           /* scroll by wiping over the screen */
    SCROLL_KINETIC,         /* state after releasing swipe */
};
#endif

/* these are static to make scrolling work */
static struct viewport list_text[NB_SCREENS], title_text[NB_SCREENS];

/* list-private helpers from the generic list.c (move to header?) */
int gui_list_get_item_offset(struct gui_synclist * gui_list, int item_width,
                             int text_pos, struct screen * display,
                             struct viewport *vp);
bool list_display_title(struct gui_synclist *list, enum screen_type screen);
int list_get_nb_lines(struct gui_synclist *list, enum screen_type screen);

void gui_synclist_scroll_stop(struct gui_synclist *lists)
{
    FOR_NB_SCREENS(i)
    {
        screens[i].scroll_stop_viewport(&list_text[i]);
        screens[i].scroll_stop_viewport(&title_text[i]);
#ifdef IPOD_6G
        if (i == SCREEN_MAIN)
            screens[i].scroll_stop_viewport(&value_sel_vp);
#endif
        screens[i].scroll_stop_viewport(lists->parent[i]);
    }
}

/* Draw the list...
    internal screen layout:
        -----------------
        |TI|  title     |   TI is title icon
        -----------------
        | | |            |
        |S|I|            |   S - scrollbar
        | | | items      |   I - icons
        | | |            |
        ------------------

        Note: This image is flipped horizontally when the language is a
        right-to-left one (Hebrew, Arabic)
*/

static int list_icon_width(enum screen_type screen)
{
    return get_icon_width(screen) + ICON_PADDING * 2;
}

static void _default_listdraw_fn(struct list_putlineinfo_t *list_info)
{
    struct screen *display = list_info->display; 
    int x = list_info->x;
    int y = list_info->y;
    int item_indent = list_info->item_indent;
    int item_offset = list_info->item_offset;
    int icon = list_info->icon;
    bool is_selected = list_info->is_selected;
    bool is_title = list_info->is_title;
    bool show_cursor = list_info->show_cursor;
    bool have_icons = list_info->have_icons;
    struct line_desc *linedes = list_info->linedes;
    const char *dsp_text = list_info->dsp_text;

    if (is_title)
    {
        if (have_icons)
            display->put_line(x, y, linedes, "$"ICON_PADDING_S"I$t",
                    icon, dsp_text);
        else
            display->put_line(x, y, linedes, "$t", dsp_text);
    }
    else if (show_cursor && have_icons)
    {
    /* the list can have both, one of or neither of cursor and item icons,
     * if both don't apply icon padding twice between the icons */
        display->put_line(x, y, 
                linedes, "$*s$"ICON_PADDING_S"I$i$"ICON_PADDING_S"s$*t",
                item_indent, is_selected ? Icon_Cursor : Icon_NOICON,
                icon, item_offset, dsp_text);
    }
    else if (show_cursor || have_icons)
    {
        display->put_line(x, y, linedes, "$*s$"ICON_PADDING_S"I$*t", item_indent,
                show_cursor ? (is_selected ? Icon_Cursor:Icon_NOICON):icon,
                item_offset, dsp_text);
    }
    else
    {
        display->put_line(x, y, linedes, "$*s$*t", item_indent, item_offset, dsp_text);
    }
}

static bool draw_title(struct screen *display,
                       struct gui_synclist *list,
                       list_draw_item *callback_draw_item)
{
    const int screen = display->screen_type;
    struct viewport *title_text_vp = &title_text[screen];
    struct line_desc linedes = LINE_DESC_DEFINIT;

    if (sb_set_title_text(list->title, list->title_icon, screen))
        return false; /* the sbs is handling the title */
    display->scroll_stop_viewport(title_text_vp);
    if (!list_display_title(list, screen))
        return false;
    *title_text_vp = *(list->parent[screen]);
    linedes.height = list->line_height[screen];
    title_text_vp->height = linedes.height;

#if LCD_DEPTH > 1
    /* XXX: Do we want to support the separator on remote displays? */
    if (display->screen_type == SCREEN_MAIN && global_settings.list_separator_height != 0)
        linedes.separator_height = abs(global_settings.list_separator_height)
                                + (lcd_get_dpi() > 200 ? 2 : 1);
#endif

#ifdef HAVE_LCD_COLOR
    if (list->title_color >= 0)
        linedes.style |= (STYLE_COLORED|list->title_color);
#endif
    linedes.scroll = true;

    display->set_viewport(title_text_vp);
    int icon = list->title_icon;
    int icon_w = list_icon_width(display->screen_type);
    bool have_icons = false;
    if (icon != Icon_NOICON && list->show_icons)
    {
        have_icons = true;
    }

    struct list_putlineinfo_t list_info =
    {
        .x = 0, .y = 0, .item_indent = 0, .item_offset = 0,
         .line = -1, .icon = icon, .icon_width = icon_w,
        .display = display, .vp = title_text_vp, .linedes = &linedes, .list = list,
        .dsp_text = list->title,
        .is_selected = false, .is_title = true, .show_cursor = false,
        .have_icons = have_icons
    };
    callback_draw_item(&list_info);

    return true;
}

void list_draw(struct screen *display, struct gui_synclist *list)
{
    int start, end, item_offset, i;
    const int screen = display->screen_type;
    list_draw_item *callback_draw_item;

    const int list_start_item = list->start_item[screen];
    const bool scrollbar_in_left = (list->scrollbar == SCROLLBAR_LEFT);
    const bool scrollbar_in_right = (list->scrollbar == SCROLLBAR_RIGHT);
    const bool show_cursor = (list->cursor_style == SYNCLIST_CURSOR_NOSTYLE);
    const bool have_icons = list->callback_get_item_icon && list->show_icons;
#ifdef IPOD_6G
    const bool album_rows = (screen == SCREEN_MAIN) &&
        list->callback_draw_albumart;
    /* row ends left out of list_text_vp, see LIST_EDGE_INSET */
    struct viewport strips[2];
    int nb_strips = 0;
    struct viewport *right_strip = NULL;
    const bool row_arrows = (screen == SCREEN_MAIN) &&
        global_settings.list_arrows && list->callback_item_opens;
    const bool row_values = (screen == SCREEN_MAIN) && !album_rows &&
        list->callback_get_item_value;
    /* the scrollbar, drawn on top of the rows */
    struct viewport sb_vp;
    bool sb_overlay = false;
    int sb_items = 0, sb_min = 0, sb_max = 0;
#endif

    struct viewport *parent = (list->parent[screen]);
    struct line_desc linedes = LINE_DESC_DEFINIT;
    bool show_title;
    struct viewport *list_text_vp = &list_text[screen];
    int indent = 0;

    if (list->callback_draw_item != NULL)
        callback_draw_item = list->callback_draw_item;
    else
        callback_draw_item = _default_listdraw_fn;

    struct viewport * last_vp = display->set_viewport(parent);
    display->clear_viewport();
    if (!list->scroll_all)
        display->scroll_stop_viewport(list_text_vp);
#ifdef IPOD_6G
    if (screen == SCREEN_MAIN)
        display->scroll_stop_viewport(&value_sel_vp);
#endif
    *list_text_vp = *parent;
    if ((show_title = draw_title(display, list, callback_draw_item)))
    {
        int title_height = title_text[screen].height;
        list_text_vp->y += title_height;
        list_text_vp->height -= title_height;
    }
#ifdef IPOD_6G
    /* the fixed header first, the rows below it (list_header_height()) */
    const int header_h = list_header_height(list, screen);
    if (header_h > 0)
    {
        struct viewport header_vp = *list_text_vp;
        header_vp.height = header_h;
        display->set_viewport(&header_vp);
        list->callback_draw_header(display, &header_vp, list->data);
        display->set_viewport(parent);
        list_text_vp->y += header_h;
        list_text_vp->height -= header_h;
    }
#endif

    const int nb_lines = list_get_nb_lines(list, screen);

    linedes.height = list->line_height[screen];
    linedes.nlines = list->selected_size;
#if LCD_DEPTH > 1
    /* XXX: Do we want to support the separator on remote displays? */
    if (display->screen_type == SCREEN_MAIN)
        linedes.separator_height = abs(global_settings.list_separator_height);
#endif
    start = list_start_item;
    end = start + nb_lines;

#ifdef HAVE_TOUCHSCREEN
    /* y_pos needs to be clamped now since it can overflow the maximum
     * in some cases, and we have no easy way to prevent this beforehand */
    int max_y_pos = list->nb_items * linedes.height - list_text[screen].height;
    if (max_y_pos > 0 && list->y_pos > max_y_pos)
        list->y_pos = max_y_pos;

    int draw_offset = list_start_item * linedes.height - list->y_pos;
    /* draw some extra items to not have empty lines at the top and bottom */
    if (draw_offset > 0)
    {
        /* make it negative for more consistent apparence when switching
         * directions */
        draw_offset -= linedes.height;
        if (start > 0)
            start--;
    }
    else if (draw_offset < 0) {
        if(end < list->nb_items)
            end++;
    }

    /* If the viewport is not an exact multiple of the line height, then
     * there will be space for one more partial line. */
    int spare_space = list_text_vp->height - linedes.height * nb_lines;
    if(nb_lines < list->nb_items && spare_space > 0 && end < list->nb_items)
        if(end < list->nb_items)
            end++;
#else
    #define draw_offset 0
#endif

    /* draw the scrollbar if its needed */
    int sb_width = SCROLLBAR_WIDTH;
#ifdef IPOD_6G
    /* the knob is as wide as a classic scrollbar (the setting less one) */
    if (screen == SCREEN_MAIN)
        sb_width = SCROLLBAR_WIDTH - 1 + GUI_SCROLLBAR_OVERLAY_GAP;
#endif
    if (list->scrollbar != SCROLLBAR_OFF)
    {
        /* if the scrollbar is shown the text viewport needs to shrink */
        if (nb_lines < list->nb_items)
        {
            struct viewport vp = *list_text_vp;
            vp.width = sb_width;
#ifndef HAVE_TOUCHSCREEN
            /* touchscreens must use full viewport height
             * due to pixelwise rendering */
            vp.height = linedes.height * nb_lines;
#endif
            list_text_vp->width -= sb_width;
            if (scrollbar_in_right)
                vp.x += list_text_vp->width;
            else /* left */
                list_text_vp->x += sb_width;

#ifndef HAVE_TOUCHSCREEN
            /* button targets go itemwise */
            int scrollbar_items = list->nb_items;
            int scrollbar_min = list_start_item;
            int scrollbar_max = list_start_item + nb_lines;
#else
            /* touchscreens use pixelwise scrolling */
            int scrollbar_items = list->nb_items * linedes.height;
            int scrollbar_min = list->y_pos;
            int scrollbar_max = list->y_pos + list_text_vp->height;
#endif
#ifdef IPOD_6G
            if (screen == SCREEN_MAIN)
            {
                sb_vp = vp;
                sb_overlay = true;
                sb_items = scrollbar_items;
                sb_min = scrollbar_min;
                sb_max = scrollbar_max;
            }
            else
#endif
            {
                struct viewport *last = display->set_viewport(&vp);
                gui_scrollbar_draw(display,
                        (scrollbar_in_left? 0: 1), 0, SCROLLBAR_WIDTH-1,
                        vp.height, scrollbar_items, scrollbar_min,
                        scrollbar_max, VERTICAL);
                display->set_viewport(last);
            }
        }
        /* shift everything a bit in relation to the title */
        else if (!VP_IS_RTL(list_text_vp) && scrollbar_in_left)
            indent += sb_width;
        else if (VP_IS_RTL(list_text_vp) && scrollbar_in_right)
            indent += sb_width;
    }

#ifdef IPOD_6G
    if (screen == SCREEN_MAIN)
    {
        const int edge = (parent->x == 0) ? LIST_EDGE_INSET : 0;
        int right_end = row_arrows ? LIST_ARROW_RESERVE : edge;
        if (list->callback_item_mark)
            right_end = album_rows ? LIST_MARK_ALBUM_RESERVE
                                   : MAX(right_end, LIST_ARROW_RESERVE);
        /* not in viewports too narrow for it, e.g. a hidden UI viewport */
        if (list_text_vp->width <= 2 * right_end)
            right_end = 0;
        int left = list_text_vp->x - parent->x;
        int right = parent->x + parent->width -
                    (list_text_vp->x + list_text_vp->width);
        if (right < right_end)
        {
            list_text_vp->width -= right_end - right;
            right = right_end;
        }
        if (left + indent < edge && list_text_vp->width > 2 * edge)
            indent = edge - left;
        if (left > 0)
        {
            strips[nb_strips] = *list_text_vp;
            strips[nb_strips].x = parent->x;
            strips[nb_strips++].width = left;
        }
        if (right > 0)
        {
            strips[nb_strips] = *list_text_vp;
            strips[nb_strips].x = list_text_vp->x + list_text_vp->width;
            strips[nb_strips].width = right;
            right_strip = &strips[nb_strips++];
        }
    }
    const int album_text_x = ALBUMART_LIST_SIZE + ALBUM_TEXT_GAP;
#endif

    display->set_viewport(list_text_vp);
    int icon_w = list_icon_width(screen);
    int character_width = display->getcharwidth();

    struct list_putlineinfo_t list_info =
    {
        .x = 0, .y = 0, .vp = list_text_vp, .list = list,
        .icon_width = icon_w, .is_title = false, .show_cursor = show_cursor,
        .have_icons = have_icons, .linedes = &linedes, .display = display
    };

    for (i=start; i<end && i<list->nb_items; i++)
    {
        /* do the text */
        enum themable_icons icon;
        unsigned const char *s;
        extern char simplelist_buffer[SIMPLELIST_MAX_LINES * SIMPLELIST_MAX_LINELENGTH];
        /*char entry_buffer[MAX_PATH]; use the buffer from gui/list.c instead */
        unsigned char *entry_name;
        int line = i - start;
        int line_indent = 0;
        int style = STYLE_DEFAULT;
        bool is_selected = false;
        s = list->callback_get_item_name(i, list->data, simplelist_buffer,
                                         sizeof(simplelist_buffer));
        if (P2ID((unsigned char *)s) > VOICEONLY_DELIMITER)
            entry_name = "";
        else
            entry_name = P2STR(s);

        while (*entry_name == '\t')
        {
            line_indent++;
            entry_name++;
        }
        if (line_indent)
        {
            if (list->show_icons)
                line_indent *= icon_w;
            else
                line_indent *= character_width;
        }
        line_indent += indent;

        /* position the string at the correct offset place */
        int item_width,h;
        display->getstringsize(entry_name, &item_width, &h);
        int text_pos = indent + (list->show_icons ? icon_w : 0);
#ifdef IPOD_6G
        if (album_rows)
            text_pos = album_text_x;
#endif
        item_offset = gui_list_get_item_offset(list, item_width, text_pos,
                display, list_text_vp);

        /* draw the selected line */
        if(
#ifdef HAVE_TOUCHSCREEN
            /* don't draw it during scrolling */
            list->scroll_mode == SCROLL_NONE &&
#endif
                i >= list->selected_item
                && i <  list->selected_item + list->selected_size)
        {/* The selected item must be displayed scrolling */
#ifdef HAVE_LCD_COLOR
            if (list->selection_color)
            {
                /* Display gradient line selector */
                style = STYLE_GRADIENT;
                linedes.text_color = list->selection_color->text_color;
                linedes.line_color = list->selection_color->line_color;
                linedes.line_end_color = list->selection_color->line_end_color;
            }
            else
#endif
            if (list->cursor_style == SYNCLIST_CURSOR_INVERT
#ifdef HAVE_REMOTE_LCD
                    /* the global_settings.cursor_style check is here to make
                    * sure if they want the cursor instead of bar it will work
                    */
                    || (display->depth < 16 && list->cursor_style)
#endif
            )
            {
                /* Display inverted-line-style */
                style = STYLE_INVERT;
            }
#ifdef HAVE_LCD_COLOR
            else if (list->cursor_style == SYNCLIST_CURSOR_COLOR)
            {
                /* Display colour line selector */
                style = STYLE_COLORBAR;
                linedes.text_color = global_settings.lst_color;
                linedes.line_color = global_settings.lss_color;
            }
            else if (list->cursor_style == SYNCLIST_CURSOR_GRADIENT
#ifdef IPOD_6G
                     || list->cursor_style == SYNCLIST_CURSOR_GLOSS
#endif
                    )
            {
                /* Display gradient line selector */
                style = STYLE_GRADIENT;
#ifdef IPOD_6G
                if (list->cursor_style == SYNCLIST_CURSOR_GLOSS)
                    style |= STYLE_GLOSS;
#endif
                linedes.text_color = global_settings.lst_color;
                linedes.line_color = global_settings.lss_color;
                linedes.line_end_color = global_settings.lse_color;
            }
#endif
            is_selected = true;
        }
        
#ifdef HAVE_LCD_COLOR
        /* if the list has a color callback */
        if (list->callback_get_item_color)
        {
            int c = list->callback_get_item_color(i, list->data);
            if (c >= 0)
            {   /* if color selected */
                linedes.text_color = c;
                style |= STYLE_COLORED;
            }
        }
#endif
        linedes.style = style;
        linedes.scroll = is_selected ? true : list->scroll_all;
        linedes.line = i % list->selected_size;
        icon = list->callback_get_item_icon ?
                    list->callback_get_item_icon(i, list->data) : Icon_NOICON;


        list_info.y = line * linedes.height + draw_offset;
        list_info.is_selected = is_selected;
        list_info.item_indent = line_indent;
        list_info.line = i;
        list_info.icon = icon;
        list_info.dsp_text = entry_name;
        list_info.item_offset = item_offset;

#ifdef IPOD_6G
        char value_buf[64];
        const char *value = row_values ?
            list->callback_get_item_value(i, list->data, value_buf,
                                          sizeof(value_buf)) : NULL;
        int value_w = 0;
        const int value_end = list->callback_item_mark ?
                              LIST_VALUE_MARK_GAP : 0;
        /* the list font, or the theme's second font (secondary_values) */
        const int list_font = list_text_vp->font;
        int value_font = list_font;
        if (list->secondary_values && list_secondary_font() >= 0 &&
            font_get(list_secondary_font())->height > 0)
            value_font = list_secondary_font();
        if (value && *value)
        {
            font_getstringsize((const unsigned char *)value, &value_w, NULL,
                               value_font);
            value_w = MIN(value_w + LIST_VALUE_GAP + value_end,
                          list_text_vp->width / 2);
        }
        if (value_w > 0)
        {
            /* the name in a viewport that ends before the value */
            struct viewport *row_vp = is_selected ? &value_sel_vp
                                                  : &value_row_vp;
            *row_vp = *list_text_vp;
            row_vp->width -= value_w;
            if (!is_selected)
                linedes.scroll = false;
            display->set_viewport(row_vp);
            list_info.vp = row_vp;
            callback_draw_item(&list_info);
            list_info.vp = list_text_vp;
            /* the value, right-aligned, in the colour of values, or of
             * second lines (secondary_values) */
            struct line_desc value_line = linedes;
            value_line.scroll = false;
            if (!(is_selected &&
                  (linedes.style & (STYLE_COLORBAR | STYLE_GRADIENT))))
            {
                value_line.style |= STYLE_COLORED;
                value_line.text_color = list_theme_color(
                    (!list->secondary_values &&
                     global_settings.list_value_color != LIST_COLOR_FROM_THEME) ?
                    global_settings.list_value_color :
                    global_settings.list_secondary_color);
            }
            value_vp = *list_text_vp;
            value_vp.x += row_vp->width;
            value_vp.width = value_w;
            display->set_viewport(&value_vp);
            int w;
            font_getstringsize((const unsigned char *)value, &w, NULL,
                               value_font);
            const int value_x = MAX(value_w - value_end - w, 0);
            if (value_font == list_font)
                display->put_line(0, list_info.y, &value_line, "$*s$t",
                                  value_x, value);
            else
            {
                /* The ground or bar of the row first, then the text in the
                 * second font on the baseline of the list font, like the
                 * artist in album rows. On a colour bar it keeps the
                 * selector's text colour (value_line is a copy of
                 * linedes). */
                display->put_line(0, list_info.y, &value_line, "");
                struct line_desc text_line = value_line;
                text_line.style = STYLE_NONE | STYLE_COLORED;
                text_line.height = font_get(value_font)->height;
                text_line.separator_height = 0;
                int text_y = list_info.y + linedes.height / 2 -
                             font_get(list_font)->height / 2 +
                             font_get(list_font)->ascent -
                             font_get(value_font)->ascent;
                value_vp.font = value_font;
                display->put_line(0, text_y, &text_line, "$*s$t",
                                  value_x, value);
                value_vp.font = list_font;
            }
            display->set_viewport(list_text_vp);
        }
        else if (album_rows)
        {
            /* The row background or selection bar right of the cover first,
             * then both text lines and the cover. The text keeps its gap to
             * the cover also when indent shifts other lists. */
            line_indent -= indent;
            list_info.item_indent = line_indent;
            list_info.have_icons = false;
            const char *title = list_info.dsp_text;
            list_info.dsp_text = "";
            list_info.x = ALBUMART_LIST_SIZE;
            callback_draw_item(&list_info);
            list_info.dsp_text = title;
            list_info.x = album_text_x;
            const char *albumartist = list->callback_get_albumartist ?
                list->callback_get_albumartist(i, list->data) : NULL;
            if (albumartist && *albumartist)
            {
                struct line_desc text_line = linedes;
                int text_y = list_info.y +
                    (linedes.height - 2 * display->getcharheight()) / 2;
                text_line.height = display->getcharheight();
                text_line.separator_height = 0;
                /* The text scroller redraws only this title line. It must
                 * repaint the row background before moving the glyphs, or
                 * the old letters remain as a dark trail. */
                text_line.style = linedes.style;
                /* a gradient continues the one of the whole row */
                text_line.deco_height = linedes.height;
                text_line.deco_offset = text_y - list_info.y;
                display->put_line(list_info.x, text_y, &text_line,
                                  "$*s$*t", line_indent, item_offset, title);
                text_line.style = STYLE_NONE | STYLE_COLORED;
                /* On a colour selector bar the artist keeps the title's
                 * selector text colour (text_line is a copy of linedes). */
                if (!(is_selected &&
                      (linedes.style & (STYLE_COLORBAR | STYLE_GRADIENT))))
                    text_line.text_color =
                        list_theme_color(global_settings.list_secondary_color);
                text_line.scroll = false;
                /* in the theme's second font if it has one (regular
                 * instead of bold), on the baseline of the list font */
                int artist_y = text_y + display->getcharheight();
                int list_font = list_text_vp->font;
                int sec = list_secondary_font();
                if (sec >= 0 && font_get(sec)->height > 0)
                {
                    artist_y += font_get(list_font)->ascent -
                                font_get(sec)->ascent;
                    list_text_vp->font = sec;
                    text_line.height = font_get(sec)->height;
                }
                display->put_line(list_info.x, artist_y,
                                  &text_line, "$*s$t", line_indent,
                                  albumartist);
                list_text_vp->font = list_font;
            }
            else
                callback_draw_item(&list_info);
            list->callback_draw_albumart(i, list->data, 0, list_info.y +
                (linedes.height - ALBUMART_LIST_SIZE) / 2);
            list_info.x = 0;
        }
        else
#endif
            callback_draw_item(&list_info);
#ifdef IPOD_6G
        /* continue the row background into the strips */
        for (int k = 0; k < nb_strips; k++)
        {
            display->set_viewport(&strips[k]);
            display->put_line(0, list_info.y, &linedes, "");
        }
        if (right_strip && row_arrows &&
            list->callback_item_opens(i, list->data) &&
            right_strip->width >= LIST_ARROW_CENTER + LIST_ARROW_W / 2)
        {
            display->set_viewport(right_strip);
            unsigned fg = display->get_foreground();
            display->set_foreground(
                (is_selected && (linedes.style & (STYLE_COLORBAR |
                                                  STYLE_GRADIENT))) ?
                (unsigned)global_settings.lst_color :
                list_theme_color(global_settings.list_arrow_color));
            display->set_drawmode(DRMODE_FG);
            lcd_alpha_bitmap_part(list_arrow_mask, 0, 0, LIST_ARROW_W,
                right_strip->width - LIST_ARROW_CENTER - LIST_ARROW_W / 2,
                list_info.y + (linedes.height - LIST_ARROW_H) / 2,
                LIST_ARROW_W, LIST_ARROW_H);
            display->set_drawmode(DRMODE_SOLID);
            display->set_foreground(fg);
        }
        int mark = (right_strip && list->callback_item_mark) ?
            list->callback_item_mark(i, list->data) : LIST_MARK_NONE;
        if (mark != LIST_MARK_NONE)
        {
            const bool speaker = (mark == LIST_MARK_PLAYING);
            const int w = speaker ? LIST_SPEAKER_W : LIST_DOT_W;
            const int h = speaker ? LIST_SPEAKER_H : LIST_DOT_H;
            const int centre = (row_arrows &&
                                list->callback_item_opens(i, list->data)) ?
                LIST_MARK_BESIDE_ARROW : LIST_ARROW_CENTER;
            unsigned colour;
            if (is_selected && (linedes.style & (STYLE_COLORBAR |
                                                 STYLE_GRADIENT)))
                colour = global_settings.lst_color;
            else if (speaker)
                colour = list_theme_color(global_settings.list_arrow_color);
            else if (glossy_dark()) /* the accent's light end: the dark
                                     * blue is too weak on dark lists */
                colour = LCD_RGBPACK(0x3d, 0x82, 0xe0);
            else /* the accent: the dark blue of the selection bar */
                colour = global_settings.lsg_bottom_color ==
                         LIST_COLOR_FROM_THEME ?
                         (unsigned)global_settings.lse_color :
                         (unsigned)global_settings.lsg_bottom_color;
            if (right_strip->width >= centre + w / 2)
            {
                display->set_viewport(right_strip);
                unsigned fg = display->get_foreground();
                display->set_foreground(colour);
                display->set_drawmode(DRMODE_FG);
                lcd_alpha_bitmap_part(speaker ? list_speaker_mask
                                              : list_dot_mask,
                    0, 0, w, right_strip->width - centre - w / 2,
                    list_info.y + (linedes.height - h) / 2, w, h);
                display->set_drawmode(DRMODE_SOLID);
                display->set_foreground(fg);
            }
        }
        if (nb_strips)
            display->set_viewport(list_text_vp);
#endif
    }
#ifdef IPOD_6G
    if (screen == SCREEN_MAIN)
        sb_saved_list = NULL;
    if (sb_overlay)
    {
        display->set_viewport(&sb_vp);
        sb_saved_vp = sb_vp;
        sb_saved_items = sb_items;
        sb_saved_min = sb_min;
        sb_saved_max = sb_max;
        sb_saved_right = !scrollbar_in_left;
        if (sb_vp.width <= SB_SAVED_WIDTH && sb_vp.height <= LCD_HEIGHT)
        {
            sb_saved_copy(true);
            sb_saved_list = list;
        }
        sb_saved_draw_knob(display, list);
    }
#endif
    display->set_viewport(last_vp);
}

#if defined(HAVE_TOUCHSCREEN)
/* This needs to be fixed if we ever get more than 1 touchscreen on a target. */

static void do_touch_scroll(struct gui_synclist *gui_list, int new_y_pos)
{
    if (new_y_pos < 0)
        new_y_pos = 0;

    int line_height = gui_list->line_height[SCREEN_MAIN];
    int new_start = new_y_pos / line_height;
    int nb_lines = list_get_nb_lines(gui_list, SCREEN_MAIN);
    if (new_start > gui_list->nb_items - nb_lines)
    {
        new_start = gui_list->nb_items - nb_lines;
        new_y_pos = new_start * line_height;
    }

    int new_item = new_start + nb_lines/2;
    if (gui_list->selected_size > 1)
        new_item -= new_item % gui_list->selected_size;

    gui_list->selected_item = new_item;
    gui_list->start_item[SCREEN_MAIN] = new_start;
    gui_list->y_pos = new_y_pos;
}

/* Handle touch scrolling using the scrollbar. Pass the screen y-coordinate
 * of the current touch position. */
static int scrollbar_scroll(struct gui_synclist *gui_list, int y)
{
    const enum screen_type screen = SCREEN_MAIN;
    const int nb_lines = list_get_nb_lines(gui_list, screen);

    if (nb_lines < gui_list->nb_items)
    {
        const int line_height = gui_list->line_height[screen];
        int bar_height = list_text[screen].height;
        int bar_y = y - list_text[screen].y;

        if (bar_y < 0)
            bar_y = 0;
        else if(bar_y >= bar_height)
            bar_y = bar_height - 1;

        int new_y_pos = (bar_y * gui_list->nb_items * line_height) / bar_height;
        new_y_pos -= (nb_lines * line_height) / 2;

        do_touch_scroll(gui_list, new_y_pos);

        return ACTION_REDRAW;
    }

    return ACTION_NONE;
}

/* Handle swipe scrolling on a list. 'delta' is the distance to scroll
 * relative to gui_list->scroll_base_y, which should be set up at the
 * beginning of scrolling. */
static int swipe_scroll(struct gui_synclist *gui_list, int delta)
{
    /* nothing to do if the list does not scroll */
    const int nb_lines = list_get_nb_lines(gui_list, SCREEN_MAIN);
    if (nb_lines >= gui_list->nb_items)
        return ACTION_NONE;

    do_touch_scroll(gui_list, gui_list->scroll_base_y - delta);

    return ACTION_REDRAW;
}

/* kinetic scrolling, based on
 *
 * v = a*t + v0 and ds = v*dt
 *
 * In each (fixed interval) timeout, the list is advanced by ds, then
 * the v is reduced by a.
 * This way we get a linear and smooth deceleration of the scrolling
 *
 * As v is the difference of distance per time unit, v is passed (as
 * pixels moved since the last call) to the scrolling function which takes
 * care of the pixel accurate drawing
 *
 * v0 is dertermined by averaging the last 4 movements of the list
 * (the pixel and time difference is used to compute each v)
 *
 * influenced by http://stechz.com/tag/kinetic/
 * We take the easy and smooth first approach (until section "Drawbacks"),
 * since its drawbacks don't apply for us since our timers seem to be
 * relatively accurate
 */

#define SIGN(a) ((a) < 0 ? -1 : 1)
#define RELOAD_INTERVAL (HZ/25)
#define RELOAD_INTERVAL_FP ((RELOAD_INTERVAL << LIST_KINETIC_FRACBITS) / HZ)

struct kinetic_cb_data {
    struct gui_synclist *list;
    long velocity;
    long distance;
    long scroll_duration;
    long press_duration;
};

struct kinetic {
    /* callback for performing the scroll animation */
    struct kinetic_cb_data cb_data;
    struct timeout tmo;
};

static struct kinetic kinetic;
static struct gesture_vel list_gvel;

/*
 * NOTE: defaults were chosen for the Shanling Q1, and may need
 *       tuning for other devices
 */

const struct list_kinetic_scroll_settings list_kinetic_scroll_accel_default = {
    .a0 = 200 << LIST_KINETIC_FRACBITS,         /* 200.0 */
    .a1 = (6 << LIST_KINETIC_FRACBITS) / 5,     /* 1.2 */
};

const struct list_kinetic_scroll_settings list_kinetic_scroll_brake_default = {
    .a0 = 200 << LIST_KINETIC_FRACBITS,         /* 200.0 */
    .a1 = (1 << LIST_KINETIC_FRACBITS) / 2,     /* 0.5 */
};

const struct list_kinetic_scroll_settings list_kinetic_scroll_decel_default = {
    .a0 = 2000 << LIST_KINETIC_FRACBITS,        /* 2000.0 */
    .a1 = (1 << LIST_KINETIC_FRACBITS) / 2,     /* 0.5 */
    .delay = 125 * HZ / 1000,                   /* 125 ms */
};

const struct list_kinetic_scroll_settings list_kinetic_scroll_press_default = {
    .a0 = 35000 << LIST_KINETIC_FRACBITS,       /* 35000.0 */
    .a1 = 4 << LIST_KINETIC_FRACBITS,           /* 4.0 */
    .delay = 250 * HZ / 1000,                   /* 250 ms */
};

static void kinetic_stop_scrolling(struct kinetic *k, struct gui_synclist *list)
{
    if (k->cb_data.list == list)
    {
        k->cb_data.list = NULL;
        k->cb_data.velocity = 0;
        k->cb_data.distance = 0;
        timeout_cancel(&k->tmo);
    }
}

/* helper for gui/list.c to cancel scrolling if a normal button event comes */
void _gui_synclist_stop_kinetic_scrolling(struct gui_synclist *list)
{
    if (list->scroll_mode == SCROLL_KINETIC)
    {
        kinetic_stop_scrolling(&kinetic, list);
        list->scroll_mode = SCROLL_NONE;
    }
}

static long kinetic_calc_accel(long input, long duration,
                               const struct list_kinetic_scroll_settings *param)
{
    if (duration < param->delay)
        return 0;

    long x1 = input < 0 ? -input : input;
    long r = fp_mul(param->a1, x1, LIST_KINETIC_FRACBITS) +
             param->a0 + (1 << (LIST_KINETIC_FRACBITS - 1));

    return SIGN(input) * r;
}

static int kinetic_callback(struct timeout *tmo)
{
    struct kinetic_cb_data *data = (struct kinetic_cb_data*)tmo->data;
    struct gui_synclist *list = data->list;
    int pixel_diff, action;

    /* deal with cancellation */
    if (!list || list->scroll_mode != SCROLL_KINETIC)
        return 0;

    long abs_vel = data->velocity < 0 ? -data->velocity : data->velocity;
    long vel_sgn = SIGN(data->velocity);

    data->distance += fp_mul(abs_vel, RELOAD_INTERVAL_FP, LIST_KINETIC_FRACBITS);
    data->scroll_duration += RELOAD_INTERVAL;

    pixel_diff = data->distance >> LIST_KINETIC_FRACBITS;
    data->distance -= pixel_diff << LIST_KINETIC_FRACBITS;

    action = swipe_scroll(list, pixel_diff * vel_sgn);
    if (action == ACTION_REDRAW)
    {
        /* force the list to redraw */
        button_queue_post(BUTTON_REDRAW, 0);
    }

    /* calculate and apply deceleration */
    long abs_decel = 0;
    abs_decel += kinetic_calc_accel(abs_vel, data->scroll_duration,
                                    &global_settings.kinetic_scroll_decel);
    abs_decel += kinetic_calc_accel(abs_vel, data->press_duration,
                                    &global_settings.kinetic_scroll_press);
    abs_decel = fp_mul(abs_decel, RELOAD_INTERVAL_FP, LIST_KINETIC_FRACBITS);

    /*
     * Ensure velocity is smoothly reduced to zero to avoid jerky
     * scrolling near the end of scrolling.
     */
    if (abs_vel < (3 << LIST_KINETIC_FRACBITS))
        data->velocity = 0;
    else if (abs_vel < abs_decel)
        data->velocity /= 3;
    else
        data->velocity -= SIGN(data->velocity) * abs_decel;

    /* stop scrolling if we didn't move, it means we hit the end */
    if (list->y_pos == list->scroll_base_y && pixel_diff != 0)
        data->velocity = 0;
    else
        /* update base y since our scroll distance doesn't accumulate. */
        list->scroll_base_y = list->y_pos;

    if (data->velocity == 0)
    {
        list->scroll_mode = SCROLL_NONE;
        return 0;
    }

    return RELOAD_INTERVAL;
}

/* Computes the initial velocity v0 and sets up the timer */
static bool kinetic_start_scrolling(struct kinetic *k, struct gui_synclist *list)
{
    int xvel, yvel;
    gesture_vel_get(&list_gvel, &xvel, &yvel);
    if (yvel == 0)
        return false;

    long yvel_fp = yvel << LIST_KINETIC_FRACBITS;
    int vel_sgn = SIGN(k->cb_data.velocity);

    if (list->scroll_mode == SCROLL_KINETIC)
    {
        long accel;
        if (SIGN(yvel) == vel_sgn)
            accel = kinetic_calc_accel(k->cb_data.velocity, LONG_MAX,
                                       &global_settings.kinetic_scroll_accel);
        else
            accel = -kinetic_calc_accel(k->cb_data.velocity, LONG_MAX,
                                        &global_settings.kinetic_scroll_brake);

        yvel_fp += accel;
    }

    k->cb_data.list = list;
    k->cb_data.velocity += yvel_fp;
    /* also reset distance & scroll duration after a direction change */
    if (list->scroll_mode != SCROLL_KINETIC ||
        vel_sgn != SIGN(k->cb_data.velocity))
    {
        k->cb_data.distance = 0;
        k->cb_data.scroll_duration = 0;
    }

    list->scroll_mode = SCROLL_KINETIC;
    list->scroll_base_y = list->y_pos;
    timeout_register(&k->tmo, kinetic_callback, RELOAD_INTERVAL,
                     (intptr_t)&k->cb_data);
    return true;
}

#define OUTSIDE    0
#define TITLE_TEXT (1<<0)
#define TITLE_ICON (1<<1)
#define SCROLLBAR  (1<<2)
#define LIST_TEXT  (1<<3)
#define LIST_ICON  (1<<4)

#define TITLE      (TITLE_TEXT|TITLE_ICON)
#define LIST       (LIST_TEXT|LIST_ICON)

static int get_click_location(struct gui_synclist *list, int x, int y)
{
    const enum screen_type screen = SCREEN_MAIN;
    int retval = OUTSIDE;

    struct viewport *parent = list->parent[screen];
    struct viewport *text = &list_text[screen];
    struct viewport *title = &title_text[screen];

    if (viewport_point_within_vp(parent, x, y))
    {
        /* see if the title was clicked */
        if (viewport_point_within_vp(title, x, y))
            retval = TITLE_TEXT;

        /* check the title icon */
        if (list->title_icon != Icon_NOICON && list->show_icons)
        {
            int width = list_icon_width(screen);
            struct viewport vp = *title;
            if (VP_IS_RTL(&vp))
                vp.x += vp.width;
            else
                vp.x -= width;
            vp.width = width;
            if (viewport_point_within_vp(&vp, x, y))
                retval = TITLE_ICON;
        }

        /* check scrollbar if shown */
        if (retval == OUTSIDE)
        {
            bool on_scrollbar_clicked;
            int adj_x = x - text->x;
            switch (list->scrollbar)
            {
                case SCROLLBAR_OFF:
                    /*fall-through*/
                default:
                    on_scrollbar_clicked = false;
                    break;
                case SCROLLBAR_LEFT:
                    on_scrollbar_clicked = adj_x <= SCROLLBAR_WIDTH;
                    break;
                case SCROLLBAR_RIGHT:
                    on_scrollbar_clicked = adj_x > (text->x + text->width - SCROLLBAR_WIDTH);
                    break;
            }
            if (on_scrollbar_clicked)
                retval = SCROLLBAR;
        }

        /* check the text area */
        if (retval == OUTSIDE)
        {
            text = &list_text[screen];
            if (viewport_point_within_vp(text, x, y))
                retval = LIST_TEXT;
            else /* if all fails, it must be on the list icons */
                retval = LIST_ICON;
        }
    }
    return retval;
}


static int list_do_flick(const struct gesture_event *gevent)
{
    if (!global_settings.touch_enable_flick_shortcuts)
        return ACTION_NONE;

    switch (gesture_flick_get(gevent))
    {
    case GESTURE_FLICK_TOP:
        return ACTION_STD_QUICKSCREEN;
    case GESTURE_FLICK_LEFT:
        return ACTION_STD_CANCEL;
    case GESTURE_FLICK_RIGHT:
        return ACTION_TREE_WPS;
    default:
        return ACTION_NONE;
    }
}

unsigned gui_synclist_do_touchscreen(struct gui_synclist *list)
{
    struct touchevent tevent;
    struct gesture_event gevent;

    action_get_touch_event(&tevent);
    if (!action_gesture_get_event(&gevent))
        return ACTION_NONE;

    const enum screen_type screen = SCREEN_MAIN;
    struct viewport *list_vp = list->parent[screen];
    int adj_x = gevent.x - list_vp->x;
    int adj_y = gevent.y - list_vp->y;
    int line_height = list->line_height[screen];
    int start_item = list->start_item[screen];
    int start_y = start_item * line_height;
    int action = ACTION_NONE;
    int click_loc;

    if (action_gesture_is_pressed())
        kinetic.cb_data.press_duration = gevent.last_tick - gevent.start_tick;
    else
        kinetic.cb_data.press_duration = -1;

    switch (gevent.id)
    {
    case GESTURE_NONE:
        if (!action_gesture_is_pressed())
            break;
        /* fallthrough */

    case GESTURE_TAP:
    case GESTURE_LONG_PRESS:
        /* In kinetic mode taps and presses only decelerate scrolling.
         * User needs to wait until scrolling stops to select an item. */
        if (list->scroll_mode == SCROLL_KINETIC)
        {
            if (gevent.id != GESTURE_NONE)
                gesture_vel_reset(&list_gvel);
            break;
        }

        click_loc = get_click_location(list, gevent.x, gevent.y);
        if (click_loc & LIST)
        {
            int line;
            if(!skinlist_get_item(&screens[screen], list, adj_x, adj_y, &line))
            {
                line = (adj_y - (start_y - list->y_pos)) / line_height;
                if (list_display_title(list, screen))
                    line -= 1;
            }

            int new_item = start_item + line;
            if (new_item < list->nb_items)
            {
                if (list->selected_size > 1)
                    new_item -= new_item % list->selected_size;

                list->selected_item = new_item;
                gui_synclist_speak_item(list);

                if (gevent.id == GESTURE_TAP)
                    action = ACTION_STD_OK;
                else if (gevent.id == GESTURE_LONG_PRESS)
                    action = ACTION_STD_CONTEXT;
                else
                    action = ACTION_REDRAW;
            }
        }
        else if ((click_loc & TITLE) && gevent.id == GESTURE_TAP)
        {
            if (click_loc & TITLE_TEXT)
                action = ACTION_STD_CANCEL;
            else if (click_loc & TITLE_ICON)
                action = ACTION_STD_MENU;
        }
        else if (gevent.id != GESTURE_NONE && (click_loc & SCROLLBAR))
        {
            action = scrollbar_scroll(list, gevent.y);

            /* allow long press to become a motion event */
            if (gevent.id != GESTURE_TAP)
                break;
        }

        if (action != ACTION_REDRAW)
            gui_synclist_select_item(list, list->selected_item);
        if (gevent.id != GESTURE_NONE)
            action_gesture_reset();
        break;

    case GESTURE_DRAGSTART:
        gesture_vel_reset(&list_gvel);
        /* fallthrough */

    case GESTURE_DRAG:
        gesture_vel_process(&list_gvel, &tevent);

        action = list_do_flick(&gevent);
        if (action != ACTION_NONE)
        {
            action_gesture_reset();
            break;
        }

        if (list->scroll_mode == SCROLL_NONE)
        {
            list->scroll_base_y = list->y_pos;
            click_loc = get_click_location(list, gevent.ox, gevent.oy);

            if (click_loc & SCROLLBAR)
                list->scroll_mode = SCROLL_BAR;
            else if (click_loc & LIST)
                list->scroll_mode = SCROLL_SWIPE;
        }

        if (list->scroll_mode == SCROLL_BAR)
            action = scrollbar_scroll(list, gevent.y);
        else if (list->scroll_mode == SCROLL_SWIPE)
            action = swipe_scroll(list, gevent.y - gevent.oy);
        break;

    case GESTURE_RELEASE:
        if (list->scroll_mode == SCROLL_BAR)
            list->scroll_mode = SCROLL_NONE;
        else if(!kinetic_start_scrolling(&kinetic, list) &&
                list->scroll_mode != SCROLL_KINETIC)
            list->scroll_mode = SCROLL_NONE;

        action_gesture_reset();
        action = ACTION_REDRAW;
        break;

    default:
        break;
    }

    return action;
}

#endif
