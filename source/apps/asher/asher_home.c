/* Asher OS home screen.
 *  Bubbles / Dark: four glossy bubbles in an even 2x2 grid over the live
 *  wallpaper. Turning right moves right, then wraps down to the first box
 *  on the left; turning left moves left, then up to the box on the right.
 *  Classic: white and blue list with a preview pane, like the iPod. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "audio.h"
#include "misc.h"
#include "menu.h"
#include "timefuncs.h"
#include "root_menu.h"
#include "asher_ui.h"
#include "asher_prefs.h"
#include "asher_home.h"
#include "asher_theme.h"
#include "asher_wallpaper.h"
#include "asher_stats.h"
#include "asher_music.h"
#include "asher_media.h"
#include "asher_quick.h"
#include "button.h"
#include "powermgmt.h"
#include "metadata.h"

/* home screen buttons: the wheel and centre pick an item, Menu opens Now
 * Playing, and << >> play/pause control the music like on Now Playing */
#ifdef BUTTON_SCROLL_FWD
static const struct button_mapping home_map[] = {
    { ACTION_STD_NEXT,       BUTTON_SCROLL_FWD,                BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT, BUTTON_SCROLL_FWD|BUTTON_REPEAT,  BUTTON_NONE },
    { ACTION_STD_PREV,       BUTTON_SCROLL_BACK,               BUTTON_NONE },
    { ACTION_STD_PREVREPEAT, BUTTON_SCROLL_BACK|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_OK,         BUTTON_SELECT|BUTTON_REL,         BUTTON_SELECT },
    { ACTION_STD_MENU,       BUTTON_MENU|BUTTON_REL,           BUTTON_MENU },
    { ACTION_STD_QUICKSCREEN, BUTTON_MENU|BUTTON_REPEAT,       BUTTON_MENU },
    { ACTION_WPS_PLAY,       BUTTON_PLAY|BUTTON_REL,           BUTTON_PLAY },
    { ACTION_WPS_SKIPPREV,   BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT },
    { ACTION_WPS_SEEKBACK,   BUTTON_LEFT|BUTTON_REPEAT,        BUTTON_NONE },
    { ACTION_WPS_STOPSEEK,   BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT|BUTTON_REPEAT },
    { ACTION_WPS_SKIPNEXT,   BUTTON_RIGHT|BUTTON_REL,          BUTTON_RIGHT },
    { ACTION_WPS_SEEKFWD,    BUTTON_RIGHT|BUTTON_REPEAT,       BUTTON_NONE },
    { ACTION_WPS_STOPSEEK,   BUTTON_RIGHT|BUTTON_REL,          BUTTON_RIGHT|BUTTON_REPEAT },
    LAST_ITEM_IN_LIST
};
static const struct button_mapping *home_ctx(int c) { (void)c; return home_map; }
static int home_action(int timeout) { return get_custom_action(CONTEXT_PLUGIN | 2, timeout, home_ctx); }
#else
static int home_action(int timeout) { return get_action(CONTEXT_MAINMENU, timeout); }
#endif

#define NITEMS 4
static const char *names[NITEMS] = { "Music", "Settings", "Stats", "Now Playing" };
static int home_sel = 0;

static void draw_bubbles(int sel)
{
    bool moon = asher_layout == 4 && aui_sprite_w(SPR_P_MUSIC);
    aui_background(true);
    aui_topbar();
    for (int i = 0; i < NITEMS; i++)
    {
        int col = i % 2, row = i / 2;
        int cx = col ? 234 : 86;
        int top = AUI_BAR + row * ((AUI_H - AUI_BAR) / 2);
        int cy = top + 46;
        bool s = (i == sel);
        if (moon)            /* MoonPod: moons, with plain lettering under them */
        {
            if (!aui_sprite_c(s ? SPR_P_MUSIC_S + i : SPR_P_MUSIC + i, cx, cy))
                aui_round(cx - 30, cy - 30, 60, 60, 30, 0xe9e3d3, 0xaaa096);
            continue;
        }
        if (!aui_sprite_c(s ? SPR_MUSIC_S + i : SPR_MUSIC + i, cx, cy))
            aui_round(cx - 34, cy - 34, 68, 68, 34, 0x7b5cff, 0x2f8cff);
        aui_sprite_ca(SPR_LBL_MUSIC + i, cx, top + 93, s ? 256 : 190);
    }
    aui_present();
    if (moon)
        for (int i = 0; i < NITEMS; i++)
        {
            int cx = (i % 2) ? 234 : 86;
            int top = AUI_BAR + (i / 2) * ((AUI_H - AUI_BAR) / 2);
            bool s = i == sel;
            aui_text(AF_MED, cx + 1, top + 84, 0x050408, names[i], 140, 1);
            aui_text(AF_MED, cx, top + 83, s ? MP_FG : MP_MID, names[i], 140, 1);
        }
    if (!aui_sprite_w(SPR_MUSIC))
    {
        /* the picture files aren't on the iPod: say so instead of guessing */
        aui_text(AF_SMALL, AUI_W / 2, AUI_H / 2 - 16, 0xffffff, "Asher OS picture files are missing", AUI_W - 10, 1);
        aui_text(AF_SMALLR, AUI_W / 2, AUI_H / 2 + 2, 0xffffff, "Copy the whole .rockbox folder from the zip", AUI_W - 10, 1);
    }
    aui_topbar_text("");
    aui_update();
}

/* Original / Dark: the iPod's split screen. The list on the left, and on
 * the right a picture for the chosen item (the song's cover for Music and
 * Now Playing) */
static void pane_gear(int cx, int cy, unsigned c, unsigned hole)
{
    for (int a = 0; a < 8; a++)
    {
        static const signed char d[8][2] = { {0,-26},{18,-18},{26,0},{18,18},
                                             {0,26},{-18,18},{-26,0},{-18,-18} };
        aui_aa_line16((cx + d[a][0] * 3 / 4) * 16, (cy + d[a][1] * 3 / 4) * 16,
                      (cx + d[a][0]) * 16, (cy + d[a][1]) * 16, 190, c);
    }
    aui_aa_arc(cx, cy, 24, 0, 3600, c);
    aui_aa_arc(cx, cy, 9, 0, 3600, hole);
}
static void draw_list(int sel)
{
    bool dk = asher_layout == 2;
    const int rh = 30, y0 = AUI_BAR, pane = 160;
    unsigned bg = dk ? 0x000000 : 0xffffff;

    aui_fill(0, 0, pane, AUI_H, bg);
    /* the picture pane */
    int px = pane, pw = AUI_W - pane, ph = AUI_H - AUI_BAR;
    aui_vgrad(px, AUI_BAR, pw, ph, dk ? 0x2a2c31 : 0xf3f4f7, dk ? 0x0b0b0d : 0xc9cdd5);
    int cx = px + pw / 2, cy = AUI_BAR + ph / 2;
    if (sel == 0 || sel == 3)
    {
        if (aui_albumart_scaled(px, AUI_BAR + (ph - pw) / 2 - 12, pw))
            aui_reflect(px, AUI_BAR + (ph - pw) / 2 - 12, pw, pw, 40, dk ? 70 : 100);
        else
            aui_sprite_c(SPR_NOTE, cx, cy);
    }
    else if (sel == 1)
        pane_gear(cx, cy - 6, dk ? 0xb8bcc4 : 0x7d838d, dk ? 0x1b1c20 : 0xe1e4e9);
    else
    {
        /* a big iPod battery with the number under it */
        int bat = battery_level();
        int bx = cx - 40, by = cy - 30;
        aui_round(bx, by, 72, 36, 6, dk ? 0xc9ccd3 : 0x50555e, dk ? 0xc9ccd3 : 0x50555e);
        aui_round(bx + 3, by + 3, 66, 30, 4, dk ? 0x1b1c20 : 0xfdfdfe, dk ? 0x101113 : 0xdfe2e7);
        aui_round(bx + 72, by + 10, 6, 16, 2, dk ? 0xc9ccd3 : 0x50555e, dk ? 0xc9ccd3 : 0x50555e);
        if (bat > 0)
        {
            int f = (bat * 62 + 50) / 100;
            unsigned bc = aui_batt_rgb_ipod(bat);
            aui_round(bx + 5, by + 5, MAX(f, 6), 26, 3, aui_batt_shine(bc), bc);
        }
    }
    /* a soft shadow where the pane meets the list */
    for (int k = 0; k < 6; k++)
        aui_shade(px + k, AUI_BAR, 1, ph, 0, 140 + k * 20, 0x000000);
    aui_topbar();
    for (int i = 0; i < NITEMS; i++)
    {
        int y = y0 + i * rh;
        bool s = i == sel;
        if (s)
        {
            aui_vgrad(0, y, pane, rh, dk ? 0x4f9cf0 : 0x6fb3f7, dk ? 0x1450b4 : 0x1b67d4);
            aui_fill(0, y, pane, 1, dk ? 0x7ab8f7 : 0xa8d2fb);
            aui_fill(0, y + rh - 1, pane, 1, dk ? 0x0d3d8c : 0x134fae);
        }
        unsigned c = s ? 0xffffff : (dk ? 0x8a8d94 : 0x6f737b);
        for (int k = 0; k < 5; k++)
        {
            aui_fill(pane - 16 + k, y + rh / 2 - 5 + k, 2, 1, c);
            aui_fill(pane - 16 + k, y + rh / 2 + 5 - k, 2, 1, c);
        }
    }
    aui_present();
    for (int i = 0; i < NITEMS; i++)
    {
        int y = y0 + i * rh, fh = aui_font_h(AF_BIG);
        aui_text(AF_BIG, 10, y + (rh - fh) / 2,
                 i == sel ? 0xffffff : (dk ? 0xf2f2f2 : 0x000000), names[i], pane - 30, 0);
    }
    /* under the list: what's playing, small, like the iPod's own */
    {
        struct mp3entry *id3 = audio_current_track();
        if ((audio_status() & AUDIO_STATUS_PLAY) && id3)
        {
            const char *tt = aui_song_title(id3);
            const char *ar = (id3->artist && id3->artist[0]) ? id3->artist : "";
            int yy = AUI_H - 40;
            aui_text(AF_SMALL, 10, yy, dk ? 0xffffff : 0x000000, tt, pane - 16, 0);
            aui_text(AF_SMALLR, 10, yy + 17, dk ? 0x9a9ca3 : 0x6b6f78, ar, pane - 16, 0);
        }
    }
    if (sel == 2)
    {
        int bat = battery_level();
        char b[16];
        snprintf(b, sizeof(b), bat >= 0 ? "%d%%" : "--", bat);
        aui_text(AF_TITLE, cx, cy + 14, dk ? 0xffffff : 0x1d1f24, b, pw - 10, 1);
    }
    else if (sel == 1)
        aui_text(AF_MED, cx, cy + 34, dk ? 0xd8dbe2 : 0x3a3d44, "Settings", pw - 10, 1);
    aui_topbar_text("Asher OS");
    aui_update();
}

/* drawn icon, used if the icon pictures aren't on the iPod */
static void modern_icon(int i, int cx, int cy, unsigned col)
{
    unsigned top = ((((col >> 16) & 255) * 5 / 4 > 255 ? 255 : ((col >> 16) & 255) * 5 / 4) << 16)
                 | ((((col >> 8) & 255) * 5 / 4 > 255 ? 255 : ((col >> 8) & 255) * 5 / 4) << 8)
                 | ((col & 255) * 5 / 4 > 255 ? 255 : (col & 255) * 5 / 4);
    const unsigned W = 0xffffff;
    aui_round(cx - 30, cy - 30, 60, 60, 15, top, col);
    switch (i)
    {
        case 0:   /* two notes */
            aui_round(cx - 15, cy + 6, 12, 9, 4, W, W);
            aui_round(cx + 3, cy + 2, 12, 9, 4, W, W);
            aui_fill(cx - 6, cy - 14, 3, 24, W);
            aui_fill(cx + 12, cy - 18, 3, 24, W);
            aui_fill(cx - 6, cy - 18, 21, 5, W);
            break;
        case 1:   /* gear */
            for (int a = 0; a < 8; a++)
            {
                static const signed char d[8][2] = { {0,-17},{12,-12},{17,0},{12,12},
                                                     {0,17},{-12,12},{-17,0},{-12,-12} };
                aui_round(cx + d[a][0] - 4, cy + d[a][1] - 4, 9, 9, 2, W, W);
            }
            aui_round(cx - 15, cy - 15, 30, 30, 15, W, W);
            aui_round(cx - 6, cy - 6, 12, 12, 6, col, col);
            break;
        case 2:   /* rising bars */
            aui_round(cx - 14, cy + 2, 7, 13, 3, W, W);
            aui_round(cx - 3, cy - 6, 7, 21, 3, W, W);
            aui_round(cx + 8, cy - 14, 7, 29, 3, W, W);
            break;
        default:  /* play */
            for (int y = -14; y <= 14; y++)
            {
                int w = (14 - (y < 0 ? -y : y)) * 24 / 14;
                aui_fill(cx - 9, cy + y, w + 1, 1, W);
            }
            break;
    }
}

/* Modern 2026: a big widget (what's playing, or the clock) over a dock
 * of four apps */
static void draw_modern(int sel)
{
    asher_wp_prepare();
    const fb_data *f = asher_wp_full();
    if (f) memcpy(aui_fb, f, sizeof(fb_data) * AUI_W * AUI_H);
    else
    {
        const fb_data *bg = aui_modern_wallpaper();
        if (bg) memcpy(aui_fb, bg, sizeof(fb_data) * AUI_W * AUI_H);
        else aui_vgrad(0, 0, AUI_W, AUI_H, 0x7aa8ff, 0xc89cff);
    }
    aui_shade(0, 0, AUI_W, AUI_BAR + 8, 0, 190, 0x000000);   /* lets the white bar text read */
    aui_bar_dark = true;
    aui_topbar();
    struct mp3entry *id3 = audio_current_track();
    bool playing = (audio_status() & AUDIO_STATUS_PLAY) && id3;
    bool paused = audio_status() & AUDIO_STATUS_PAUSE;

    /* the widget */
    const int WX = 12, WY = AUI_BAR + 6, WW = AUI_W - 24, WH = 92;
    aui_shade(WX, WY, WW, WH, 20, 40, 0xffffff);
    int ax = WX + 11, ay = WY + 11, as = WH - 22;
    if (playing)
    {
        if (!aui_albumart_scaled(ax, ay, as))
            aui_round(ax, ay, as, as, 12, 0xff5e6c, 0xfa2346);
        else
            aui_corners(ax, ay, as, as, 10, NULL, 0xf4f4f6);
        long len = id3->length ? (long)id3->length : 1;
        int px0 = ax + as + 12, pw = WX + WW - 14 - px0, py = WY + WH - 26;
        aui_round(px0, py, pw, 4, 2, 0xd1d1d6, 0xd1d1d6);
        int fl = (int)((long long)pw * MIN((long)id3->elapsed, len) / len);
        if (fl > 0) aui_round(px0, py, MAX(4, fl), 4, 2, 0xfa2346, 0xfa2346);
    }
    /* the dock */
    const int DX = 12, DY = WY + WH + 10, DW = AUI_W - 24, DH = AUI_H - DY - 8;
    aui_shade(DX, DY, DW, DH, 24, 120, 0xffffff);
    static const unsigned fallback[NITEMS] = { 0xfa2346, 0x8e8e93, 0x0a84ff, 0xe5e5ea };
    int cxs[NITEMS];
    for (int i = 0; i < NITEMS; i++)
    {
        cxs[i] = DX + DW * (2 * i + 1) / (2 * NITEMS);
        bool s = i == sel;
        int cy = DY + 34;
        if (s) aui_shade(cxs[i] - 36, DY + 4, 72, DH - 8, 18, 150, 0xffffff);
        if (!aui_sprite_c((s ? SPR_MD_MUSIC_S : SPR_MD_MUSIC) + i, cxs[i], cy)
            && !aui_sprite_c((s ? SPR_M_MUSIC_S : SPR_M_MUSIC) + i, cxs[i], cy))
            modern_icon(i, cxs[i], cy, fallback[i]);
    }
    aui_present();

    /* widget text */
    if (playing)
    {
        int tx = ax + as + 12, tw = WX + WW - 14 - tx;
        aui_text(AF_SMALL, tx, ay, paused ? 0xff9500 : 0xfa2346, paused ? "PAUSED" : "NOW PLAYING", tw, 0);
        aui_marquee(AF_MED, tx, ay + 17, 0x1c1c1e, aui_song_title(id3), tw);
        aui_text(AF_SMALLR, tx, ay + 36, 0x6e6e73, (id3->artist && id3->artist[0]) ? id3->artist : "", tw, 0);
        {
            /* the song's time under its bar, like a phone's widget */
            char t1[16], t2[16], t3[20];
            long el = (long)id3->elapsed, ln = (long)id3->length;
            aui_fmt_time(t1, sizeof(t1), el);
            aui_fmt_time(t2, sizeof(t2), ln > el ? ln - el : 0);
            snprintf(t3, sizeof(t3), "-%s", t2);
            int ty = WY + WH - 21;
            aui_text(AF_SMALLR, tx, ty, 0x6e6e73, t1, 60, 0);
            aui_text(AF_SMALLR, WX + WW - 14, ty, 0x6e6e73, t3, 60, 2);
        }
    }
    else
    {
        char buf[32];
        struct tm *tm = get_time();
        static const char *dn[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
        static const char *mn[12] = { "January", "February", "March", "April", "May", "June", "July",
                                      "August", "September", "October", "November", "December" };
        aui_time_str(buf, sizeof(buf));
        char *sp = strchr(buf, ' ');
        if (sp) *sp = 0;
        aui_text(AF_TITLE, WX + 16, WY + 14, 0x1c1c1e, buf, 140, 0);
        snprintf(buf, sizeof(buf), "%s, %s %d", dn[tm->tm_wday % 7], mn[tm->tm_mon % 12], tm->tm_mday);
        aui_text(AF_SMALL, WX + 16, WY + 52, 0x3a3a3c, buf, WW - 32, 0);
        int bat = battery_level();
        if (bat >= 0)
        {
            snprintf(buf, sizeof(buf), "%d%%", bat);
            aui_text(AF_SMALLR, WX + 16, WY + 70, 0x6e6e73, buf, 60, 0);
        }
    }
    for (int i = 0; i < NITEMS; i++)
    {
        const char *nm = i == 2 ? "Info" : i == 3 ? "Playing" : names[i];
        aui_text(AF_SMALLR, cxs[i], DY + DH - 20, i == sel ? 0x000000 : 0x3a3a3c, nm, 76, 1);
    }
    if (aui_assets_old)
        aui_text(AF_SMALLR, AUI_W / 2, DY - 16, 0xffffff, "Picture files are out of date", AUI_W - 10, 1);
    aui_topbar_text("");
    aui_bar_dark = false;
    aui_update();
}

static void draw(int sel)
{
    if (asher_layout == 3) draw_modern(sel);
    else if (asher_layout == 1) draw_list(sel);
    else if (asher_layout == 2) draw_list(sel);
    else draw_bubbles(sel);
}

/* run the chosen item: 0 = stay on the home screen */
static int open_item(int i)
{
    switch (i)
    {
        case 0: return asher_music();
        case 1: return GO_TO_MAINMENU;
        case 2: asher_wheel_zone(WZ_OTHER); asher_stats_screen(); return 0;
        case 3: return GO_TO_WPS;
    }
    return 0;
}

int asher_home(const struct menu_item_ex *root, int *selected)
{
    int frame = -1, minute = -1;
    long next_sec = 0;
    bool redraw = true;
    struct amedia media = { 0 };
    (void)root; (void)selected;

    aui_begin();
#ifdef SIMULATOR
    {   /* test hook: ASHER_SS=1 opens Scroll Speed straight away */
        extern char *getenv(const char *);
        static bool once;
        int asher_scroll_speed_screen(void);
        if (!once && getenv("ASHER_SS")) { once = true; aui_end(); asher_scroll_speed_screen(); aui_begin(); }
    }
#endif
    {
        static bool checked;
        if (!checked) { checked = true; asher_library_check_flag(); }
    }
    while (1)
    {
        asher_wheel_zone(WZ_MAIN);
        bool anim = asher_wp_animated() && (aui_theme()->wallpaper || aui_theme()->modern);
        if (aui_woke()) redraw = true;
        if (aui_screen_on())
        {
            int f = asher_wp_frame_no(), m = get_time()->tm_min;
            /* 2.7: Modern's song widget keeps up with the song */
            bool tick = asher_layout == 3 && (audio_status() & AUDIO_STATUS_PLAY)
                        && !(audio_status() & AUDIO_STATUS_PAUSE)
                        && TIME_AFTER(current_tick, next_sec);
            if (redraw || (anim && f != frame) || m != minute || tick)
            {
                draw(home_sel);
                frame = f; minute = m;
                next_sec = current_tick + asher_ticks_to_next_second();
                redraw = false;
            }
        }
        int tmo = anim ? asher_wp_frame_ticks() : HZ;
        if (asher_layout == 3 && (audio_status() & AUDIO_STATUS_PLAY))
            tmo = MIN(tmo, MAX(1, next_sec - current_tick));
        int action = home_action(!aui_screen_on() ? 2 * HZ : tmo);
        if (asher_media(&media, action)) continue;
        switch (action)
        {
            case ACTION_STD_NEXT:
            case ACTION_STD_NEXTREPEAT:
                home_sel = (home_sel + 1) % NITEMS;
                redraw = true;
                break;
            case ACTION_STD_PREV:
            case ACTION_STD_PREVREPEAT:
                home_sel = (home_sel + NITEMS - 1) % NITEMS;
                redraw = true;
                break;
            case ACTION_STD_OK:
            {
                int ret;
                aui_end();
                ret = open_item(home_sel);
                if (ret != 0) return ret;
                aui_begin();
                redraw = true;
                break;
            }
            case ACTION_STD_QUICKSCREEN:          /* hold Menu: music controls (2.5.8) */
                action_wait_for_release();
                asher_music_mode();
                redraw = true;
                break;
            case ACTION_STD_CANCEL:
            case ACTION_STD_MENU:
                if (audio_status()) { aui_end(); return GO_TO_WPS; }
                break;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(action) == SYS_USB_CONNECTED)
                    { aui_end(); return MENU_ATTACHED_USB; }
                redraw = true;
                break;
        }
    }
}
