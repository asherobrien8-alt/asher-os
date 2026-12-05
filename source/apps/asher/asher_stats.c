/* Asher OS Stats screen, laid out as retro desktop windows:
 * album_art.jpg, wallpaper.gif (live), now_playing.txt and moon.jpeg. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "powermgmt.h"
#include "power.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "audio.h"
#include "misc.h"
#include "metadata.h"
#include "timefuncs.h"
#include "settings.h"
#include "asher_ui.h"
#include "asher_font3d.h"
#include "asher_music.h"
#include "asher_media.h"
#include "asher_quick.h"
#include "asher_stats.h"
#include "asher_prefs.h"
#include "asher_theme.h"
#include "asher_wallpaper.h"
#include "moonphase.h"
#include "mv.h"

static const char *moon_l1[8] = { "New", "Waxing", "First", "Waxing", "Full", "Waning", "Last", "Waning" };
static const char *moon_l2[8] = { "Moon", "Crescent", "Quarter", "Gibbous", "Moon", "Gibbous", "Quarter", "Crescent" };

/* window bodies (must match the stats_bg picture) */
#define ART_X 10
#define ART_Y 51
#define WALL_X 147
#define WALL_Y 51
#define INFO_X 6
#define INFO_Y 181
#define MOON_X 212
#define MOON_Y 181

#define C_TEXT   0x1c1c1e
#define C_SUB    0x636366
#define C_PLAY   0x14935a
#define C_PAUSE  0xd2691e

/* free / total space in GB (one decimal, Windows-style GB) */
static bool storage_str(char *fr, size_t fn, char *tot, size_t tn)
{
    sector_t size = 0, freek = 0;
    volume_size(IF_MV(0,) &size, &freek);
    if (!size) return false;
    unsigned long long a = ((unsigned long long)freek * 10 + 524288) / 1048576;
    unsigned long long b = ((unsigned long long)size * 10 + 524288) / 1048576;
    snprintf(fr, fn, "%llu.%llu", a / 10, a % 10);
    snprintf(tot, tn, "%llu.%llu", b / 10, b % 10);
    return true;
}

static int storage_pct_used(void)
{
    sector_t size = 0, freek = 0;
    volume_size(IF_MV(0,) &size, &freek);
    if (!size) return -1;
    return (int)(((unsigned long long)(size - freek) * 100 + size / 2) / size);
}

static const char *track_title(struct mp3entry *id3)
{
    return aui_song_title(id3);
}

/* ------------------------------------------------------------------ */
/* shared bits                                                         */
/* ------------------------------------------------------------------ */
static int moon_now(void)
{
    struct tm *tm = get_time();
    return asher_moon_phase(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                            tm->tm_hour, tm->tm_min) & 7;
}
static bool charging_now(void)
{
#if CONFIG_CHARGING
    return charger_inserted();
#else
    return false;
#endif
}
/* "14h 20m left", "Charging", "Charged" */
static void batt_left(char *buf, size_t n, bool shortform)
{
    int b = battery_level();
    if (charging_now()) { strlcpy(buf, b >= 100 ? "Charged" : "Charging", n); return; }
    int mins = battery_time();
    if (mins <= 0 || b < 0) { strlcpy(buf, "--", n); return; }
    if (mins >= 60) snprintf(buf, n, shortform ? "%dh %02dm" : "%dh %02dm left", mins / 60, mins % 60);
    else snprintf(buf, n, shortform ? "%d min" : "%d min left", mins);
}
static const char *np_artist(struct mp3entry *id3)
{
    return (id3->artist && id3->artist[0]) ? id3->artist : "Unknown Artist";
}

/* 2.7.8: what Shuffle is set to: Off, Songs or Playlists */
const char *asher_shuffle_word(void)
{
    if (!global_settings.playlist_shuffle) return "Off";
    return asher_shufmode == SHUF_PLAYLISTS ? "Playlists" : "Songs";
}

/* ------------------------------------------------------------------ */
/* Original / Dark: like the iPod's About screen                       */
/* ------------------------------------------------------------------ */
static void draw_about(const struct amedia *m, bool dk)
{
    struct mp3entry *id3 = asher_track();
    bool playing = (audio_status() & AUDIO_STATUS_PLAY) && id3;
    bool vol = asher_media_show_vol(m);
    char buf[96], f1[16], t1[16];
    int bat = battery_level();
    bool st = storage_str(f1, sizeof(f1), t1, sizeof(t1));
    unsigned bg = dk ? 0x000000 : 0xffffff, lc = dk ? 0xffffff : 0x000000, vc = dk ? 0xa9adb5 : 0x5d6372;
    const int RH = 25, Y0 = AUI_BAR + 4;
    static const char *const lab[8] = { "Battery", "Time Left", "Song", "Capacity", "Available",
                                        "Moon", "Shuffle", "Version" };

    aui_fill(0, 0, AUI_W, AUI_H, bg);
    aui_topbar();
    for (int r = 1; r < 8; r++)
        aui_fill(10, Y0 + r * RH - 1, AUI_W - 20, 1, dk ? 0x1f2024 : 0xe6e8ec);
    /* battery: a small iPod battery next to the number */
    if (bat >= 0)
    {
        int x = AUI_W - 40, y = Y0 + (RH - 12) / 2;
        aui_round(x, y, 24, 12, 2, dk ? 0xc9ccd3 : 0x50555e, dk ? 0xc9ccd3 : 0x50555e);
        aui_fill(x + 1, y + 1, 22, 10, bg);
        aui_fill(x + 24, y + 3, 2, 6, dk ? 0xc9ccd3 : 0x50555e);
        int f = (bat * 20 + 50) / 100;
        if (f > 0) aui_fill(x + 2, y + 2, f, 8, aui_batt_rgb_ipod(bat));
    }
    /* song progress under the song's name */
    if (playing || vol)
    {
        long p = vol ? aui_volume_pct() : (m->seeking ? m->seek_pos : (long)id3->elapsed);
        long q = vol ? 100 : (id3->length ? (long)id3->length : 1);
        int w = 90, x = AUI_W - 10 - w, y = Y0 + 2 * RH + RH - 6;
        aui_fill(x, y, w, 3, dk ? 0x2b2d32 : 0xdfe2e7);
        aui_fill(x, y, (int)((long long)w * MIN(p, q) / q), 3, dk ? 0x6ab4ff : 0x1a62c8);
    }
    aui_present();

    for (int r = 0; r < 8; r++)
        aui_text(AF_MED, 12, Y0 + r * RH + (RH - aui_font_h(AF_MED)) / 2, lc, lab[r], 120, 0);
    int ry = Y0 + (RH - aui_font_h(AF_SMALLR)) / 2;
    if (bat >= 0) { snprintf(buf, sizeof(buf), "%d%%", bat); aui_text(AF_SMALLR, AUI_W - 46, ry, vc, buf, 60, 2); }
    batt_left(buf, sizeof(buf), true);
    aui_text(AF_SMALLR, AUI_W - 12, ry + RH, vc, buf, 150, 2);
    if (vol) snprintf(buf, sizeof(buf), "Volume %d%%", aui_volume_pct());
    else if (playing) snprintf(buf, sizeof(buf), "%s", track_title(id3));
    else strlcpy(buf, "Not playing", sizeof(buf));
    if (aui_text_w(AF_SMALLR, buf) <= 180)
        aui_text(AF_SMALLR, AUI_W - 12, ry + 2 * RH - 4, vc, buf, 180, 2);
    else
        aui_marquee(AF_SMALLR, AUI_W - 12 - 180, ry + 2 * RH - 4, vc, buf, 180);
    if (st) snprintf(buf, sizeof(buf), "%s GB", t1);
    aui_text(AF_SMALLR, AUI_W - 12, ry + 3 * RH, vc, st ? buf : "--", 150, 2);
    if (st) { strlcat(f1, " GB", sizeof(f1)); }
    aui_text(AF_SMALLR, AUI_W - 12, ry + 4 * RH, vc, st ? f1 : "--", 150, 2);
    int ph = moon_now();
    snprintf(buf, sizeof(buf), "%s %s", moon_l1[ph], moon_l2[ph]);
    aui_text(AF_SMALLR, AUI_W - 12, ry + 5 * RH, vc, buf, 150, 2);
    aui_text(AF_SMALLR, AUI_W - 12, ry + 6 * RH, global_settings.playlist_shuffle ? (dk ? 0x6ab4ff : 0x1a62c8) : vc,
             asher_shuffle_word(), 150, 2);
    aui_text(AF_SMALLR, AUI_W - 12, ry + 7 * RH, vc, "Asher OS " ASHER_OS_VERSION, 150, 2);
    aui_topbar_text("About");
    aui_update();
}

/* ------------------------------------------------------------------ */
/* Modern 2026: widgets                                                */
/* ------------------------------------------------------------------ */
static void wtile(int x, int y, int w, int h)
{
    aui_shade(x, y, w, h, 18, 34, 0xffffff);
}
static void draw_modern(const struct amedia *m)
{
    struct mp3entry *id3 = asher_track();
    int st = audio_status();
    bool playing = (st & AUDIO_STATUS_PLAY) && id3;
    bool paused = st & AUDIO_STATUS_PAUSE;
    bool vol = asher_media_show_vol(m);
    long pos = playing ? (m->seeking ? m->seek_pos : (long)id3->elapsed) : 0;
    char buf[64];
    int ph = moon_now();
    int bat = battery_level();
    const unsigned tc = 0x1c1c1e, sc = 0x6e6e73;

    asher_wp_prepare();
    const fb_data *f = asher_wp_full();
    if (f) { memcpy(aui_fb, f, sizeof(fb_data) * AUI_W * AUI_H); aui_shade(0, 0, AUI_W, AUI_H, 0, 170, 0x000000); }
    else if (!aui_sprite_fill(SPR_M_NPBG)) aui_vgrad(0, 0, AUI_W, AUI_H, 0xb48cff, 0x6aa0ff);
    aui_bar_dark = true;
    aui_topbar();

    const int G = 8, TY = AUI_BAR + 4, TH = 102, BY = TY + TH + G, BH = AUI_H - BY - 6;
    const int LW = 134, RX = G + LW + G, RW = AUI_W - RX - G;
    /* battery ring (big tile, left) */
    wtile(G, TY, LW, TH);
    /* 2.7.2: ring on top, time left under it, so nothing runs off the tile */
    int rcx = G + LW / 2, rcy = TY + 40;
    aui_aa_arc(rcx, rcy, 30, 23, 3600, 0xe5e5ea);
    if (bat > 0) aui_aa_arc(rcx, rcy, 30, 23, bat * 36, charging_now() ? 0x30d158 : aui_batt_rgb(bat));
    if (charging_now()) aui_bolt(aui_fill, rcx - 4, rcy + 9);
    /* now playing (big tile, right) */
    wtile(RX, TY, RW, TH);
    int ax = RX + 10, ay = TY + 10, as = 52;
    if (!aui_albumart_scaled(ax, ay, as))
        aui_round(ax, ay, as, as, 10, 0xff5e6c, 0xfa2346);
    else
        aui_corners(ax, ay, as, as, 8, NULL, 0xffffff);
    {
        long p = vol ? aui_volume_pct() : pos, q = vol ? 100 : (playing && id3->length ? (long)id3->length : 1);
        int px0 = RX + 10, pw = RW - 20, py = TY + TH - 16;
        aui_round(px0, py, pw, 4, 2, 0xd1d1d6, 0xd1d1d6);
        int fill = (int)((long long)pw * MIN(p, q) / q);
        if (fill > 0) aui_round(px0, py, MAX(4, fill), 4, 2, vol ? 0x0a84ff : 0xfa2346, vol ? 0x0a84ff : 0xfa2346);
    }
    /* three small tiles: storage, moon, clock */
    int sw3 = (AUI_W - 4 * G) / 3, sx[3];
    for (int k = 0; k < 3; k++) { sx[k] = G + k * (sw3 + G); wtile(sx[k], BY, sw3, BH); }
    int used = storage_pct_used();
    int scx = sx[0] + 26, scy = BY + BH / 2 + 6;
    aui_aa_arc(scx, scy, 18, 13, 3600, 0xe5e5ea);
    if (used > 0) aui_aa_arc(scx, scy, 18, 13, used * 36, 0x0a84ff);
    aui_sprite_c(SPR_MOON0 + ph, sx[1] + sw3 / 2, BY + 40);
    aui_present();

    /* battery text */
    snprintf(buf, sizeof(buf), bat >= 0 ? "%d%%" : "--", bat);
    aui_text(AF_MED, rcx, rcy - aui_font_h(AF_MED) / 2 - (charging_now() ? 4 : 0), tc, buf, 60, 1);
    batt_left(buf, sizeof(buf), false);
    aui_text(AF_SMALL, rcx, TY + TH - 22, tc, buf, LW - 12, 1);
    /* now playing text */
    int tx = ax + as + 8, tw = RX + RW - 10 - tx;
    aui_text(AF_SMALL, tx, ay, paused ? 0xff9500 : 0xfa2346,
             !playing ? "NOT PLAYING" : paused ? "PAUSED" : "PLAYING", tw, 0);
    if (playing)
    {
        aui_marquee(AF_SMALL, tx, ay + 16, tc, track_title(id3), tw);
        aui_text(AF_SMALLR, tx, ay + 32, sc, np_artist(id3), tw, 0);
    }
    else
        aui_text(AF_SMALLR, tx, ay + 18, sc, "Pick something in Music", tw, 0);
    if (vol) snprintf(buf, sizeof(buf), "Volume %d%%", aui_volume_pct());
    else snprintf(buf, sizeof(buf), "Shuffle %s", asher_shuffle_word());
    aui_text(AF_SMALLR, RX + 10, TY + TH - 34, global_settings.playlist_shuffle || vol ? 0x0a84ff : sc, buf, RW / 2, 0);
    if (playing && !vol)
    {
        /* where the song is, next to the bar it fills */
        char a[16], b[16];
        aui_fmt_time(a, sizeof(a), pos);
        aui_fmt_time(b, sizeof(b), id3->length);
        snprintf(buf, sizeof(buf), "%s / %s", a, b);
        aui_text(AF_SMALLR, RX + RW - 10, TY + TH - 34, sc, buf, RW / 2, 2);
    }
    /* small tile text */
    aui_text(AF_SMALL, sx[0] + 10, BY + 8, sc, "Storage", sw3 - 12, 0);
    {
        char f1[16], t1[16];
        if (storage_str(f1, sizeof(f1), t1, sizeof(t1)))
        {
            aui_text(AF_SMALL, sx[0] + 50, scy - 14, tc, f1, sw3 - 52, 0);
            aui_text(AF_SMALLR, sx[0] + 50, scy + 1, sc, "GB free", sw3 - 52, 0);
        }
    }
    aui_text(AF_SMALL, sx[1] + 10, BY + 8, sc, "Moon", sw3 - 12, 0);
    /* the phase on two short lines so it always fits */
    aui_text(AF_SMALLR, sx[1] + sw3 / 2, BY + BH - 31, tc, moon_l1[ph], sw3 - 8, 1);
    aui_text(AF_SMALLR, sx[1] + sw3 / 2, BY + BH - 17, sc, moon_l2[ph], sw3 - 8, 1);
    {
        struct tm *tm = get_time();
        static const char *dn[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
        static const char *mn[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
        /* everything centred in the tile: day, big date, month */
        int cx = sx[2] + sw3 / 2;
        aui_text(AF_SMALL, cx, BY + 8, 0xfa2346, dn[tm->tm_wday % 7], sw3 - 8, 1);
        snprintf(buf, sizeof(buf), "%d", tm->tm_mday);
        aui_text(AF_TITLE, cx, BY + (BH - aui_font_h(AF_TITLE)) / 2, tc, buf, sw3 - 8, 1);
        aui_text(AF_SMALLR, cx, BY + BH - 18, sc, mn[tm->tm_mon % 12], sw3 - 8, 1);
    }
    aui_topbar_text("Info");
    aui_bar_dark = false;
    aui_update();
}

/* ------------------------------------------------------------------ */
/* MoonPod: the night's dashboard                                      */
/* ------------------------------------------------------------------ */
static void chunky_moon(int cx, int cy, int r, int ph)
{
    /* drawn at half size and doubled, with today's shadow */
    static const int cosv[8] = { 100, 71, 0, -71, -100, -71, 0, 71 };
    int c = cosv[ph & 7];
    for (int j = -r; j < r; j++)
    {
        int yy = 2 * j + 1, w = 0;
        while ((w + 1) * (w + 1) + yy * yy <= 4 * r * r) w++;
        for (int i = -r; i < r; i++)
        {
            int xx = 2 * i + 1;
            if (xx * xx + yy * yy > 4 * r * r) continue;
            bool on = (ph <= 4) ? (xx * 100 > w * c) : (xx * 100 < -w * c);
            bool rim = xx * xx + yy * yy > 4 * (r - 1) * (r - 1);
            unsigned col = on ? MP_FG : (rim ? MP_DIM : 0x2c2550);
            aui_fill(cx + 2 * i, cy + 2 * j, 2, 2, col);
        }
    }
    static const signed char cr[][2] = { { -6, -5 }, { 3, 3 }, { -3, 7 }, { 6, -8 }, { -9, 3 } };
    for (unsigned k = 0; k < sizeof(cr) / 2; k++)
    {
        int i = cr[k][0], j = cr[k][1], xx = 2 * i + 1, yy = 2 * j + 1, w = 0;
        while ((w + 1) * (w + 1) + yy * yy <= 4 * r * r) w++;
        bool on = (ph <= 4) ? (xx * 100 > w * c) : (xx * 100 < -w * c);
        aui_fill(cx + 2 * i, cy + 2 * j, 4, 4, on ? 0xcfc6ae : 0x231d3d);
    }
}
static void mp_bar(int x, int y, int w, int pct, unsigned c)
{
    /* a thin line, filled up to pct */
    aui_fill(x, y + 2, w, 1, MP_DIM);
    int f = pct <= 0 ? 0 : w * MIN(pct, 100) / 100;
    if (f > 0) aui_fill(x, y + 1, f, 3, c);
}
static void draw_moon(const struct amedia *m)
{
    struct mp3entry *id3 = asher_track();
    int st = audio_status();
    bool playing = (st & AUDIO_STATUS_PLAY) && id3;
    char buf[96];
    int ph = moon_now(), bat = battery_level(), used = storage_pct_used();
    (void)m;

    aui_night_sky(0, AUI_H);
    aui_topbar();
    /* tonight's moon, big */
    chunky_moon(64, AUI_BAR + 58, 23, ph);
    aui_sparkle(18, AUI_BAR + 16, 3, MP_FG);
    aui_sparkle(112, AUI_BAR + 98, 2, MP_FG);
    /* the facts, each over a thin line */
    const int X = 130, W = AUI_W - X - 12;
    mp_bar(X, AUI_BAR + 30, W, bat, bat < 0 ? MP_FG : aui_batt_rgb(bat));
    mp_bar(X, AUI_BAR + 76, W, used, MP_FG);
    {
        int y = AUI_BAR + 122;
        aui_fill(X, y + 2, W, 1, MP_DIM);
        long p = playing ? (long)id3->elapsed : 0, q = playing && id3->length ? (long)id3->length : 1;
        int f = (int)((long long)W * MIN(p, q) / q);
        if (f > 0) aui_fill(X, y + 1, f, 3, MP_FG);
    }
    aui_mp_footer(MP_FOOT_Y, AUI_W - 52);
    aui_present();

    aui_text(AF_MED, 64, AUI_BAR + 112, MP_FG, moon_l1[ph], 120, 1);
    aui_text(AF_MED, 64, AUI_BAR + 130, MP_MID, moon_l2[ph], 120, 1);
    aui_text(AF_SMALLR, X, AUI_BAR + 8, MP_MID, "Battery", 80, 0);
    snprintf(buf, sizeof(buf), bat >= 0 ? "%d%%" : "--", bat);
    aui_text(AF_MED, X + W, AUI_BAR + 4, MP_FG, buf, 60, 2);
    batt_left(buf, sizeof(buf), false);
    aui_text(AF_SMALLR, X, AUI_BAR + 38, MP_FG, buf, W, 0);
    aui_text(AF_SMALLR, X, AUI_BAR + 54, MP_MID, "Storage", 80, 0);
    {
        char f1[16], t1[16];
        if (storage_str(f1, sizeof(f1), t1, sizeof(t1)))
        {
            snprintf(buf, sizeof(buf), "%s GB free", f1);
            aui_text(AF_SMALLR, X + W, AUI_BAR + 54, MP_FG, buf, 110, 2);
            snprintf(buf, sizeof(buf), "of %s GB", t1);
            aui_text(AF_SMALLR, X, AUI_BAR + 84, MP_MID, buf, W, 0);
        }
    }
    aui_text(AF_SMALLR, X, AUI_BAR + 100, MP_MID, "Song", 80, 0);
    if (playing)
    {
        char a[16], b[16];
        aui_fmt_time(a, sizeof(a), id3->elapsed);
        aui_fmt_time(b, sizeof(b), id3->length);
        snprintf(buf, sizeof(buf), "%s/%s", a, b);
        aui_text(AF_SMALLR, X + W, AUI_BAR + 100, MP_FG, buf, 100, 2);
    }
    aui_text(AF_SMALLR, X, AUI_BAR + 130, MP_MID,
             global_settings.playlist_shuffle ? (asher_shufmode == SHUF_PLAYLISTS ? "Shuffle playlists" : "Shuffle songs")
                                              : "Shuffle off", W, 0);
    aui_mp_footer_text();
    aui_topbar_text("Stats");
    aui_update();
}

static void draw(const struct amedia *m)
{
    int sty = aui_style();
    if (sty == STY_MODERN) { draw_modern(m); return; }
    if (sty == STY_ORIG || sty == STY_DARK) { draw_about(m, sty == STY_DARK); return; }
    if (sty == STY_MOON) { draw_moon(m); return; }
    struct mp3entry *id3 = asher_track();
    int st = audio_status();
    bool playing = (st & AUDIO_STATUS_PLAY) && id3;
    bool paused = st & AUDIO_STATUS_PAUSE;
    char buf[160], b2[16];
    struct tm *tm = get_time();
    int ph = asher_moon_phase(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                              tm->tm_hour, tm->tm_min);
    const char *wname = asher_wallpaper_name();

    asher_wp_prepare();         /* may show the loading screen first */

    if (!aui_sprite(SPR_STATS_BG, 0, 0))
        aui_vgrad(0, 0, AUI_W, AUI_H, 0xffd6f6, 0xa6baff);
    aui_topbar();

    /* album art */
    if (!aui_albumart(ART_X, ART_Y, 120))
    {
        aui_vgrad(ART_X, ART_Y, 120, 120, 0xfde6fb, 0xead6ff);
        aui_sprite_c(SPR_NOTE, ART_X + 60, ART_Y + 60);
    }
    /* live wallpaper + its name */
    const fb_data *wp = asher_wp_small_still();   /* still picture: saves battery */
    if (wp)
    {
        aui_blit(wp, ASHER_BOX_W, ASHER_BOX_H, WALL_X, WALL_Y);
        aui_shade(WALL_X, WALL_Y + ASHER_BOX_H - 15, ASHER_BOX_W, 15, 0, 110, 0x2a1f6e);
    }
    else
        aui_vgrad(WALL_X, WALL_Y, ASHER_BOX_W, ASHER_BOX_H, 0xfde6fb, 0xead6ff);
    /* moon */
    aui_sprite(SPR_MOON0 + ph, MOON_X + 5, MOON_Y + 17);
    /* progress */
    long pos = playing ? (m->seeking ? m->seek_pos : (long)id3->elapsed) : 0;
    bool vol = asher_media_show_vol(m);
    if (vol)
        aui_progress(INFO_X + 5, INFO_Y + 44, 128, 5, aui_volume_pct(), 100);
    else if (playing)
        aui_progress(INFO_X + 5, INFO_Y + 44, 128, 5, pos, id3->length);
    /* 2.5.2: play state and shuffle in the same style as the rest of the
     * window's text (deep colours with the light outline): easy to read */
    const char *state = !playing ? NULL : (paused ? "> currently paused" : "> currently playing");
    const char *shuf = !global_settings.playlist_shuffle ? "shuffle:off"
                       : asher_shufmode == SHUF_PLAYLISTS ? "shuf:playlists" : "shuffle:songs";
    aui_present();

    if (wp)
        aui_text(AF_RETRO_T, WALL_X + 5, WALL_Y + ASHER_BOX_H - 12, 0xfff2c8,
                 wname ? wname : "", ASHER_BOX_W - 10, 0);
    else
        aui_text(AF_RETRO_T, WALL_X + ASHER_BOX_W / 2, WALL_Y + 55, C_SUB, "no wallpaper", 150, 1);

    if (playing)
    {
        aui_text(AF_RETRO_T, INFO_X + 5, INFO_Y + 16, paused ? 0xa8440c : 0x0d6b3c, state, 130, 0);
        if (id3->bitrate)
        {
            snprintf(buf, sizeof(buf), "%d kbps", id3->bitrate);
            aui_text(AF_RETRO_T, INFO_X + 194, INFO_Y + 17, C_SUB, buf, 60, 2);
        }
        snprintf(buf, sizeof(buf), "%s - %s", track_title(id3),
                 (id3->artist && id3->artist[0]) ? id3->artist : "Unknown Artist");
        aui_marquee(AF_SMALL, INFO_X + 5, INFO_Y + 28, C_TEXT, buf, 188);
        if (vol)
            snprintf(buf, sizeof(buf), "vol %d%%", aui_volume_pct());
        else
        {
            aui_fmt_time(buf, sizeof(buf), pos);
            aui_fmt_time(b2, sizeof(b2), id3->length);
            strlcat(buf, "/", sizeof(buf));
            strlcat(buf, b2, sizeof(buf));
        }
        aui_text(AF_RETRO_T, INFO_X + 194, INFO_Y + 41, C_SUB, buf, 62, 2);
    }
    else
    {
        aui_text(AF_RETRO_T, INFO_X + 5, INFO_Y + 17, C_SUB, "> nothing playing", 180, 0);
        aui_text(AF_SMALL, INFO_X + 5, INFO_Y + 30, C_TEXT, "Pick something in Music", 188, 0);
    }
    /* shuffle state in the now_playing.txt title bar (centre button flips it) */
    aui_text(AF_RETRO_T, INFO_X + 166, INFO_Y + 1,
             global_settings.playlist_shuffle ? 0x0d6b3c : 0x5446c8, shuf, 76, 2);
    /* moon phase, then the free space under it (the date is in the top bar) */
    {
        char f1[16], t1[16];
        bool st = storage_str(f1, sizeof(f1), t1, sizeof(t1));
        /* 2.5.2: below the title bar (it used to touch it) */
        int ly = st ? MOON_Y + 14 : MOON_Y + 22;
        aui_text(AF_RETRO_T, MOON_X + 43, ly, C_TEXT, moon_l1[ph], 57, 0);
        aui_text(AF_RETRO_T, MOON_X + 43, ly + 9, C_TEXT, moon_l2[ph], 57, 0);
        if (st)
        {
            snprintf(buf, sizeof(buf), "%s GB", f1);
            aui_text(AF_RETRO_T, MOON_X + 43, ly + 18, C_PLAY, buf, 57, 0);
            snprintf(buf, sizeof(buf), "free of %s", t1);
            if (aui_text_w(AF_RETRO_T, buf) > 57) strcpy(buf, "free");
            aui_text(AF_RETRO_T, MOON_X + 43, ly + 27, C_SUB, buf, 57, 0);
        }
    }
    aui_topbar_text("Stats");
    aui_update();
}

void asher_stats_screen(void)
{
    struct amedia m = { 0 };
    long next_text = 0;
    aui_begin();
    /* the loader's first picture goes up straight away, before the last
     * song is looked up from the drive */
    if (aui_screen_on() && !(aui_quiet_until && TIME_BEFORE(current_tick, aui_quiet_until)))
        aui_loading(LDR_STATS, NULL, NULL, current_tick, true);
    asher_resume_paused();      /* show the paused song, not "nothing playing" */
    aui_intro(LDR_STATS);
    while (1)
    {
        bool on = aui_screen_on();
        if (aui_woke()) next_text = 0;
        if (on && TIME_AFTER(current_tick, next_text))
        {
            draw(&m);
            next_text = current_tick + (m.seeking ? HZ / 10 : asher_ticks_to_next_second());
        }
        long wait = next_text - current_tick;
        if (wait < 1) wait = 1;
        /* same buttons as Now Playing: wheel = volume, << >> = skip (hold
         * to seek), play = play/pause, centre = shuffle, menu = back */
        int action = get_action(CONTEXT_WPS, !on ? 2 * HZ : (m.seeking ? HZ / 10 : wait));
        if (asher_media(&m, action)) { next_text = 0; continue; }
        if (action == ACTION_WPS_MENU)
            break;
        if (action == ACTION_WPS_QUICKSCREEN)     /* hold Menu: shuffle / repeat / queue */
        {
            if (asher_shuffle_menu())
                asher_queue_screen();
            next_text = 0;
            continue;
        }
        if (action == ACTION_WPS_BROWSE)
        {
            asher_shuffle_set(!global_settings.playlist_shuffle);
            next_text = 0;
            continue;
        }
        if (action == ACTION_NONE)
        {
            if (m.vol_until && !asher_media_show_vol(&m)) { m.vol_until = 0; next_text = 0; }
            continue;
        }
        if (action == ACTION_WPS_STOP)
            continue;           /* holding play: leave it for power off */
        if (default_event_handler(action) == SYS_USB_CONNECTED)
            break;
    }
    aui_end();
}
