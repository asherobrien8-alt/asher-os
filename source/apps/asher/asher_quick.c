/* Asher OS "hold Menu" extras.
 *  - asher_music_mode(): everywhere except Now Playing and Stats (Home,
 *    Music lists, Settings...): a music control panel with shuffle, until
 *    Menu is held (or pressed) again.
 *  - asher_shuffle_menu(): on Now Playing and Stats, a Shuffle / Repeat menu. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "audio.h"
#include "misc.h"
#include "settings.h"
#include "metadata.h"
#include "playlist.h"
#include "core_alloc.h"
#include "asher_mem.h"
#include "lcd.h"
#include "gui/viewport.h"
#include "asher_ui.h"
#include "asher_font3d.h"
#include "asher_media.h"
#include "asher_music.h"
#include "asher_prefs.h"
#include "asher_quick.h"

/* the screen underneath, dimmed, kept while the panel is up */
static int snap_handle = -1;

static bool snap_take(void)
{
    snap_handle = asher_alloc(sizeof(fb_data) * LCD_WIDTH * LCD_HEIGHT);
    if (snap_handle <= 0) { snap_handle = -1; return false; }
    lcd_set_viewport(NULL);
    memcpy(aui_fb, FBADDR(0, 0), sizeof(fb_data) * LCD_WIDTH * LCD_HEIGHT);
    aui_shade(0, 0, AUI_W, AUI_H, 0, 110, 0x000000);
    memcpy(core_get_data(snap_handle), aui_fb, sizeof(fb_data) * LCD_WIDTH * LCD_HEIGHT);
    return true;
}
static void snap_draw(void)
{
    if (snap_handle > 0)
        memcpy(aui_fb, core_get_data(snap_handle), sizeof(fb_data) * LCD_WIDTH * LCD_HEIGHT);
    else
        aui_fill(0, 0, AUI_W, AUI_H, 0x101018);
}
static void snap_free(void)
{
    if (snap_handle > 0) asher_free(snap_handle);
    snap_handle = -1;
    aui_dirty = true;       /* screens underneath redraw themselves */
}

/* 2.7: each look has its own pop-up card */
static void card(int x, int y, int w, int h, unsigned *fg, unsigned *sub)
{
    const struct aui_theme *t = aui_theme();
    switch (aui_style())
    {
        case STY_ORIG:
        case STY_DARK:
        {
            bool dk = aui_style() == STY_DARK;
            aui_round(x - 1, y - 1, w + 2, h + 2, 9, dk ? 0x5c6068 : 0x6f757e, dk ? 0x34363c : 0x6f757e);
            aui_round(x, y, w, h, 8, dk ? 0x1d1e22 : 0xffffff, dk ? 0x0c0c0e : 0xe7e9ed);
            /* a title strip like the iPod's bar */
            aui_round(x, y, w, 24, 8, dk ? 0x55585f : 0xfdfdfe, dk ? 0x2b2d32 : 0xd6dae0);
            aui_fill(x, y + 16, w, 8, dk ? 0x2b2d32 : 0xd6dae0);
            aui_fill(x, y + 24, w, 1, dk ? 0x000000 : 0x9aa0a8);
            *fg = dk ? 0xffffff : 0x000000; *sub = dk ? 0xa9adb5 : 0x5d6372;
            return;
        }
        case STY_MODERN:
            aui_shade(x, y, w, h, 22, 28, 0x1c1c1e);
            *fg = 0xffffff; *sub = 0xaeaeb2;
            return;
        case STY_MOON:
            aui_fill(x - 2, y - 2, w + 4, h + 4, MP_FG);
            aui_fill(x - 1, y - 1, w + 2, h + 2, MP_BG);
            aui_sparkle(x + w - 14, y + 12, 3, MP_FG);
            *fg = MP_FG; *sub = MP_MID;
            return;
    }
    if (t->light)
    {
        aui_round(x, y, w, h, 14, 0xffffff, 0xf4f4f8);
        *fg = 0x1c1c1e; *sub = 0x6e6e78;
    }
    else
    {
        aui_round(x - 1, y - 1, w + 2, h + 2, 15, 0x4a4f86, 0x2a2d55);
        aui_round(x, y, w, h, 14, 0x1d2040, 0x111326);
        *fg = 0xffffff; *sub = 0xb4bad8;
    }
}
static unsigned q_accent(void)
{
    switch (aui_style())
    {
        case STY_ORIG: return 0x000000;
        case STY_DARK: return 0xffffff;
        case STY_MODERN: return 0xff375f;
        case STY_MOON: return MP_FG;
    }
    return aui_theme()->accent;
}
/* where the header text goes: centred in the iPod's strip, else top left */
static void q_title(int x, int y, int w, const char *s)
{
    int sty = aui_style();
    if (sty == STY_ORIG || sty == STY_DARK)
        aui_text(AF_SMALL, x + w / 2, y + (24 - aui_font_h(AF_SMALL)) / 2, q_accent(), s, w - 16, 1);
    else
        aui_text(AF_SMALL, x + 16, y + 10, q_accent(), s, w - 32, 0);
}
static unsigned q_seltext(void)
{
    return aui_style() == STY_MODERN ? 0x000000 : aui_style() == STY_MOON ? MP_BG : 0xffffff;
}
static void q_sel(int x, int y, int w, int h)
{
    const struct aui_theme *t = aui_theme();
    switch (aui_style())
    {
        case STY_ORIG: case STY_DARK:
            aui_vgrad(x, y, w, h, 0x6fb3f7, 0x1b67d4);
            return;
        case STY_MODERN:
            aui_round(x, y, w, h, 12, 0xffffff, 0xffffff);
            return;
        case STY_MOON:
            aui_fill(x, y, w, h, MP_FG);
            return;
    }
    aui_round(x, y, w, h, 10, t->sel1, t->sel2);
}
static void q_bar(int x, int y, int w, int h, long p, long q)
{
    if (q <= 0) q = 1;
    int f = (int)((long long)w * MIN(MAX(p, 0), q) / q);
    switch (aui_style())
    {
        case STY_ORIG: case STY_DARK:
        {
            bool dk = aui_style() == STY_DARK;
            aui_fill(x, y, w, h, dk ? 0x5c6068 : 0x80868f);
            aui_vgrad(x + 1, y + 1, w - 2, h - 2, dk ? 0x1b1c20 : 0xffffff, dk ? 0x2b2d32 : 0xdfe2e7);
            if (f > 2) aui_vgrad(x + 1, y + 1, f - 2, h - 2, 0x8cc6fb, 0x1b67d4);
            return;
        }
        case STY_MODERN:
            aui_round(x, y, w, 5, 2, 0x636366, 0x636366);
            if (f > 0) aui_round(x, y, MAX(5, f), 5, 2, 0xffffff, 0xffffff);
            return;
        case STY_MOON:
        {
            aui_fill(x, y + h / 2, w, 1, MP_DIM);
            if (f > 0) aui_fill(x, y + h / 2 - 1, f, 3, MP_FG);
            return;
        }
    }
    aui_progress(x, y, w, h, p, q);
}

/* ------------------------------------------------------------------ */
/* music controls panel                                                */
/* ------------------------------------------------------------------ */
static void mm_draw(const struct amedia *m)
{
    struct mp3entry *id3 = asher_track();
    int st = audio_status();
    bool playing = (st & AUDIO_STATUS_PLAY) && id3;
    unsigned fg, sub;
    char buf[64], b2[16];
    int x = 10, y = 100, w = AUI_W - 20, h = 132;

    snap_draw();
    card(x, y, w, h, &fg, &sub);
    long pos = playing ? (m->seeking ? m->seek_pos : (long)id3->elapsed) : 0;
    bool vol = asher_media_show_vol(m);
    if (vol)
        q_bar(x + 14, y + 72, w - 28, 7, aui_volume_pct(), 100);
    else
        q_bar(x + 14, y + 72, w - 28, 7, pos, playing ? (long)id3->length : 1);
    aui_present();

    {
        int sty = aui_style();
        bool ip = sty == STY_ORIG || sty == STY_DARK;
        const char *t1 = !playing ? (ip ? "Music Controls" : "MUSIC CONTROLS")
                       : (st & AUDIO_STATUS_PAUSE) ? (ip ? "Music Controls - Paused" : "MUSIC CONTROLS - PAUSED")
                                                   : (ip ? "Music Controls - Playing" : "MUSIC CONTROLS - PLAYING");
        if (ip) aui_text(AF_SMALL, x + w / 2, y + (24 - aui_font_h(AF_SMALL)) / 2, q_accent(), t1, w - 16, 1);
        else aui_text(AF_SMALL, x + 14, y + 8, q_accent(), t1, w - 28, 0);
    }
    if (playing)
    {
        const char *title = aui_song_title(id3);
        aui_text(AF_BIG, x + 14, y + 26, fg, title, w - 28, 0);
        aui_text(AF_SMALLR, x + 14, y + 50, sub,
                 (id3->artist && id3->artist[0]) ? id3->artist : "Unknown Artist", w - 28, 0);
        if (vol)
            snprintf(buf, sizeof(buf), "Volume %d%%", aui_volume_pct());
        else
        {
            aui_fmt_time(buf, sizeof(buf), pos);
            aui_fmt_time(b2, sizeof(b2), id3->length);
            strlcat(buf, " / ", sizeof(buf));
            strlcat(buf, b2, sizeof(buf));
        }
        aui_text(AF_SMALLR, x + 14, y + 84, sub, buf, 150, 0);
    }
    else
        aui_text(AF_BIG, x + 14, y + 30, fg, "Nothing playing", w - 28, 0);
    aui_text(AF_SMALLR, x + w - 14, y + 84, sub, "hold Menu: back", 140, 2);
    /* 2.5.8: shuffle right here too (centre switches it) */
    aui_text(AF_SMALL, x + 14, y + 106, aui_style() == STY_ORIG ? 0x1a62c8 : aui_style() == STY_DARK ? 0x6ab4ff : q_accent(),
             global_settings.playlist_shuffle ? "Shuffle: On" : "Shuffle: Off", 150, 0);
    aui_text(AF_SMALLR, x + w - 14, y + 106, sub, "centre: shuffle", 140, 2);
    aui_update();
}

void asher_music_mode(void)
{
    struct amedia m = { 0 };
    long next = 0;
    aui_init();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    snap_take();
    while (1)
    {
        if (aui_woke()) next = 0;
        if (aui_screen_on() && TIME_AFTER(current_tick, next))
        {
            mm_draw(&m);
            next = current_tick + (m.seeking ? HZ / 10 : HZ / 2);
        }
        int a = get_action(CONTEXT_WPS, m.seeking ? HZ / 10 : HZ / 4);
        if (asher_media(&m, a)) { next = 0; continue; }
        if (a == ACTION_WPS_QUICKSCREEN || a == ACTION_WPS_MENU)
            break;
        if (a == ACTION_WPS_BROWSE)
        {
            asher_shuffle_set(!global_settings.playlist_shuffle);
            next = 0;
            continue;
        }
        if (a == ACTION_NONE)
        {
            if (m.vol_until && !asher_media_show_vol(&m)) { m.vol_until = 0; next = 0; }
            continue;
        }
        if (a == ACTION_WPS_STOP) continue;
        if (default_event_handler(a) == SYS_USB_CONNECTED) break;
    }
    snap_free();
    viewportmanager_theme_undo(SCREEN_MAIN, true);
}

/* ------------------------------------------------------------------ */
/* shuffle / repeat menu                                               */
/* ------------------------------------------------------------------ */
static const char *shuf_names[3] = { "Off", "Songs", "Playlists" };
static const char *rep_names[3] = { "Off", "All", "One" };

static int rep_index(void)
{
    switch (global_settings.repeat_mode)
    {
        case REPEAT_ALL: return 1;
        case REPEAT_ONE: return 2;
        default: return 0;
    }
}

#define SM_ROWS 3      /* 2.8.1: Shuffle, Repeat, Queue */
static void sm_draw(int row, int shuf, int rep)
{
    unsigned fg, sub;
    int x = 30, y = 42, w = AUI_W - 60, h = 140 + 38, rh = 38;

    snap_draw();
    card(x, y, w, h, &fg, &sub);
    for (int r = 0; r < SM_ROWS; r++)
        if (r == row)
            q_sel(x + 8, y + 34 + r * rh, w - 16, rh - 4);
    aui_present();
    q_title(x, y, w, "PLAYBACK");
    for (int r = 0; r < SM_ROWS; r++)
    {
        int yy = y + 34 + r * rh + 8;
        unsigned c = r == row ? q_seltext() : fg;
        aui_text(AF_MED, x + 20, yy, c, r == 2 ? "Queue" : r ? "Repeat" : "Shuffle", 100, 0);
        char v[24];
        if (r == 2) strlcpy(v, ">", sizeof(v));
        else snprintf(v, sizeof(v), "< %s >", r ? rep_names[rep] : shuf_names[shuf]);
        aui_text(AF_MED, x + w - 20, yy, c, v, 130, 2);
    }
    aui_text(AF_SMALLR, AUI_W / 2, y + h - 18, sub, "centre changes  -  menu closes", w - 20, 1);
    aui_update();
}

int asher_shuffle_menu(void)
{
    int row = 0, shuf = asher_shufmode, rep = rep_index();
    int shuf0 = shuf, rep0 = rep;
    int open_queue = 0;
    bool redraw = true;

    aui_init();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    snap_take();
    while (1)
    {
        if (aui_woke()) redraw = true;
        if (redraw) { sm_draw(row, shuf, rep); redraw = false; }
        int a = get_action(CONTEXT_STD, HZ);
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT:
                row = (row + 1) % SM_ROWS; redraw = true; break;
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT:
                row = (row + SM_ROWS - 1) % SM_ROWS; redraw = true; break;
            case ACTION_STD_OK:            /* centre or >> : next value */
                if (row == 2) { open_queue = 1; goto done; }   /* Queue: opens the queue */
                if (row) rep = (rep + 1) % 3; else shuf = (shuf + 1) % 3;
                redraw = true; break;
            case ACTION_STD_MENU:
            case ACTION_STD_QUICKSCREEN:
            case ACTION_STD_CANCEL:        /* << also works as "close" */
                goto done;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED) goto done;
                redraw = true;
                break;
        }
    }
done:
    if (rep != rep0)
    {
        static const int modes[3] = { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE };
        global_settings.repeat_mode = modes[rep];
        if (audio_status() & AUDIO_STATUS_PLAY)
            audio_flush_and_reload_tracks();
        settings_save();
    }
    snap_free();
    viewportmanager_theme_undo(SCREEN_MAIN, true);
    if (shuf != shuf0)
    {
        if (shuf == SHUF_PLAYLISTS)
            asher_shuffle_playlists();      /* every playlist, mixed */
        else
            asher_shuffle_set(shuf == SHUF_SONGS);
        asher_shufmode = shuf;
        asher_prefs_save();
    }
    return open_queue;
}

/* ------------------------------------------------------------------ */
/* pop-up menu (hold Play on a song)                                   */
/* ------------------------------------------------------------------ */
static void pop_draw(const char *title, const char *line, const char *const *items,
                     int n, int row)
{
    unsigned fg, sub;
    int rh = 38, w = AUI_W - 60, h = 64 + n * rh + 22;
    int x = 30, y = (AUI_H - h) / 2 + 10;

    snap_draw();
    card(x, y, w, h, &fg, &sub);
    for (int r = 0; r < n; r++)
        if (r == row)
            q_sel(x + 8, y + 56 + r * rh, w - 16, rh - 4);
    aui_present();
    q_title(x, y, w, title);
    aui_text(AF_SMALLR, x + 16, y + 30, sub, line, w - 32, 0);
    for (int r = 0; r < n; r++)
        aui_text(AF_MED, x + 20, y + 56 + r * rh + 8, r == row ? q_seltext() : fg,
                 items[r], w - 40, 0);
    aui_text(AF_SMALLR, AUI_W / 2, y + h - 18, sub, "centre picks  -  menu closes", w - 20, 1);
    aui_update();
}

int asher_popup(const char *title, const char *line, const char *const *items, int n)
{
    int row = 0, picked = -1;
    bool redraw = true;

    aui_init();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    snap_take();
    while (1)
    {
        if (aui_woke()) redraw = true;
        if (redraw) { pop_draw(title, line, items, n, row); redraw = false; }
        int a = get_action(CONTEXT_STD, asher_toast_tmo(HZ));
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT:
                row = (row + 1) % n; redraw = true; break;
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT:
                row = (row + n - 1) % n; redraw = true; break;
            case ACTION_STD_OK:
                picked = row;
                goto done;
            case ACTION_STD_MENU:
            case ACTION_STD_CANCEL:
            case ACTION_STD_QUICKSCREEN:
                goto done;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED) goto done;
                redraw = true;
                break;
        }
    }
done:
    snap_free();
    viewportmanager_theme_undo(SCREEN_MAIN, true);
    return picked;
}
