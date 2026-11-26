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
#ifndef NIGHT_MODE_H
#define NIGHT_MODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Night mode of the iPod 6G (docs/ipod6g-night-mode.md): a warmer picture,
 * switched by hand or by a daily schedule. */

void night_mode_init(void);          /* at boot, after the settings */
void night_mode_apply(void);         /* the settings to the panel */
void night_mode_preview(bool on);    /* warmth page: shown even when off */

/* callbacks of the settings (settings_list.c) */
void night_mode_changed(bool on);
void night_mode_schedule_changed(bool on);
void night_mode_times_changed(int value);
void night_mode_warmth_changed(int value);
const char *night_mode_time_formatter(char *buf, size_t size, int value,
                                      const char *unit);
int32_t night_mode_time_talk(int value, int unit);

#endif
