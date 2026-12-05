/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 Björn Stenberg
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
#include "action.h"
#include "font.h"
#ifdef HAVE_REMOTE_LCD
#include "lcd-remote.h"
#endif
#include "lang.h"
#include "usb.h"
#if defined(HAVE_USBSTACK)
#include "usb_core.h"
#ifdef USB_ENABLE_HID
#include "usb_keymaps.h"
#endif
#endif
#include "settings.h"
#include "led.h"
#include "appevents.h"
#include "usb_screen.h"
#include "skin_engine/skin_engine.h"
#include "playlist.h"
#include "misc.h"
#include "icons.h"

#include "bitmaps/usblogo.h"
#if defined(IPOD_6G) || defined(IPOD_VIDEO) || defined(IPOD_NANO3G)
#include "bitmaps/usbbg.h"
#include "bitmaps/usbstick.h"
#include "bitmaps/usbok.h"
#include "asher/asher_ui.h"
#include "asher/asher_usb.h"
#include "storage.h"
#if (CONFIG_STORAGE & STORAGE_ATA)
#include "ata.h"
#endif
#define ASHER_USB
/* Asher OS: the USB stick gently bobs up and down */
#define STICK_X ((LCD_WIDTH - BMPWIDTH_usbstick) / 2)
#define STICK_Y 14
/* Modern theme: the blue folders animation on white, read from the drive
 * while it's still the iPod's (just before the computer gets it) */
#include "core_alloc.h"
#include "asher/asher_mem.h"
#include "file.h"
struct m_anim { int handle, w, h, n, ms; size_t fsz; };
static struct m_anim m_usb = { -1 }, m_txt = { -1 };

static bool m_anim_load(struct m_anim *a, const char *path)
{
    unsigned char hd[12];
    if (a->handle > 0) return true;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    if (read(fd, hd, 12) != 12 || memcmp(hd, "AWP1", 4)) { close(fd); return false; }
    a->w = hd[4] | hd[5] << 8; a->h = hd[6] | hd[7] << 8;
    a->n = hd[8] | hd[9] << 8; a->ms = hd[10] | hd[11] << 8;
    if (a->ms < 20) a->ms = 20;
    a->fsz = (size_t)a->w * a->h * sizeof(fb_data);
    if (a->w <= 0 || a->w > LCD_WIDTH || a->h <= 0 || a->h > LCD_HEIGHT || a->n <= 0)
        { close(fd); return false; }
    a->handle = asher_alloc(a->fsz * a->n);
    if (a->handle <= 0) { a->handle = -1; close(fd); return false; }
    bool ok = read(fd, core_get_data(a->handle), a->fsz * a->n) == (ssize_t)(a->fsz * a->n);
    close(fd);
    if (!ok) { asher_free(a->handle); a->handle = -1; }
    return ok;
}
static void m_anim_free(void)
{
    if (m_usb.handle > 0) asher_free(m_usb.handle);
    if (m_txt.handle > 0) asher_free(m_txt.handle);
    m_usb.handle = m_txt.handle = -1;
}
static bool m_modern(void) { return aui_theme()->modern && m_usb.handle > 0 && m_txt.handle > 0; }
static const fb_data *m_frame(struct m_anim *a, int i)
{
    return (const fb_data *)((char *)core_get_data(a->handle) + a->fsz * (i % a->n));
}
#define M_AY 34

static void asher_usb_draw(bool full)
{
    if (asher_usbs_on())
    {
        asher_usbs_draw(full);
        return;
    }
    if (m_modern())
    {
        lcd_set_viewport(NULL);
        lcd_set_drawmode(DRMODE_SOLID);
        int x = (LCD_WIDTH - m_usb.w) / 2;
        if (full)
        {
            lcd_set_foreground(LCD_WHITE);
            lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
            lcd_bitmap(m_frame(&m_txt, 0), (LCD_WIDTH - m_txt.w) / 2, M_AY + m_usb.h + 18,
                       m_txt.w, m_txt.h);
        }
        int f = (int)((long)current_tick * (1000 / HZ) / m_usb.ms);
        lcd_bitmap(m_frame(&m_usb, f), x, M_AY, m_usb.w, m_usb.h);
        if (full) lcd_update();
        else lcd_update_rect(x, M_AY, m_usb.w, m_usb.h);
        return;
    }
    /* 2.7.4: a slow, even float (one breath every 1.6 s, drawn ~25 times
       a second) instead of 10 jumpy steps a second */
    static const signed char bob[64] = { 0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 0, 0, 0, -1, -1, -1, -2, -2, -2, -2, -3, -3, -3, -3, -3, -3, -3, -4, -3, -3, -3, -3, -3, -3, -3, -2, -2, -2, -2, -1, -1, -1, 0 };
    static int last_off = 99;
    int off = bob[(int)(((long)current_tick * (1000 / HZ) % 1600) * 64 / 1600)];
    if (!full && off == last_off) return;     /* nothing moved: no redraw */
    last_off = off;
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    if (full)
        lcd_bitmap((const fb_data *)bm_usbbg.data, 0, 0, LCD_WIDTH, LCD_HEIGHT);
    else       /* only repaint around the stick */
        lcd_bitmap_part((const fb_data *)bm_usbbg.data, STICK_X, STICK_Y - 4, LCD_WIDTH,
                        STICK_X, STICK_Y - 4, BMPWIDTH_usbstick, BMPHEIGHT_usbstick + 8);
    lcd_bitmap_transparent((const fb_data *)bm_usbstick.data, STICK_X, STICK_Y + off,
                           BMPWIDTH_usbstick, BMPHEIGHT_usbstick);
    if (full)
        lcd_update();
    else
    {
#if defined(IPOD_VIDEO) && !defined(SIMULATOR)
        extern void lcd_wait_frame_done(int max_ticks);
        lcd_wait_frame_done(3);       /* no tearing through the stick */
#endif
        lcd_update_rect(STICK_X, STICK_Y - 4, BMPWIDTH_usbstick, BMPHEIGHT_usbstick + 8);
    }
}

#endif

#ifdef HAVE_REMOTE_LCD
#include "bitmaps/remote_usblogo.h"
#endif

#if (CONFIG_STORAGE & STORAGE_MMC)
#include "ata_mmc.h"
#endif

struct usb_screen_vps_t
{
    struct viewport parent;
    struct viewport logo;
#ifndef USB_ENABLE_HID
};
#else
    struct viewport title;
};

int usb_keypad_mode;
static void draw_usb_keypad_mode(struct viewport *title)
{
    struct screen *screen = &screens[SCREEN_MAIN];
    struct viewport *last_vp = screen->set_viewport(title);
    screen->clear_viewport();
    title->flags |= VP_FLAG_ALIGN_CENTER;
    if (title->width > 1)
        screen->puts_scroll(0, 0, str(keypad_mode_name_get(usb_keypad_mode)));
    screen->set_viewport(last_vp);
}
#endif /* USB_ENABLE_HID */

#ifdef ASHER_USB
/* "OK to disconnect": shown as soon as the computer ejects the iPod. The
 * bar fills with the real finishing work (drive handed back, drive cache
 * written out, fonts and playlist back), then the screen closes by itself.
 * Pulling the cable at any point doesn't stop the finishing work. */
#define EJ_BX 60
#define EJ_BY (m_modern() ? 214 : 176)
#define EJ_BW 200
#define EJ_BH 14
#ifdef SIMULATOR
extern char *getenv(const char *);
#define EJ_EJECTED() (getenv("ASHER_EJ") != NULL)
#else
#define EJ_EJECTED() usb_was_ejected()
#endif
static bool ej_on;       /* the eject screen is up */
static int  ej_pct;      /* how full the bar is drawn, 0..1000 */

static void ej_bar(void)
{
    if (asher_usbs_on()) { asher_usbs_eject(false, ej_pct); return; }
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    if (m_modern())
    {
        /* grey track, blue fill, on white */
        int w = (EJ_BW - 4) * ej_pct / 1000;
        lcd_set_foreground(LCD_WHITE);
        lcd_fillrect(EJ_BX, EJ_BY, EJ_BW, EJ_BH);
        lcd_set_foreground(LCD_RGBPACK(229, 229, 234));
        lcd_fillrect(EJ_BX + 2, EJ_BY + 4, EJ_BW - 4, EJ_BH - 8);
        lcd_set_foreground(LCD_RGBPACK(0, 122, 255));
        if (w > 0) lcd_fillrect(EJ_BX + 2, EJ_BY + 4, w, EJ_BH - 8);
        lcd_update_rect(EJ_BX, EJ_BY, EJ_BW, EJ_BH);
        return;
    }
    lcd_bitmap_part((const fb_data *)bm_usbok.data, EJ_BX, EJ_BY, LCD_WIDTH,
                    EJ_BX, EJ_BY, EJ_BW, EJ_BH);
    lcd_set_foreground(LCD_WHITE);
    lcd_drawrect(EJ_BX + 1, EJ_BY, EJ_BW - 2, EJ_BH);
    lcd_drawrect(EJ_BX, EJ_BY + 1, EJ_BW, EJ_BH - 2);
    int w = (EJ_BW - 8) * ej_pct / 1000;
    if (w > 0) lcd_fillrect(EJ_BX + 4, EJ_BY + 4, w, EJ_BH - 8);
    lcd_update_rect(EJ_BX, EJ_BY, EJ_BW, EJ_BH);
}

static void ej_begin(void)
{
    if (ej_on) return;
    ej_on = true;
    ej_pct = 0;
    if (asher_usbs_on()) { asher_usbs_eject(true, 0); return; }
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    if (m_modern())
    {
        lcd_set_foreground(LCD_WHITE);
        lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
        lcd_bitmap(m_frame(&m_usb, 0), (LCD_WIDTH - m_usb.w) / 2, M_AY, m_usb.w, m_usb.h);
        lcd_bitmap(m_frame(&m_txt, 1), (LCD_WIDTH - m_txt.w) / 2, M_AY + m_usb.h + 6,
                   m_txt.w, m_txt.h);
    }
    else
        lcd_bitmap((const fb_data *)bm_usbok.data, 0, 0, LCD_WIDTH, LCD_HEIGHT);
    lcd_update();
    ej_bar();
}

/* while waiting on work we can't measure: creep toward 'cap' */
static void ej_creep(int cap)
{
    if (!ej_on || ej_pct >= cap) return;
    ej_pct += MAX(1, (cap - ej_pct) / 12);
    ej_bar();
}

/* a step of the work is done: glide the bar up to 'target' */
static void ej_to(int target)
{
    if (!ej_on) return;
    while (ej_pct < target)
    {
        ej_pct += MAX(8, (target - ej_pct) / 4);
        if (ej_pct > target) ej_pct = target;
        ej_bar();
        sleep(HZ / 50);
    }
}
#endif

static void handle_usb_events(struct viewport *title)
{
#if (CONFIG_STORAGE & STORAGE_MMC) && !defined(SIMULATOR)
    int next_update = 0;
#endif /* STORAGE_MMC */
    int button;

    /* Don't return until we get SYS_USB_DISCONNECTED */
#if defined(ASHER_USB) && !defined(SIMULATOR)
    long gone_since = 0;
#endif
    while(1)
    {
#ifdef ASHER_USB
        if (EJ_EJECTED())
        {
            ej_begin();          /* the computer is done: finishing up */
            ej_creep(450);       /* handing the drive back to the iPod */
        }
        else
        {
            /* 2.5.1: connected (again): never the old eject screen */
            ej_on = false;
            asher_usb_draw(false);
        }
#if !defined(SIMULATOR)
        /* 2.5.1: never wait here forever. If the drive is no longer with
         * the computer (ejected, cable out) and the "disconnected" message
         * didn't come within 3 seconds, carry on anyway */
        {
            bool usb_drive_with_computer(void);
            if (!usb_drive_with_computer() || !usb_inserted())
            {
                if (!gone_since) gone_since = current_tick;
                else if (TIME_AFTER(current_tick, gone_since + 3 * HZ))
                    return;
            }
            else
                gone_since = 0;
        }
#endif
#endif
#ifndef USB_ENABLE_HID
        (void)title;
#else
        if (global_settings.usb_hid)
        {
            button = get_hid_usb_action();
            if (button == ACTION_USB_HID_MODE_SWITCH_NEXT ||
                button == ACTION_USB_HID_MODE_SWITCH_PREV)
                draw_usb_keypad_mode(title);
        }
        else
#endif
        {
            /* hid emits the event in get_action */
#ifdef ASHER_USB
            button = button_get_w_tmo(HZ/25);   /* 2.7.4: ~25 frames a second on every theme */
#else
            send_event(GUI_EVENT_ACTIONUPDATE, NULL);
            button = button_get_w_tmo(HZ/2);
#endif
        }
        if (button == SYS_USB_DISCONNECTED)
            return;
        if (button == SYS_CHARGER_DISCONNECTED)
            reset_runtime();

/* USB-MMC bridge can report activity */
#if (CONFIG_STORAGE & STORAGE_MMC) && !defined(SIMULATOR)
        if(TIME_AFTER(current_tick,next_update))
        {
            if(usb_inserted()) {
                led(mmc_usb_active(HZ));
            }
            next_update=current_tick+HZ/2;
        }
#endif /* STORAGE_MMC */
    }
}

static void usb_screen_fix_viewports(struct screen *screen,
        struct usb_screen_vps_t *usb_screen_vps)
{
    int logo_width, logo_height;
    struct viewport *parent = &usb_screen_vps->parent;
    struct viewport *logo = &usb_screen_vps->logo;

#ifdef HAVE_REMOTE_LCD
    if (screen->screen_type == SCREEN_REMOTE)
    {
        logo_width = BMPWIDTH_remote_usblogo;
        logo_height = BMPHEIGHT_remote_usblogo;
    }
    else
#endif
    {
        logo_width = BMPWIDTH_usblogo;
        logo_height = BMPHEIGHT_usblogo;
    }

    /* Asher OS: full-screen USB picture, no status bar */
    viewportmanager_theme_enable(screen->screen_type, false, parent);

    if (logo_width  > parent->width)
        logo_width  = parent->width;
    if (logo_height > parent->height)
        logo_height = parent->height;

    *logo = *parent;
    logo->x = parent->x + parent->width - logo_width;
#ifdef HAVE_LCD_SPLIT
    switch (statusbar_position(screen))
    {
         /* start beyond split */
         case STATUSBAR_OFF:
             logo->y = parent->y + LCD_SPLIT_POS;
             break;
         case STATUSBAR_TOP:
             logo->y = parent->y + LCD_SPLIT_POS - STATUSBAR_HEIGHT;
             break;
         /* start at the top for maximum space */
         default:
             logo->y = parent->y;
             break;
    }
#else
    logo->y = parent->y + (parent->height - logo_height) / 2;
#endif
    logo->width = logo_width;
    logo->height = logo_height;

#ifdef USB_ENABLE_HID
    if (global_settings.usb_hid)
    {
        struct viewport *title = &usb_screen_vps->title;
        int char_height = font_get(parent->font)->height;
        *title = *parent;
        title->y = logo->y + logo->height + char_height;
        title->height = char_height;
        /* try to fit logo and title to parent */
        if (parent->y + parent->height < title->y + title->height)
        {
            logo->y = parent->y;
            title->y = parent->y + logo->height;
        }

        int i =0, langid = LANG_USB_KEYPAD_MODE;
        while (langid >= 0) /* ensure the USB mode strings get cached */
        {
            font_getstringsize(str(langid), NULL, NULL, title->font);
            langid = keypad_mode_name_get(i++);
        }
    }
#endif
}

static void usb_screens_draw(struct usb_screen_vps_t *usb_screen_vps_ar)
{
    struct viewport *last_vp;
    static const struct bitmap* logos[NB_SCREENS] = {
        &bm_usblogo,
#ifdef HAVE_REMOTE_LCD
        &bm_remote_usblogo,
#endif
    };
#ifdef ASHER_USB
    (void)logos; (void)last_vp; (void)usb_screen_vps_ar;
    screens[SCREEN_MAIN].backlight_on();
    asher_usb_draw(true);
    return;
#endif
    FOR_NB_SCREENS(i)
    {
        struct screen *screen = &screens[i];
        struct usb_screen_vps_t *usb_screen_vps = &usb_screen_vps_ar[i];
        struct viewport *parent = &usb_screen_vps->parent;
        struct viewport *logo = &usb_screen_vps->logo;

        last_vp = screen->set_viewport(parent);
        screen->clear_viewport();
        screen->backlight_on();
        screen->set_viewport(logo);
        screen->bmp(logos[i], 0, 0);
        screen->set_viewport(last_vp);
    }
#ifdef USB_ENABLE_HID
    if (global_settings.usb_hid)
        draw_usb_keypad_mode(&usb_screen_vps_ar[SCREEN_MAIN].title);
#endif
}


/* Asher OS: put the USB picture up immediately, before the (slow) saving
 * that happens while the computer connects */
void gui_usb_screen_preview(void)
{
#ifdef ASHER_USB
    if (aui_theme()->modern && !asher_usbs_on())
    {
        m_anim_load(&m_usb, "/.rockbox/asher/ui/m_usb.awp");
        m_anim_load(&m_txt, "/.rockbox/asher/ui/m_usbtxt.awp");
    }
    asher_usb_draw(true);
#endif
}

void gui_usb_screen_run(bool early_usb, intptr_t seqnum)
{
#ifdef SIMULATOR /* the sim allows toggling USB fast enough to overflow viewportmanagers stack */
    static bool in_usb_screen = false;
    if (in_usb_screen)
        return;
    in_usb_screen = true;
#endif

    struct usb_screen_vps_t usb_screen_vps_ar[NB_SCREENS];
    struct viewport *title = NULL;
#if defined HAVE_TOUCHSCREEN
    enum touchscreen_mode old_mode = touchscreen_get_mode();

    /* TODO: Paint buttons on screens OR switch to point mode and use
     * touchscreen as a touchpad to move the host's mouse cursor */
    touchscreen_set_mode(TOUCHSCREEN_BUTTON);
#endif

    push_current_activity(ACTIVITY_USBSCREEN);
#ifdef ASHER_USB
    /* 2.5.1: a new connection starts clean: plugging back in while the
     * last one was still finishing used to keep showing "OK to disconnect"
     * while the drive was connected again */
    ej_on = false;
#endif

#ifdef USB_ENABLE_HID
    usb_keypad_mode = global_settings.usb_keypad_mode;
    title = &usb_screen_vps_ar[SCREEN_MAIN].title;
#else
    title = NULL;
#endif

    FOR_NB_SCREENS(i)
    {
        struct screen *screen = &screens[i];
        /* we might be coming from anywhere, and the originating screen
         * can't be practically expected to cleanup the UI because
         * we're invoked via default_event_handler(), therefore we make a
         * generic cleanup here */
        screen->set_viewport(NULL);
        screen->scroll_stop();
        usb_screen_fix_viewports(screen, &usb_screen_vps_ar[i]);
    }

#if 0 /* handled in usb_screen_fix_viewports() */
    /* update the UI before disabling fonts, this maximizes the propability
     * that font cache lookups succeed during USB */
    send_event(GUI_EVENT_ACTIONUPDATE, NULL);
#endif

    if(!early_usb)
    {
        /* The font system leaves the .fnt fd's open, so we need for force close them all */
        font_disable_all();
    }
#if defined(ASHER_USB) && defined(HAVE_DISK_STORAGE) && !defined(SIMULATOR)
    /* keep the hard drive spinning while the computer uses it: spinning
     * down between the computer's reads made the drive take minutes to
     * show up (every read waited for the disk to spin up again) */
    storage_spindown(120);
#endif
#if defined(ASHER_USB) && !defined(SIMULATOR)
    /* answer the call that is current right now: the number passed in can
     * belong to an older button event, and then the answer was thrown
     * away and the drive never handed over */
    {
        uint32_t usb_current_seqnum(void);
        (void)seqnum;
        usb_acknowledge(SYS_USB_CONNECTED_ACK, usb_current_seqnum());
    }
#else
    usb_acknowledge(SYS_USB_CONNECTED_ACK, seqnum);
#endif
    usb_screens_draw(usb_screen_vps_ar);
#if defined(ASHER_USB) && defined(IPOD_VIDEO) && !defined(SIMULATOR)
    /* 2.7.4: the 5G/5.5G draws every pixel to its screen chip by hand,
       and the computer's file copying shares the CPU. Run at full speed
       here (it's on the charger anyway) so the animation keeps up. */
    cpu_boost(true);
    handle_usb_events(title);
    cpu_boost(false);
#else
    handle_usb_events(title);
#endif

#if defined(USB_ENABLE_HID)
    if (global_settings.usb_hid)
        screens[SCREEN_MAIN].scroll_stop_viewport(title);
    if (global_settings.usb_keypad_mode != usb_keypad_mode)
    {
        global_settings.usb_keypad_mode = usb_keypad_mode;
        settings_save();
    }
#endif

#ifdef HAVE_TOUCHSCREEN
    touchscreen_set_mode(old_mode);
#endif

#if defined(ASHER_USB) && defined(HAVE_DISK_STORAGE) && !defined(SIMULATOR)
    storage_spindown(global_settings.disk_spindown);
#endif
#ifdef ASHER_USB
    /* ejected, or the drive was handed back while the cable is still in */
    if (EJ_EJECTED())
        ej_begin();
    ej_to(500);                  /* drive is the iPod's again */
#endif
    if(!early_usb)
    {
        font_enable_all();
#ifdef ASHER_USB
        ej_to(600);
#endif
#ifndef ASHER_USB
        /* Not pretty, reload all settings so fonts are loaded again correctly */
        settings_apply(true);
#endif
        /* Asher OS: the fonts and skins are still in memory, so skip the
         * slow full reload - the home screen comes back right away */
#ifdef ASHER_USB
        if (ej_on)
        {
            /* make sure everything the computer copied is really on the
             * drive, not just in the drive's own memory */
#if (CONFIG_STORAGE & STORAGE_ATA) && !defined(SIMULATOR)
            ata_flush();
#elif defined(HAVE_STORAGE_FLUSH) && !defined(SIMULATOR)
            storage_flush();
#endif
            ej_to(850);
        }
        /* straight back to where you were: no loading screens just now */
        aui_quiet_until = current_tick + 4 * HZ;
#endif
        /* Reload playlist */
        playlist_resume();
    }
#ifdef ASHER_USB
    if (ej_on)
    {
        ej_to(1000);             /* all done */
        sleep(HZ / 3);
        ej_on = false;
    }
    /* whatever was on screen before USB draws itself again */
    aui_dirty = true;
    m_anim_free();
#endif

    FOR_NB_SCREENS(i)
    {
        screens[i].backlight_on();
        viewportmanager_theme_undo(i, false);
    }

    pop_current_activity();
#ifdef SIMULATOR
    in_usb_screen = false;
#endif
}
