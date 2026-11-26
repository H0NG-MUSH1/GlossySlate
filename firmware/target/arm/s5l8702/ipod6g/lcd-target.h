/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2009 by Dave Chapman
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
#ifndef __LCD_TARGET_H__
#define __LCD_TARGET_H__

#include <stdbool.h>

// #include "config.h"

/* define this to add support for LCDs with 16-bit command set */
#define S5L_LCD_WITH_CMDSET16

/* Keep the last complete frame on the panel while the backlight fades. */
void lcd_hold_frame_for_backlight(bool hold);

/* Keep the picture on the panel while the frame buffer goes through
 * intermediate states (theme_menu.c: the switch between light and dark,
 * where the old skin's ground shows while the new one loads). Updates go
 * only into the frame buffer; false lets them through again (the caller
 * then sends the whole frame). max_ticks: after that the panel updates
 * again by itself, so a missed release cannot freeze the screen. */
void lcd_freeze(bool freeze, long max_ticks);

/* Night mode (apps/night_mode.c): green and blue of every pixel sent to the
 * panel are scaled by green/256 and blue/256; 256, 256 is off and costs
 * nothing. Takes effect with the next update. */
void lcd_set_night_gains(unsigned green, unsigned blue);

/* define this to include support for LCD read ID command */
// #define S5L_LCD_WITH_READID

// struct lcd_info_rec* lcd_target_get_info(void);


#endif /* __LCD_TARGET_H__ */
