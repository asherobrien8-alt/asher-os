/* Asher OS Now Playing (2.9: one car-screen layout for every look): album
 * art, song, artist, album, controls, time, and lyrics / shuffle / repeat /
 * queue buttons. The background is the album art blown up
 * and blurred (or a soft colour blend when a song has no art). */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "config.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "audio.h"
#include "misc.h"
#include "metadata.h"
#include "settings.h"
#include "timefuncs.h"
#include "root_menu.h"
#include "gui/wps.h"
#include "playlist.h"
#include "asher_ui.h"
#include "asher_prefs.h"
#include "asher_music.h"
#include "asher_media.h"
#include "asher_quick.h"
#include "asher_lyrics.h"

#define ART 120
#define ART_X 20
#define ART_Y (AUI_BAR + 16)
#define COL_X (ART_X + ART + 14)
#define COL_W (AUI_W - COL_X - 18)

/* ------------------------------------------------------------------ */
/* blurred background                                                  */
/* ------------------------------------------------------------------ */
#define SW 40                      /* worked on small, then smoothly scaled up */
#define SH 30
static fb_data np_bg[LCD_WIDTH * LCD_HEIGHT];
static char np_key[MAX_PATH];      /* song the background was made for */
static bool np_key_art;            /* ... and whether it had art */
static int np_key_kind = -1;       /* 0 Retro glass, 1 Modern (no panel, darker) */
static long np_since;              /* when that song first showed */

static int sm[SH][SW][3];

static void blur_small(int passes)
{
    static int tmp[SH][SW][3];
    for (int p = 0; p < passes; p++)
    {
        for (int y = 0; y < SH; y++)          /* horizontal, radius 3 */
            for (int x = 0; x < SW; x++)
                for (int c = 0; c < 3; c++)
                {
                    int sum = 0;
                    for (int k = -3; k <= 3; k++)
                        sum += sm[y][MIN(SW - 1, MAX(0, x + k))][c];
                    tmp[y][x][c] = sum / 7;
                }
        for (int y = 0; y < SH; y++)          /* vertical */
            for (int x = 0; x < SW; x++)
                for (int c = 0; c < 3; c++)
                {
                    int sum = 0;
                    for (int k = -3; k <= 3; k++)
                        sum += tmp[MIN(SH - 1, MAX(0, y + k))][x][c];
                    sm[y][x][c] = sum / 7;
                }
    }
}

/* scale the small picture up to the screen, smoothly, with a light
 * dither so the colour steps don't show */
static void upscale(int keep256)
{
    static const signed char dith[4][4] = {
        { -6, 2, -4, 4 }, { 6, -2, 4, -4 }, { -3, 5, -5, 3 }, { 5, -3, 3, -5 } };
    for (int y = 0; y < LCD_HEIGHT; y++)
    {
        int fy = y * (SH - 1) * 256 / (LCD_HEIGHT - 1);
        int y0 = fy >> 8, y1 = MIN(SH - 1, y0 + 1), wy = fy & 255;
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            int fx = x * (SW - 1) * 256 / (LCD_WIDTH - 1);
            int x0 = fx >> 8, x1 = MIN(SW - 1, x0 + 1), wx = fx & 255;
            int c3[3];
            for (int c = 0; c < 3; c++)
            {
                int a = sm[y0][x0][c] * (256 - wx) + sm[y0][x1][c] * wx;
                int b = sm[y1][x0][c] * (256 - wx) + sm[y1][x1][c] * wx;
                int v = ((a >> 8) * (256 - wy) + (b >> 8) * wy) >> 8;
                v = v * keep256 / 256 + dith[y & 3][x & 3];
                c3[c] = MIN(255, MAX(0, v));
            }
            np_bg[y * LCD_WIDTH + x] = LCD_RGBPACK(c3[0], c3[1], c3[2]);
        }
    }
}

static int np_keep = 170;
static void bg_from_art(const fb_data *src, int w, int h)
{
    /* centre crop to the screen's shape, averaged down to SW x SH */
    int cw = w, ch = w * 3 / 4;
    if (ch > h) { ch = h; cw = h * 4 / 3; }
    int ox = (w - cw) / 2, oy = (h - ch) / 2;
    for (int y = 0; y < SH; y++)
        for (int x = 0; x < SW; x++)
        {
            int xa = ox + x * cw / SW, xb = MAX(xa + 1, ox + (x + 1) * cw / SW);
            int ya = oy + y * ch / SH, yb = MAX(ya + 1, oy + (y + 1) * ch / SH);
            int r = 0, g = 0, b = 0, n = 0;
            for (int yy = ya; yy < yb && yy < h; yy++)
                for (int xx = xa; xx < xb && xx < w; xx++)
                {
                    unsigned v = src[yy * w + xx];
                    r += ((v >> 11) & 31) * 255 / 31;
                    g += ((v >> 5) & 63) * 255 / 63;
                    b += (v & 31) * 255 / 31;
                    n++;
                }
            if (!n) n = 1;
            sm[y][x][0] = r / n; sm[y][x][1] = g / n; sm[y][x][2] = b / n;
        }
    blur_small(3);
    upscale(np_keep);              /* a bit darker so the text stands out */
}

static void bg_no_art(void)
{
    /* pink, blue, red, purple and orange, melted together */
    static const int blob[5][5] = {    /* x, y, r, g, b */
        { 6, 5, 255, 105, 180 }, { 34, 4, 70, 120, 255 }, { 5, 26, 240, 60, 80 },
        { 21, 15, 150, 70, 230 }, { 35, 26, 255, 150, 50 } };
    for (int y = 0; y < SH; y++)
        for (int x = 0; x < SW; x++)
        {
            long wsum = 0, c[3] = { 0, 0, 0 };
            for (int i = 0; i < 5; i++)
            {
                int dx = x - blob[i][0], dy = y - blob[i][1];
                long d = 1 + (dx * dx + dy * dy) / 6;
                long wgt = 1000000 / (d * d);
                wsum += wgt;
                for (int k = 0; k < 3; k++) c[k] += wgt * blob[i][2 + k];
            }
            for (int k = 0; k < 3; k++) sm[y][x][k] = (int)(c[k] / wsum);
        }
    blur_small(2);
    upscale(190);
}

/* returns true when the background was (re)made */
static bool np_background(struct mp3entry *id3, int kind)
{
    const fb_data *art; int w, h;
    bool has = aui_albumart_bitmap(&art, &w, &h);
    const char *key = id3 ? id3->path : "";
    bool same = !strcmp(key, np_key);
    if (kind != np_key_kind) { np_key[0] = '\0'; np_key_kind = kind; same = false; }
    np_keep = kind == 1 ? 120 : 170;
    if (!same) np_since = current_tick;
    if (same && has == np_key_art) return false;
    if (same && !has) return false;        /* art went away: keep what we have */
    strmemccpy(np_key, key, sizeof(np_key));
    np_key_art = has;
    if (has) bg_from_art(art, w, h);
    else     bg_no_art();
    if (kind == 1) return true;
    /* bake the dark glass panel in once, not on every redraw (battery) */
    memcpy(aui_fb, np_bg, sizeof(np_bg));
    aui_shade(8, AUI_BAR + 6, AUI_W - 16, AUI_H - AUI_BAR - 12, 14, 200, 0x05060f);
    memcpy(np_bg, aui_fb, sizeof(np_bg));
    return true;
}

/* ------------------------------------------------------------------ */
static const char *track_title(struct mp3entry *id3)
{
    return aui_song_title(id3);
}


/* ------------------------------------------------------------------ */
/* what every look needs to know                                       */
/* ------------------------------------------------------------------ */
struct npi {
    struct mp3entry *id3;
    bool playing, paused, vol;
    long pos, len;
};
static void np_info(const struct amedia *m, struct npi *n)
{
    n->id3 = asher_track();
    int st = audio_status();
    n->playing = (st & AUDIO_STATUS_PLAY) && n->id3;
    n->paused = st & AUDIO_STATUS_PAUSE;
    n->vol = asher_media_show_vol(m);
    n->pos = n->playing ? (m->seeking ? m->seek_pos : (long)n->id3->elapsed) : 0;
    n->len = n->playing ? (long)n->id3->length : 0;
    if (n->pos > n->len && n->len > 0) n->pos = n->len;
}
static const char *np_artist(struct mp3entry *id3)
{
    return (id3->artist && id3->artist[0]) ? id3->artist
         : (id3->albumartist && id3->albumartist[0]) ? id3->albumartist : "Unknown Artist";
}
static const char *np_album(struct mp3entry *id3)
{
    return (id3->album && id3->album[0]) ? id3->album : "";
}
static void remaining(char *buf, size_t n, long pos, long len)
{
    char t[16];
    aui_fmt_time(t, sizeof(t), len - pos);
    snprintf(buf, n, "-%s", t);
}

/* ------------------------------------------------------------------ */
/* 2.9: one layout for every look, after the car-screen Now Playing:    */
/* words top left, cover top right, big controls under the words, the  */
/* time line across, and a row of small buttons (lyrics, shuffle,       */
/* repeat, queue) that light up when they're on. Colours follow the look */
/* ------------------------------------------------------------------ */
enum { BK_ART, BK_LIGHT, BK_DARK, BK_MOON };
struct cpal { int bk; unsigned tx, sub, dim, track, fill, ic, pill, pill_ic; };

static void cp_pal(int sty, struct cpal *p)
{
    switch (sty)
    {
        case STY_ORIG:
            *p = (struct cpal){ BK_LIGHT, 0x000000, 0x3a3d44, 0x6b6f78, 0xc9cdd5, 0x1b67d4,
                                0x3a3d44, 0x1b67d4, 0xffffff };
            break;
        case STY_DARK:
            *p = (struct cpal){ BK_DARK, 0xffffff, 0xc2c5cc, 0x8e929b, 0x3a3d44, 0xffffff,
                                0xc2c5cc, 0x6ab4ff, 0x000000 };
            break;
        case STY_MOON:
            *p = (struct cpal){ BK_MOON, MP_FG, MP_MID, MP_MID, MP_DIM, MP_FG,
                                MP_FG, MP_FG, MP_BG };
            break;
        default:                       /* Retro and Modern: the cover's colours */
            *p = (struct cpal){ BK_ART, 0xffffff, 0xd9d9de, 0xa9a9b2, 0, 0xffffff,
                                0xffffff, 0xeeeef2, 0x26262a };
            break;
    }
}

static void cp_skip(int cx, int cy, int dir, unsigned c)
{
    /* two triangles pointing the same way */
    int s = 9;
    for (int k = 0; k < 2; k++)
    {
        int bx = cx + dir * (k * 2 * s - s) - dir * 2;
        aui_aa_tri(bx * 16, (cy - s) * 16, bx * 16, (cy + s) * 16, (bx + dir * 2 * s) * 16 - dir * 8, cy * 16, c);
    }
}

/* small buttons: drawn about cx, cy in a 20 x 14 box */
static void ic_shuffle(int cx, int cy, unsigned c)
{
    int x = cx - 9, y = cy - 6;
    aui_aa_line16(x * 16, y * 16, (x + 14) * 16, (y + 12) * 16, 26, c);
    aui_aa_line16(x * 16, (y + 12) * 16, (x + 14) * 16, y * 16, 26, c);
    aui_aa_tri((x + 13) * 16, (y - 3) * 16, (x + 19) * 16, y * 16, (x + 13) * 16, (y + 3) * 16, c);
    aui_aa_tri((x + 13) * 16, (y + 9) * 16, (x + 19) * 16, (y + 12) * 16, (x + 13) * 16, (y + 15) * 16, c);
}
static void ic_repeat(int cx, int cy, unsigned c, bool one)
{
    int x0 = cx - 9, x1 = cx + 9, y0 = cy - 5, y1 = cy + 5;
    aui_aa_line16((x0 + 3) * 16, y0 * 16, (x1 - 4) * 16, y0 * 16, 26, c);       /* top, to the arrow */
    aui_aa_line16(x1 * 16, (y0 + 3) * 16, x1 * 16, (y1 - 3) * 16, 26, c);
    aui_aa_line16((x1 - 3) * 16, y1 * 16, (x0 + 4) * 16, y1 * 16, 26, c);       /* bottom, to the arrow */
    aui_aa_line16(x0 * 16, (y1 - 3) * 16, x0 * 16, (y0 + 3) * 16, 26, c);
    aui_aa_line16(x0 * 16, (y0 + 3) * 16, (x0 + 3) * 16, y0 * 16, 26, c);       /* round-ish corners */
    aui_aa_line16((x1 - 1) * 16, y0 * 16 + 8, x1 * 16, (y0 + 3) * 16, 26, c);
    aui_aa_line16(x1 * 16, (y1 - 3) * 16, (x1 - 3) * 16, y1 * 16, 26, c);
    aui_aa_line16(x0 * 16, (y1 - 3) * 16, (x0 + 1) * 16, y1 * 16 - 8, 26, c);
    aui_aa_tri((x1 - 5) * 16, (y0 - 4) * 16, (x1 + 1) * 16, y0 * 16, (x1 - 5) * 16, (y0 + 4) * 16, c);
    aui_aa_tri((x0 + 5) * 16, (y1 - 4) * 16, (x0 - 1) * 16, y1 * 16, (x0 + 5) * 16, (y1 + 4) * 16, c);
    if (one) aui_fill(cx - 1, cy - 3, 2, 7, c);
}
static void ic_lyrics(int cx, int cy, unsigned c)
{
    /* a speech bubble with a quote mark in it */
    int x0 = cx - 9, x1 = cx + 9, y0 = cy - 7, y1 = cy + 4;
    aui_aa_line16((x0 + 2) * 16, y0 * 16, (x1 - 2) * 16, y0 * 16, 24, c);
    aui_aa_line16(x1 * 16, (y0 + 2) * 16, x1 * 16, (y1 - 2) * 16, 24, c);
    aui_aa_line16((x1 - 2) * 16, y1 * 16, (x0 + 7) * 16, y1 * 16, 24, c);
    aui_aa_line16(x0 * 16, (y1 - 2) * 16, x0 * 16, (y0 + 2) * 16, 24, c);
    aui_aa_line16(x0 * 16, (y0 + 2) * 16, (x0 + 2) * 16, y0 * 16, 24, c);
    aui_aa_line16((x1 - 2) * 16, y0 * 16, x1 * 16, (y0 + 2) * 16, 24, c);
    aui_aa_line16(x1 * 16, (y1 - 2) * 16, (x1 - 2) * 16, y1 * 16, 24, c);
    aui_aa_line16(x0 * 16, (y1 - 2) * 16, (x0 + 3) * 16, y1 * 16, 24, c);
    aui_aa_tri((x0 + 3) * 16, y1 * 16, (x0 + 8) * 16, y1 * 16, (x0 + 2) * 16, (y1 + 5) * 16, c);
    aui_fill(cx - 4, cy - 3, 3, 3, c);  aui_fill(cx - 3, cy, 1, 2, c);
    aui_fill(cx + 1, cy - 3, 3, 3, c);  aui_fill(cx + 2, cy, 1, 2, c);
}
static void ic_queue(int cx, int cy, unsigned c)
{
    for (int k = -1; k <= 1; k++)
    {
        aui_fill(cx - 9, cy + k * 5 - 1, 3, 3, c);
        aui_round(cx - 4, cy + k * 5 - 1, 13, 3, 1, c, c);
    }
}

/* one small button, with a lit pill behind it when it's on */
static void cp_button(int which, int cx, int cy, bool on, bool dim, const struct cpal *p)
{
    unsigned c = on ? p->pill_ic : p->ic;
    if (on)
    {
        aui_round(cx - 18, cy - 11, 36, 22, 11, p->pill, p->pill);
    }
    else if (dim)
        c = p->dim;
    switch (which)
    {
        case 0: ic_lyrics(cx, cy, c); break;
        case 1: ic_shuffle(cx, cy, c); break;
        case 2: ic_repeat(cx, cy, c, global_settings.repeat_mode == REPEAT_ONE); break;
        default: ic_queue(cx, cy, c); break;
    }
}

/* centred when it fits, sliding when it doesn't */
static void cp_line(int font, int cx, int y, unsigned c, const char *s, int w)
{
    if (!s || !s[0]) return;
    if (aui_text_w(font, s) <= w) aui_text(font, cx, y, c, s, w, 1);
    else aui_marquee(font, cx - w / 2, y, c, s, w);
}

static void draw(const struct amedia *m, bool show_shuf)
{
    struct npi n;
    np_info(m, &n);
    int sty = aui_style();
    struct cpal p;
    cp_pal(sty, &p);
    const int AS = 112, AX = AUI_W - 16 - AS, AY = AUI_BAR + 8;
    const int CX = 14, CW = AX - CX - 10, CC = CX + CW / 2;
    const int TY = 128, PY = 176, IY = 210;
    char buf[48];

    /* background */
    switch (p.bk)
    {
        case BK_ART:
            np_background(n.playing ? n.id3 : NULL, 1);
            memcpy(aui_fb, np_bg, sizeof(np_bg));
            aui_bar_dark = true;
            break;
        case BK_LIGHT: aui_vgrad(0, 0, AUI_W, AUI_H, 0xffffff, 0xe6e8ec); break;
        case BK_DARK:  aui_vgrad(0, 0, AUI_W, AUI_H, 0x1a1b1f, 0x000000); break;
        default:       aui_night_sky(0, AUI_H); break;
    }
    aui_topbar();

    /* the cover */
    if (p.bk == BK_MOON)
    {
        aui_fill(AX - 2, AY - 2, AS + 4, AS + 4, MP_FG);
        aui_fill(AX - 1, AY - 1, AS + 2, AS + 2, MP_BG);
        if (!aui_albumart_scaled(AX, AY, AS))
        {
            aui_fill(AX, AY, AS, AS, 0x2c2550);
            aui_moon_disc(AX + AS / 2 - 22, AY + AS / 2 - 22, 44, MP_FG, MP_DIM);
        }
    }
    else
    {
        if (p.bk != BK_LIGHT) aui_shade(AX - 2, AY + 2, AS + 4, AS + 4, 12, 150, 0x000000);
        else aui_shade(AX - 1, AY + 1, AS + 2, AS + 2, 10, 210, 0x000000);
        if (!aui_albumart_scaled(AX, AY, AS))
        {
            aui_round(AX, AY, AS, AS, 10, p.bk == BK_LIGHT ? 0xf1f2f5 : 0x3a3a3c,
                      p.bk == BK_LIGHT ? 0xc9cdd5 : 0x1c1c1e);
            aui_sprite_c(SPR_NOTE, AX + AS / 2, AY + AS / 2);
        }
        else if (p.bk == BK_ART)
            aui_corners(AX, AY, AS, AS, 10, np_bg, 0);
        else
        {
            /* the gradient's colour around the cover's corners */
            unsigned t = p.bk == BK_LIGHT ? 0xfbfbfc : 0x16171a;
            aui_corners(AX, AY, AS, AS, 10, NULL, t);
        }
    }

    /* big controls */
    unsigned tc = p.tx;
    cp_skip(CC - 52, TY, -1, tc);
    cp_skip(CC + 52, TY, 1, tc);
    if (n.playing && !n.paused)
    {
        aui_round(CC - 9, TY - 12, 7, 24, 2, tc, tc);
        aui_round(CC + 3, TY - 12, 7, 24, 2, tc, tc);
    }
    else
        aui_aa_tri((CC - 8) * 16, (TY - 13) * 16, (CC - 8) * 16, (TY + 13) * 16,
                   (CC + 14) * 16, TY * 16, tc);

    /* the time line, with times at both ends */
    int bx = 54, bw = AUI_W - 2 * bx;
    long pp = n.vol ? aui_volume_pct() : n.pos, qq = n.vol ? 100 : (n.len > 0 ? n.len : 1);
    int f = (int)((long long)bw * MIN(pp, qq) / qq);
    int bh = m->seeking ? 6 : 4;
    if (p.bk == BK_ART) aui_shade(bx, PY - bh / 2, bw, bh, 2, 165, 0xffffff);
    else aui_round(bx, PY - bh / 2, bw, bh, 2, p.track, p.track);
    if (f > 0) aui_round(bx, PY - bh / 2, MAX(f, bh), bh, 2, p.fill, p.fill);
    int kr = m->seeking ? 7 : 5;
    if (n.playing || n.vol) aui_round(bx + f - kr, PY - kr, 2 * kr, 2 * kr, kr, p.fill, p.fill);

    /* small buttons */
    bool has_ly = n.playing && asher_lyrics_available(n.id3->path);
    cp_button(0, AUI_W / 2 - 81, IY, false, !has_ly, &p);
    cp_button(1, AUI_W / 2 - 27, IY, global_settings.playlist_shuffle, false, &p);
    cp_button(2, AUI_W / 2 + 27, IY, global_settings.repeat_mode == REPEAT_ALL
              || global_settings.repeat_mode == REPEAT_ONE || global_settings.repeat_mode == REPEAT_SHUFFLE,
              false, &p);
    cp_button(3, AUI_W / 2 + 81, IY, false, false, &p);
    aui_present();

    /* words */
    int y = AY + 4;
    if (n.playing)
    {
        cp_line(AF_BIG, CC, y, p.tx, track_title(n.id3), CW);
        y += aui_font_h(AF_BIG) + 3;
        cp_line(AF_MED, CC, y, p.sub, np_artist(n.id3), CW);
        y += aui_font_h(AF_MED) + 2;
        if (show_shuf)
            aui_text(AF_SMALL, CC, y, p.tx,
                     global_settings.playlist_shuffle ? "Shuffle On" : "Shuffle Off", CW, 1);
        else
            cp_line(AF_SMALLR, CC, y, p.dim, np_album(n.id3), CW);
    }
    else
    {
        aui_text(AF_BIG, CC, y, p.tx, "Not Playing", CW, 1);
        aui_text(AF_SMALLR, CC, y + aui_font_h(AF_BIG) + 4, p.dim, "Pick something in Music", CW, 1);
    }
    int ty = PY - aui_font_h(AF_SMALLR) / 2 - 1;
    if (n.vol)
    {
        aui_text(AF_SMALLR, bx - 8, ty, p.sub, "Vol", 50, 2);
        snprintf(buf, sizeof(buf), "%d%%", aui_volume_pct());
        aui_text(AF_SMALLR, bx + bw + 8, ty, p.sub, buf, 50, 0);
    }
    else
    {
        aui_fmt_time(buf, sizeof(buf), n.pos);
        aui_text(AF_SMALLR, bx - 8, ty, p.sub, buf, 50, 2);
        remaining(buf, sizeof(buf), n.pos, n.len);
        aui_text(AF_SMALLR, bx + bw + 8, ty, p.sub, n.playing ? buf : "-0:00", 50, 0);
    }
    aui_topbar_text("Now Playing");
    aui_bar_dark = false;
    aui_update();
}

/* nothing playing (e.g. after a reboot): load the last song but keep it
 * paused, so Now Playing and Stats can show what's queued up */
void asher_resume_paused(void)
{
    if (audio_status() || global_status.resume_index == -1)
        return;
    if (playlist_resume() != -1)
    {
        playlist_resume_track(global_status.resume_index,
            global_status.resume_crc32,
            global_status.resume_elapsed,
            global_status.resume_offset);
        audio_pause();
        get_wps_state()->paused = true;
        /* give playback a moment to read the track's info and art */
        for (int i = 0; i < 20 && !audio_current_track(); i++)
            sleep(HZ / 20);
    }
}

int asher_nowplaying(void)
{
    struct amedia m = { 0 };
    bool was_playing = false;
    long shuf_until = 0, next_text = 0;

    asher_wheel_zone(WZ_MUSIC);
    aui_begin();
    if (asher_np_skip_intro) asher_np_skip_intro = false;   /* the record player just played */
    else aui_intro(LDR_NP);
    while (1)
    {
        int st = audio_status();
        bool on = aui_screen_on();
        if (aui_woke()) next_text = 0;
        bool show_shuf = TIME_BEFORE(current_tick, shuf_until);

        if (st & AUDIO_STATUS_PLAY) was_playing = true;
        else if (was_playing) break;           /* playlist finished */

        if (on && TIME_AFTER(current_tick, next_text))
        {
            draw(&m, show_shuf);
            /* a new song's art can arrive a moment late: look again soon */
            bool waiting_art = !np_key_art && TIME_BEFORE(current_tick, np_since + 4 * HZ);
            /* redraw exactly when the song's time steps to the next second */
            next_text = current_tick + (m.seeking ? HZ / 10
                        : (waiting_art ? MIN(HZ / 4, asher_ticks_to_next_second())
                                       : asher_ticks_to_next_second()));
        }
        long wait = next_text - current_tick;
        if (wait < 1) wait = 1;
        int a = get_action(CONTEXT_WPS, !on ? 2 * HZ : (m.seeking ? HZ / 10 : wait));
        if (asher_media(&m, a))
        {
            if (m.vol_until) shuf_until = 0;
            next_text = 0;
            continue;
        }
        switch (a)
        {
            case ACTION_WPS_STOP:              /* hold Play: the queue */
            {
                action_wait_for_release();
                int r = asher_queue_screen();
                if (r > 0) { aui_end(); return r; }
                next_text = 0;
                break;
            }
            case ACTION_WPS_BROWSE:            /* centre button: shuffle on/off */
                asher_shuffle_set(!global_settings.playlist_shuffle);
                shuf_until = current_tick + HZ * 3 / 2;
                m.vol_until = 0;
                next_text = 0;
                break;
            case ACTION_WPS_CONTEXT:           /* hold Select: lyrics */
            {
                action_wait_for_release();
                int r = asher_lyrics_screen();
                if (r > 0) { aui_end(); return r; }
                next_text = 0;
                break;
            }
            case ACTION_WPS_QUICKSCREEN:          /* hold Menu: shuffle / repeat / queue */
                if (asher_shuffle_menu())
                {
                    int r = asher_queue_screen();
                    if (r > 0) { aui_end(); return r; }
                }
                next_text = 0;
                break;
            case ACTION_WPS_MENU:
                aui_end();
                return GO_TO_PREVIOUS;
            case ACTION_NONE:
                if (m.vol_until && !asher_media_show_vol(&m)) { m.vol_until = 0; next_text = 0; }
                if (shuf_until && !show_shuf) { shuf_until = 0; next_text = 0; }
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED)
                    { aui_end(); return GO_TO_ROOT; }
                break;
        }
    }
    aui_end();
    return GO_TO_PREVIOUS;
}
