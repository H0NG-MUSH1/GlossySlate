/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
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
#include "config.h"
#ifdef IPOD_6G
#include <stdio.h>
#include "system.h"
#include "kernel.h"
#include "settings.h"
#include "timefuncs.h"
#include "appevents.h"
#include "lcd.h"
#include "talk.h"
#include "night_mode.h"
#ifndef SIMULATOR
#include "lcd-target.h"             /* lcd_set_night_gains() */
#endif

/* Night mode (docs/ipod6g-night-mode.md): the LCD driver scales green and
 * blue of every pixel on the way to the panel (lcd-s5l8702.c); this file
 * decides when and how much.
 *
 * Warmth 10..100 % runs from 6500 K (white as it is) to 2500 K, evenly in
 * mired (1e6 / K, even steps to the eye). The gains are the black body
 * colour of that temperature (Tanner Helland's fit) over the one of
 * 6500 K, red stays 1; in 256ths, index warmth / 10:
 *   10 % 5600 K, 50 % 3600 K, 100 % 2500 K */
static const unsigned char night_gains[11][2] = {
    { 255, 255 }, { 241, 231 }, { 228, 208 }, { 217, 187 }, { 206, 168 },
    { 197, 150 }, { 189, 133 }, { 181, 117 }, { 173, 102 }, { 167, 86 },
    { 160, 72 },
};

static bool preview;                /* the warmth page is open */
static bool last_inside;            /* the time was in the schedule */
static long next_check;             /* tick of the next look at the clock */
static unsigned cur_g = 256, cur_b = 256;

/* minutes after midnight now, -1 without a valid clock */
static int now_minutes(void)
{
    struct tm *tm = get_time();
    if (!tm || !valid_time(tm))
        return -1;
    return tm->tm_hour * 60 + tm->tm_min;
}

/* is t within [start, end)? the window may run over midnight */
static bool in_window(int t)
{
    int start = global_settings.night_mode_start;
    int end = global_settings.night_mode_end;
    if (t < 0 || start == end)
        return false;
    return start < end ? (t >= start && t < end) : (t >= start || t < end);
}

void night_mode_apply(void)
{
    unsigned g = 256, b = 256;
    if (global_settings.night_mode || preview)
    {
        int i = MIN(MAX(global_settings.night_mode_warmth, 0), 100) / 10;
        g = night_gains[i][0];
        b = night_gains[i][1];
        if (i == 0)
            g = b = 256;
    }
    if (g == cur_g && b == cur_b)
        return;
    cur_g = g;
    cur_b = b;
#ifndef SIMULATOR
    lcd_set_night_gains(g, b);
#endif
    /* the panel keeps the old colours until every pixel is sent again */
    lcd_update();
}

/* the schedule switches at its start and end time, as an edge: by hand
 * the mode can be changed in between and stays until the next time */
static void night_mode_check(void)
{
    if (!global_settings.night_mode_schedule)
        return;
    bool inside = in_window(now_minutes());
    if (inside != last_inside)
    {
        last_inside = inside;
        global_settings.night_mode = inside;
    }
    night_mode_apply();
}

/* GUI_EVENT_ACTIONUPDATE: on every get_action() of the UI thread, so a
 * look at the clock (get_time() reads the RTC once a second at most) not
 * more often than once a second */
static void night_mode_tick(unsigned short id, void *ev_data)
{
    (void)id;
    (void)ev_data;
    if (TIME_BEFORE(current_tick, next_check))
        return;
    next_check = current_tick + HZ;
    night_mode_check();
}

/* LCD_EVENT_ACTIVATION: the panel is awake again (lcd_awake(), before the
 * backlight comes on); a time may have passed while it was off */
static void night_mode_wake(unsigned short id, void *ev_data)
{
    (void)id;
    (void)ev_data;
    next_check = current_tick + HZ;
    night_mode_check();
}

/* the schedule as a level: the mode it gives for now */
static void night_mode_follow_schedule(void)
{
    last_inside = in_window(now_minutes());
    global_settings.night_mode = last_inside;
}

void night_mode_init(void)
{
    /* at every start the schedule decides, whatever was saved */
    if (global_settings.night_mode_schedule)
        night_mode_follow_schedule();
    night_mode_apply();
    next_check = current_tick + HZ;
    add_event(GUI_EVENT_ACTIONUPDATE, night_mode_tick);
    add_event(LCD_EVENT_ACTIVATION, night_mode_wake);
}

void night_mode_preview(bool on)
{
    preview = on;
    night_mode_apply();
}

void night_mode_changed(bool on)
{
    (void)on;
    night_mode_apply();
}

void night_mode_schedule_changed(bool on)
{
    if (on)
        night_mode_follow_schedule();
    night_mode_apply();
}

void night_mode_times_changed(int value)
{
    (void)value;
    if (global_settings.night_mode_schedule)
        night_mode_follow_schedule();
    night_mode_apply();
}

void night_mode_warmth_changed(int value)
{
    (void)value;
    night_mode_apply();
}

/* minutes after midnight as a clock time, 24 or 12 hour as the clock */
const char *night_mode_time_formatter(char *buf, size_t size, int value,
                                      const char *unit)
{
    (void)unit;
    int h = value / 60, m = value % 60;
    if (global_settings.timeformat)
        snprintf(buf, size, "%d:%02d %s", (h + 11) % 12 + 1, m,
                 h < 12 ? "AM" : "PM");
    else
        snprintf(buf, size, "%02d:%02d", h, m);
    return buf;
}

int32_t night_mode_time_talk(int value, int unit)
{
    (void)unit;
    return TALK_ID(value * 60, UNIT_TIME);
}
#endif /* IPOD_6G */
