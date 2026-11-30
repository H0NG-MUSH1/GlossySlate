/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2007 Jonathan Gordon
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

#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#include "config.h"
#include "lang.h"
#include "action.h"
#include "settings.h"
#include "rbpaths.h"
#include "menu.h"
#include "dir.h"
#include "tree.h"
#include "list.h"
#include "color_picker.h"
#include "lcd.h"
#ifdef HAVE_REMOTE_LCD
#include "lcd-remote.h"
#endif
#include "backdrop.h"
#include "exported_menus.h"
#include "appevents.h"
#include "viewport.h"
#include "statusbar-skinned.h"
#include "skin_engine/skin_engine.h"
#include "splash.h"
#include "talk.h"
#include "icons.h"
#ifdef IPOD_6G
#include "option_select.h"          /* option_screen_set_changed_hook() */
#ifndef SIMULATOR
#include "lcd-target.h"             /* lcd_freeze() */
#endif
#endif
#ifdef HAVE_LCD_COLOR
#include "filetypes.h"
#endif

#ifdef HAVE_BACKDROP_IMAGE
/**
* Menu to clear the backdrop image
 */
static int clear_main_backdrop(void)
{
    global_settings.backdrop_file[0] = '-';
    global_settings.backdrop_file[1] = '\0';
    skin_backdrop_load_setting();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    viewportmanager_theme_undo(SCREEN_MAIN, true);
    settings_save();
    return 0;
}
MENUITEM_FUNCTION(clear_main_bd, 0, ID2P(LANG_CLEAR_BACKDROP),
                  clear_main_backdrop, NULL, Icon_NOICON);
#endif
#ifdef HAVE_LCD_COLOR

enum Colors {
    COLOR_FG = 0,
    COLOR_BG,
    COLOR_LSS,
    COLOR_LSE,
    COLOR_LST,
    COLOR_SEP,
    COLOR_COUNT
};
static struct colour_info
{
    int *setting;
    int lang_id;
} colors[COLOR_COUNT] = {
    [COLOR_FG] = {&global_settings.fg_color, LANG_FOREGROUND_COLOR},
    [COLOR_BG] = {&global_settings.bg_color, LANG_BACKGROUND_COLOR},
    [COLOR_LSS] = {&global_settings.lss_color, LANG_SELECTOR_START_COLOR},
    [COLOR_LSE] = {&global_settings.lse_color, LANG_SELECTOR_END_COLOR},
    [COLOR_LST] = {&global_settings.lst_color, LANG_SELECTOR_TEXT_COLOR},
    [COLOR_SEP] = {&global_settings.list_separator_color, LANG_LIST_SEPARATOR_COLOR},
};

/**
 * Menu for fore/back/selection colors
 */
static int set_color_func(void* color)
{
    int res, c = (intptr_t)color, banned_color=-1, old_color;
    /* Don't let foreground be set the same as background and vice-versa */
    if (c == COLOR_BG)
        banned_color = *colors[COLOR_FG].setting;
    else if (c == COLOR_FG || c == COLOR_SEP)
        banned_color = *colors[COLOR_BG].setting;

    old_color = *colors[c].setting;
    res = (int)set_color(&screens[SCREEN_MAIN],str(colors[c].lang_id),
                         colors[c].setting, banned_color);
    if (old_color != *colors[c].setting)
    {
        settings_save();
        settings_apply(false);
        settings_apply_skins();
    }
    return res;
}

static int reset_color(void)
{
    global_settings.fg_color = LCD_DEFAULT_FG;
    global_settings.bg_color = LCD_DEFAULT_BG;
    global_settings.lss_color = LCD_DEFAULT_LS;
    global_settings.lse_color = LCD_DEFAULT_BG;
    global_settings.lst_color = LCD_DEFAULT_FG;
    global_settings.list_separator_color = LCD_DARKGRAY;
    global_settings.colors_file[0] = '-';
    global_settings.colors_file[1] = '\0';

    read_color_theme_file();
    settings_save();
    settings_apply(false);
    settings_apply_skins();
    return 0;
}
MENUITEM_FUNCTION_W_PARAM(set_bg_col, 0, ID2P(LANG_BACKGROUND_COLOR),
                          set_color_func, (void*)COLOR_BG, NULL, Icon_NOICON);
MENUITEM_FUNCTION_W_PARAM(set_fg_col, 0, ID2P(LANG_FOREGROUND_COLOR),
                          set_color_func, (void*)COLOR_FG, NULL, Icon_NOICON);
MENUITEM_FUNCTION_W_PARAM(set_lss_col, 0, ID2P(LANG_SELECTOR_START_COLOR),
                          set_color_func, (void*)COLOR_LSS, NULL, Icon_NOICON);
MENUITEM_FUNCTION_W_PARAM(set_lse_col, 0, ID2P(LANG_SELECTOR_END_COLOR),
                          set_color_func, (void*)COLOR_LSE, NULL, Icon_NOICON);
MENUITEM_FUNCTION_W_PARAM(set_lst_col, 0, ID2P(LANG_SELECTOR_TEXT_COLOR),
                          set_color_func, (void*)COLOR_LST, NULL, Icon_NOICON);
MENUITEM_FUNCTION_W_PARAM(set_sep_col, 0, ID2P(LANG_LIST_SEPARATOR_COLOR),
                          set_color_func, (void*)COLOR_SEP, NULL, Icon_NOICON);
MENUITEM_FUNCTION(reset_colors, 0, ID2P(LANG_RESET_COLORS),
                  reset_color, NULL, Icon_NOICON);

MAKE_MENU(lss_settings, ID2P(LANG_SELECTOR_COLOR_MENU),
            NULL, Icon_NOICON,
            &set_lss_col, &set_lse_col, &set_lst_col
         );

/* now the actual menu */
MAKE_MENU(colors_settings, ID2P(LANG_COLORS_MENU),
            NULL, Icon_Display_menu,
            &lss_settings,  &set_sep_col,
            &set_bg_col, &set_fg_col, &reset_colors
         );

#endif /* HAVE_LCD_COLOR */
/*    LCD MENU                    */
/***********************************/


/************************************/
/*    BARS MENU                     */
/*                                  */

static int statusbar_callback_ex(int action,const struct menu_item_ex *this_item,
                                enum screen_type screen)
{
    (void)this_item;
    /* we save the old statusbar value here, so the old statusbars can get
     * removed and cleared from the display properly on exiting
     * (in gui_statusbar_changed() ) */
    static enum statusbar_values old_bar[NB_SCREENS];
    switch (action)
    {
        case ACTION_ENTER_MENUITEM:
            old_bar[screen] = statusbar_position(screen);
            break;
        case ACTION_EXIT_MENUITEM:
            if (old_bar[screen] != statusbar_position(screen))
                settings_apply_skins();
            break;
    }
    return ACTION_REDRAW;
}

#ifdef HAVE_REMOTE_LCD
static int statusbar_callback_remote(int action,
                                     const struct menu_item_ex *this_item,
                                     struct gui_synclist *this_list)
{
    (void)this_list;
    return statusbar_callback_ex(action, this_item, SCREEN_REMOTE);
}
#endif
static int statusbar_callback(int action,
                             const struct menu_item_ex *this_item,
                             struct gui_synclist *this_list)
{
    (void)this_list;
    return statusbar_callback_ex(action, this_item, SCREEN_MAIN);
}

MENUITEM_SETTING(scrollbar_item, &global_settings.scrollbar, NULL);
MENUITEM_SETTING(scrollbar_width, &global_settings.scrollbar_width, NULL);
MENUITEM_SETTING(statusbar, &global_settings.statusbar, statusbar_callback);
#ifdef HAVE_REMOTE_LCD
MENUITEM_SETTING(remote_statusbar, &global_settings.remote_statusbar,
                                                    statusbar_callback_remote);
#endif
MENUITEM_SETTING(volume_type, &global_settings.volume_type, NULL);
/* On the iPod 6G the battery display setting is the key lock of the skins
 * (settings_list.c). */
#if (CONFIG_BATTERY_MEASURE != 0)
#define BARS_MENU_BATTERY_DISPLAY
MENUITEM_SETTING(battery_display, &global_settings.battery_display, NULL);
#endif
#ifdef IPOD_6G
/* the second line, album art corners and key lock of the skins are entries
 * of Theme Settings of their own (theme_menu below), with File Info: the
 * pills below the track on the now playing screen */
MENUITEM_SETTING(file_info_item, &global_settings.file_info, NULL);
MAKE_MENU(bars_menu, ID2P(LANG_BARS_MENU), 0, Icon_NOICON,
          &scrollbar_item, &scrollbar_width);
#else
MAKE_MENU(bars_menu, ID2P(LANG_BARS_MENU), 0, Icon_NOICON,
          &scrollbar_item, &scrollbar_width, &statusbar,
#ifdef HAVE_REMOTE_LCD
          &remote_statusbar,
#endif
          &volume_type
#ifdef BARS_MENU_BATTERY_DISPLAY
          , &battery_display
#endif
          );
#endif

/*                                  */
/*    BARS MENU                     */
/************************************/

static struct browse_folder_info fonts = {FONT_DIR, SHOW_FONT};
static struct browse_folder_info sbs   = {SBS_DIR, SHOW_SBS};
#if CONFIG_TUNER
static struct browse_folder_info fms   = {WPS_DIR, SHOW_FMS};
#endif
#ifdef HAVE_RECORDING
static struct browse_folder_info wrs   = {WPS_DIR, SHOW_WRS};
#ifdef HAVE_REMOTE_LCD
static struct browse_folder_info rwrs  = {WPS_DIR, SHOW_RWRS};
#endif
#endif
static struct browse_folder_info wps = {WPS_DIR, SHOW_WPS};
#ifdef HAVE_REMOTE_LCD
static struct browse_folder_info rwps = {WPS_DIR, SHOW_RWPS};
static struct browse_folder_info rsbs = {SBS_DIR, SHOW_RSBS};
#if CONFIG_TUNER
static struct browse_folder_info rfms   = {WPS_DIR, SHOW_RFMS};
#endif
#endif
static struct browse_folder_info themes = {THEME_DIR, SHOW_CFG};

int browse_folder(void *param)
{
    const char *ext, *setting;
    int lang_id = -1;
    char selected[MAX_FILENAME+10];
    const struct browse_folder_info *info =
        (const struct browse_folder_info*)param;

    struct browse_context browse = {
        .dirfilter = info->show_options,
        .icon = Icon_NOICON,
        .root = info->dir,
    };

    if (!dir_exists(info->dir)) {
        splash(HZ, ID2P(LANG_PLAYLIST_DIRECTORY_ACCESS_ERROR));
        return GO_TO_PREVIOUS;
    }

    /* if we are in a special settings folder, center the current setting */
    switch(info->show_options)
    {
        case SHOW_LNG:
            ext = "lng";
            if (global_settings.lang_file[0])
                setting = global_settings.lang_file;
            else
                setting = "english";
            lang_id = LANG_LANGUAGE;
            break;
        case SHOW_WPS:
            ext = "wps";
            setting = global_settings.wps_file;
            lang_id = LANG_WHILE_PLAYING;
            break;
        case SHOW_FONT:
            ext = "fnt";
            setting = global_settings.font_file;
            lang_id = LANG_CUSTOM_FONT;
            break;
        case SHOW_SBS:
            ext = "sbs";
            setting = global_settings.sbs_file;
            lang_id = LANG_BASE_SKIN;
            break;
#if CONFIG_TUNER
        case SHOW_FMS:
            ext = "fms";
            setting = global_settings.fms_file;
            lang_id = LANG_RADIOSCREEN;
            break;
#endif /* CONFIG_TUNER */
#ifdef HAVE_RECORDING
        case SHOW_WRS:
            ext = "wrs";
            setting = global_settings.wrs_file;
            lang_id = LANG_RECORDING_SCREEN;
            break;
#ifdef HAVE_REMOTE_LCD
        case SHOW_RWRS:
            ext = "rwrs";
            setting = global_settings.rwrs_file;
            lang_id = LANG_REMOTE_RECORDING_SCREEN;
            break;
#endif
#endif
#ifdef HAVE_REMOTE_LCD
        case SHOW_RWPS:
            ext = "rwps";
            setting = global_settings.rwps_file;
            lang_id = LANG_REMOTE_WHILE_PLAYING;
            break;
        case SHOW_RSBS:
            ext = "rsbs";
            setting = global_settings.rsbs_file;
            lang_id = LANG_REMOTE_BASE_SKIN;
            break;
#if CONFIG_TUNER
        case SHOW_RFMS:
            ext = "rfms";
            setting = global_settings.rfms_file;
            lang_id = LANG_REMOTE_RADIOSCREEN;
            break;
#endif /* CONFIG_TUNER */
#endif
        default:
            ext = setting = NULL;
            break;
    }

    /* If we've found a file to center on, do it */
    if (setting)
    {
        /* if setting != NULL, ext is initialized */
        snprintf(selected, sizeof(selected), "%s.%s", setting, ext);
        browse.selected = selected;
        browse.icon = Icon_Questionmark;
        browse.title = str(lang_id);
    }

    tree_get_context()->browse = NULL;  /*bugfix - force root dir reload */
    return rockbox_browse(&browse);
}

MENUITEM_FUNCTION_W_PARAM(browse_fonts, 0, ID2P(LANG_CUSTOM_FONT),
                          browse_folder, (void*)&fonts, NULL, Icon_Font);

MENUITEM_FUNCTION_W_PARAM(browse_sbs, 0, ID2P(LANG_BASE_SKIN),
                          browse_folder, (void*)&sbs, NULL, Icon_Wps);
#if CONFIG_TUNER
MENUITEM_FUNCTION_W_PARAM(browse_fms, 0, ID2P(LANG_RADIOSCREEN),
                          browse_folder, (void*)&fms, NULL, Icon_Wps);
#endif
#ifdef HAVE_RECORDING
MENUITEM_FUNCTION_W_PARAM(browse_wrs, 0, ID2P(LANG_RECORDING_SCREEN),
                          browse_folder, (void*)&wrs, NULL, Icon_Wps);
#ifdef HAVE_REMOTE_LCD
MENUITEM_FUNCTION_W_PARAM(browse_rwrs, 0, ID2P(LANG_REMOTE_RECORDING_SCREEN),
                          browse_folder, (void*)&rwrs, NULL, Icon_Wps);
#endif
#endif
MENUITEM_FUNCTION_W_PARAM(browse_wps, 0, ID2P(LANG_WHILE_PLAYING),
                          browse_folder, (void*)&wps, NULL, Icon_Wps);
#ifdef HAVE_REMOTE_LCD
MENUITEM_FUNCTION_W_PARAM(browse_rwps, 0, ID2P(LANG_REMOTE_WHILE_PLAYING),
                          browse_folder, (void*)&rwps, NULL, Icon_Wps);
MENUITEM_FUNCTION_W_PARAM(browse_rsbs, 0, ID2P(LANG_REMOTE_BASE_SKIN),
                          browse_folder, (void*)&rsbs, NULL, Icon_Wps);
#if CONFIG_TUNER
MENUITEM_FUNCTION_W_PARAM(browse_rfms, 0, ID2P(LANG_REMOTE_RADIOSCREEN),
                          browse_folder, (void*)&rfms, NULL, Icon_Wps);
#endif
#endif

#ifndef IPOD_6G
/* iPod 6G: no "show icons", list icons are always off (settings_apply()) */
static int showicons_callback(int action,
                             const struct menu_item_ex *this_item,
                             struct gui_synclist *this_list)
{
    (void)this_item;
    (void)this_list;
    static bool old_icons;
    switch (action)
    {
        case ACTION_ENTER_MENUITEM:
            old_icons = global_settings.show_icons;
            break;
        case ACTION_EXIT_MENUITEM:
            if (old_icons != global_settings.show_icons)
                icons_init();
            break;
    }
    return ACTION_REDRAW;
}

MENUITEM_SETTING(show_icons, &global_settings.show_icons, showicons_callback);
#endif
MENUITEM_FUNCTION_W_PARAM(browse_themes, 0, ID2P(LANG_CUSTOM_THEME),
                          browse_folder, (void*)&themes, NULL, Icon_Config);

#ifdef IPOD_6G
/* GlossySlate: Appearance, light or dark (GlossySlate/DESIGN.md 3.5). Both
 * are themes of their own; choosing the other one takes its skins and
 * colours (settings_load_theme_look()) and keeps every other setting. The
 * entry is there while one of the two is the base skin. */
#define GLOSSY_LIGHT "glossyslate"
#define GLOSSY_DARK  "glossyslate_dark"

/* While the skins change, the screen goes through states that must not
 * show: leaving the option page, the status bar skin redraws for the menu
 * behind it and clears the page's rows with the old ground (white going
 * dark, black going light), the colours change before the skins, and
 * viewportmanager_theme_changed() clears the status bar and the sidebar
 * with the old backdrop. So the popup is drawn while the option page is
 * still on the screen, when it is left with the other value
 * (option_screen_set_changed_hook()), and the panel keeps that picture
 * (lcd_freeze()) while everything changes behind it. When the menu leaves
 * the entry (ACTION_EXIT_MENUITEM, with its list), the status bar skin
 * draws its new backdrop, the list clears from it and draws, the skin draws
 * again for the list's selection, and the complete frame goes to the panel
 * at once. */
#define GLOSSY_FREEZE_MAX (10 * HZ) /* also a cold disk: the safety limit */
static bool glossy_frozen, glossy_switched;

static void glossy_appearance_freeze(void)
{
    splash(0, ID2P(LANG_WAIT));     /* over the page, as on the panel */
#ifndef SIMULATOR
    lcd_freeze(true, GLOSSY_FREEZE_MAX);
#endif
    glossy_frozen = true;
}

static void glossy_appearance_thaw(void)
{
#ifndef SIMULATOR
    lcd_freeze(false, 0);
#endif
    glossy_frozen = false;
}

static void glossy_appearance_show(struct gui_synclist *list)
{
    glossy_switched = false;
    FOR_NB_SCREENS(i)
        sb_skin_update(i, true);
    if (list)
        gui_synclist_draw(list);
    FOR_NB_SCREENS(i)
        sb_skin_update(i, true);
    glossy_appearance_thaw();
    lcd_update();
}

static int glossy_appearance_callback(int action,
                                      const struct menu_item_ex *this_item,
                                      struct gui_synclist *this_list)
{
    (void)this_item;
    const char *sbs = (const char *)global_settings.sbs_file;
    if (action == ACTION_REQUEST_MENUITEM &&
        strcmp(sbs, GLOSSY_LIGHT) && strcmp(sbs, GLOSSY_DARK))
        return ACTION_EXIT_MENUITEM;
    if (action == ACTION_EXIT_MENUITEM && glossy_switched)
        glossy_appearance_show(this_list);
    return action;
}

static int glossy_appearance(void)
{
    static const struct opt_items names[] = {
        { STR(LANG_APPEARANCE_LIGHT) },
        { STR(LANG_APPEARANCE_DARK) },
    };
    const bool dark = glossy_dark();
    int choice = dark ? 1 : 0;

    glossy_frozen = false;
    option_screen_set_changed_hook(glossy_appearance_freeze);
    bool usb = set_option(str(LANG_APPEARANCE), &choice, RB_INT, names,
                          ARRAYLEN(names), NULL);
    option_screen_set_changed_hook(NULL);
    if (usb || (choice == 1) == dark)
    {
        if (glossy_frozen)          /* not expected: the hook ran */
            glossy_appearance_thaw();
        return usb ? 1 : 0;
    }
    if (!glossy_frozen)             /* not expected either */
        glossy_appearance_freeze();
    if (!settings_load_theme_look(choice ? THEME_DIR "/" GLOSSY_DARK ".cfg"
                                         : THEME_DIR "/" GLOSSY_LIGHT ".cfg"))
    {
        glossy_appearance_thaw();
        splash(HZ, ID2P(LANG_FAILED));
        return 0;
    }
    /* shown when the menu leaves the entry (glossy_appearance_callback()) */
    glossy_switched = true;
    return 0;
}
MENUITEM_FUNCTION(glossy_appearance_item, 0, ID2P(LANG_APPEARANCE),
                  glossy_appearance, glossy_appearance_callback, Icon_NOICON);
#endif
MENUITEM_SETTING(cursor_style, &global_settings.cursor_style, NULL);
#if LCD_DEPTH > 1
MENUITEM_SETTING(sep_menu, &global_settings.list_separator_height, NULL);
#endif

MAKE_MENU(theme_menu, ID2P(LANG_THEME_MENU),
            NULL, Icon_Wps,
#ifdef IPOD_6G
            &glossy_appearance_item,
            &statusbar,
            &volume_type,
#ifdef BARS_MENU_BATTERY_DISPLAY
            &battery_display,
#endif
            &file_info_item,
#endif
            &browse_themes,
            &browse_fonts,
            &browse_wps,
#ifdef HAVE_REMOTE_LCD
            &browse_rwps,
#endif
#if CONFIG_TUNER
            &browse_fms,
#ifdef HAVE_REMOTE_LCD
            &browse_rfms,
#endif
#endif
#ifdef HAVE_RECORDING
            &browse_wrs,
#ifdef HAVE_REMOTE_LCD
            &browse_rwrs,
#endif
#endif
            &browse_sbs,
#ifdef HAVE_REMOTE_LCD
            &browse_rsbs,
#endif
#ifndef IPOD_6G
            &show_icons,
#endif
#ifdef HAVE_BACKDROP_IMAGE
            &clear_main_bd,
#endif
            &bars_menu,
            &cursor_style,
#if LCD_DEPTH > 1
            &sep_menu,
#endif
#ifdef HAVE_LCD_COLOR
            &colors_settings,
#endif
);
