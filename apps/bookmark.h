/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2003 by Benjamin Metzler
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

#ifndef __BOOKMARK_H__
#define __BOOKMARK_H__

#include <stdbool.h>

enum {
    BOOKMARK_FAIL = -1,
    BOOKMARK_SUCCESS = 0,
    BOOKMARK_USB_CONNECTED = 1
};

enum {
    BOOKMARK_CANCEL,
    BOOKMARK_DONT_RESUME,
    BOOKMARK_DO_RESUME
};

int  bookmark_load_menu(void);
bool bookmark_autobookmark(bool prompt_ok);
bool bookmark_create_menu(void);
bool bookmark_mrb_load(void);
int  bookmark_autoload(const char* file);
bool bookmark_load(const char* file, bool autoload);
bool bookmark_exists(void);
bool bookmark_is_bookmarkable_state(void);
#ifdef IPOD_6G
/* plays folder dir from file, at its bookmark if that is in this file */
bool bookmark_play_media_folder(char *dir, char *file);
/* plays folder dir from its bookmark ("Resume"); false without one */
bool bookmark_resume_media_folder(char *dir);
/* the track (without the folder) of the bookmark of folder dir, if any */
bool bookmark_media_folder_track(const char *dir, char *file, size_t size);
/* removes bookmarks in the track at path ("Mark as unheard") */
void bookmark_forget_track(const char *path);
#endif

#endif /* __BOOKMARK_H__ */

