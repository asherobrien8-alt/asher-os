/* Asher OS shared drawing layer. See asher_ui.h. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include "config.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "lcd.h"
#include "font.h"
#include "backlight.h"
#include "powermgmt.h"
#include "power.h"
#include "sound.h"
#include "settings.h"
#include "timefuncs.h"
#include "audio.h"
#include "playback.h"
#include "playlist.h"
#include "buffering.h"
#include "gui/viewport.h"
#include "core_alloc.h"
#include "asher_mem.h"
#include "action.h"
#include "button.h"
#include "asher_ui.h"
#include "asher_font3d.h"
#include "asher_boot.h"
#include "asher_theme.h"
#include "asher_wallpaper.h"
#include "moonphase.h"
#include "asher_alert.h"
#include "asher_prefs.h"
#include "metadata.h"
#include "pcm.h"
#include "pcm_mixer.h"
#include "thread.h"
/* 2.6.1 loading keeper (see below) */
static volatile bool ldr_live, ldr_in_draw;
static void loader_check(void);
static void keeper_start(void);

#if LCD_PIXELFORMAT != RGB565
#error "Asher OS UI expects an RGB565 screen"
#endif

#define UI_DIR "/.rockbox/asher/ui/"
#undef FONT_DIR
#define FONT_DIR "/.rockbox/fonts/"

fb_data aui_fb[LCD_WIDTH * LCD_HEIGHT];

/* ------------------------------------------------------------------ */
/* themes                                                              */
/* ------------------------------------------------------------------ */
static const struct aui_theme themes[5] = {
    /* Bubbles */
    { false, true,  0x141633, 0x06070e, 0xffffff, 0xaab2d8, 0xb79cff,
      0x7b5cff, 0x2f8cff, 0xffffff, 0x1b1e3a, 0x3a3f66, false },
    /* Classic */
    { true,  false, 0xffffff, 0xffffff, 0x000000, 0x5d6372, 0x1a62c8,
      0x5aa6f4, 0x1860c9, 0xffffff, 0xf2f3f6, 0xd4d7de, false },
    /* Dark */
    { false, true,  0x16171d, 0x0a0a0d, 0xf2f2f5, 0x9a9fb0, 0x6fb1ff,
      0x4c9bf0, 0x1760c8, 0xffffff, 0x1c1d24, 0x3a3c46, false },
    /* Modern */
    { true,  false, 0xf2f2f7, 0xf2f2f7, 0x1c1c1e, 0x8e8e93, 0x007aff,
      0x0a84ff, 0x007aff, 0xffffff, 0xffffff, 0xe3e3e8, true },
    /* MoonPod: night-sky purple and bone white */
    { false, true,  MP_BG, MP_BG, MP_FG, MP_MID, MP_FG,
      MP_FG, MP_FG, MP_BG, 0x2c2550, MP_DIM, false },
};

const struct aui_theme *aui_theme(void)
{
    int i = asher_layout;
    if (i < 0 || i > 4) i = 0;
    return &themes[i];
}

/* ------------------------------------------------------------------ */
/* colour helpers (RGB565)                                             */
/* ------------------------------------------------------------------ */
static inline fb_data px(unsigned rgb)
{
    return (fb_data)((((rgb >> 16) & 0xf8) << 8) | (((rgb >> 8) & 0xfc) << 3)
                     | ((rgb & 0xff) >> 3));
}
static inline fb_data blend(fb_data d, fb_data s, unsigned a)   /* a 0..256 */
{
    unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
    unsigned sr = s >> 11, sg = (s >> 5) & 63, sb = s & 31;
    unsigned ia = 256 - a;
    return (fb_data)((((sr * a + dr * ia) >> 8) << 11) |
                     (((sg * a + dg * ia) >> 8) << 5) | ((sb * a + db * ia) >> 8));
}
static inline unsigned lerp_rgb(unsigned a, unsigned b, int t, int n)
{
    if (n <= 0) return a;
    int r = ((a >> 16) & 255) + ((((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t) / n);
    int g = ((a >> 8) & 255) + ((((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t) / n);
    int bl = (a & 255) + ((((int)(b & 255) - (int)(a & 255)) * t) / n);
    return (unsigned)((r << 16) | (g << 8) | bl);
}
static int isqrt_i(int v)
{
    /* bit-by-bit integer square root (fast for big numbers too) */
    unsigned r = 0, b = 1u << 30, n = v < 0 ? 0 : (unsigned)v;
    while (b > n) b >>= 2;
    while (b)
    {
        if (n >= r + b) { n -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return (int)r;
}

/* ---- smooth (anti-aliased) shapes, 2.7 ---- */
void aui_aa_px(int x, int y, int cov, unsigned rgb)
{
    if (cov <= 0 || x < 0 || y < 0 || x >= AUI_W || y >= AUI_H) return;
    fb_data *p = &aui_fb[y * AUI_W + x];
    *p = cov >= 256 ? px(rgb) : blend(*p, px(rgb), cov);
}

/* angle of (dx, dy) clockwise from straight up, 0..3599 (tenths of a degree) */
static int ang10(int dx, int dy)
{
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (!ax && !ay) return 0;
    /* atan(min/max) in tenths of a degree, a good small approximation */
    int mn = ax < ay ? ax : ay, mx = ax < ay ? ay : ax;
    long z = (long)mn * 1024 / mx;                         /* 0..1024 */
    long a = (z * 450 + (z * (1024 - z) / 1024) * 156) / 1024;   /* ~0..450 */
    if (ay > ax) a = 900 - a;                              /* angle from the x axis */
    /* a = angle from +x towards +y (0..900) for the first quadrant */
    int deg;
    if (dx >= 0 && dy < 0)       deg = 900 - (int)a;      /* up-right */
    else if (dx >= 0)            deg = 900 + (int)a;      /* down-right */
    else if (dy >= 0)            deg = 2700 - (int)a;     /* down-left */
    else                         deg = 2700 + (int)a;     /* up-left */
    return (deg % 3600 + 3600) % 3600;
}

/* a ring (ro..ri) or disc (ri = 0) centred on the pixel corner (cx, cy);
 * only the part from 12 o'clock clockwise to 'upto' tenths of a degree
 * (3600 = all of it) */
void aui_aa_arc(int cx, int cy, int ro, int ri, int upto, unsigned rgb)
{
    long ro2 = (long)ro * 8 * ro * 8, ri2 = (long)ri * 8 * ri * 8;
    for (int y = cy - ro - 1; y <= cy + ro; y++)
        for (int x = cx - ro - 1; x <= cx + ro; x++)
        {
            int cov = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                {
                    int sx = 8 * (x - cx) + 2 * i + 1, sy = 8 * (y - cy) + 2 * j + 1;
                    long d = (long)sx * sx + (long)sy * sy;
                    if (d > ro2 || d < ri2) continue;
                    if (upto < 3600 && ang10(sx, sy) >= upto) continue;
                    cov++;
                }
            if (cov) aui_aa_px(x, y, cov * 16, rgb);
        }
}

/* a filled triangle, corners in 1/16 pixel */
void aui_aa_tri(int x0, int y0, int x1, int y1, int x2, int y2, unsigned rgb)
{
    int minx = MIN(x0, MIN(x1, x2)) / 16 - 1, maxx = MAX(x0, MAX(x1, x2)) / 16 + 1;
    int miny = MIN(y0, MIN(y1, y2)) / 16 - 1, maxy = MAX(y0, MAX(y1, y2)) / 16 + 1;
    long area = (long)(x1 - x0) * (y2 - y0) - (long)(y1 - y0) * (x2 - x0);
    int sgn = area < 0 ? -1 : 1;
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++)
        {
            int cov = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                {
                    long px16 = x * 16 + 2 + 4 * i, py16 = y * 16 + 2 + 4 * j;
                    long e0 = ((long)(x1 - x0) * (py16 - y0) - (long)(y1 - y0) * (px16 - x0)) * sgn;
                    long e1 = ((long)(x2 - x1) * (py16 - y1) - (long)(y2 - y1) * (px16 - x1)) * sgn;
                    long e2 = ((long)(x0 - x2) * (py16 - y2) - (long)(y0 - y2) * (px16 - x2)) * sgn;
                    if (e0 >= 0 && e1 >= 0 && e2 >= 0) cov++;
                }
            if (cov) aui_aa_px(x, y, cov * 16, rgb);
        }
}

/* a mirror image of the rows just above y + h, fading out (Cover Flow) */
void aui_reflect(int x, int y, int w, int h, int rh, int strength)
{
    for (int j = 0; j < rh; j++)
    {
        int sy = y + h - 1 - j, dy = y + h + 1 + j;
        if (sy < 0 || dy >= AUI_H) break;
        int a = strength * (rh - j) / rh;
        for (int i = 0; i < w; i++)
        {
            int xx = x + i;
            if (xx < 0 || xx >= AUI_W) continue;
            fb_data *d = &aui_fb[dy * AUI_W + xx];
            *d = blend(*d, aui_fb[sy * AUI_W + xx], a);
        }
    }
}

/* round off a picture's corners, putting back what was behind it
 * ('under' is a whole-screen picture, or NULL to use a flat colour) */
void aui_corners(int x, int y, int w, int h, int r, const fb_data *under, unsigned rgb)
{
    for (int j = 0; j < r; j++)
        for (int i = 0; i < r; i++)
        {
            int dx = r - i, dy = r - j;           /* distance from the corner's centre */
            int d2 = (2 * dx - 1) * (2 * dx - 1) + (2 * dy - 1) * (2 * dy - 1);
            int R2 = 4 * r * r;
            if (d2 <= R2 - 4 * r) continue;           /* well inside */
            int cov = d2 >= R2 + 4 * r ? 256 : 128;    /* outside, or right on the edge */
            const int cx[4] = { x + i, x + w - 1 - i, x + i, x + w - 1 - i };
            const int cy[4] = { y + j, y + j, y + h - 1 - j, y + h - 1 - j };
            for (int k = 0; k < 4; k++)
            {
                if (cx[k] < 0 || cy[k] < 0 || cx[k] >= AUI_W || cy[k] >= AUI_H) continue;
                fb_data *d = &aui_fb[cy[k] * AUI_W + cx[k]];
                fb_data u = under ? under[cy[k] * AUI_W + cx[k]] : px(rgb);
                *d = cov >= 256 ? u : blend(*d, u, cov);
            }
        }
}

/* a thick line with round ends; coordinates in 1/16 pixel */
void aui_aa_line16(int x0, int y0, int x1, int y1, int w16, unsigned rgb)
{
    int minx = (MIN(x0, x1) - w16) / 16 - 1, maxx = (MAX(x0, x1) + w16) / 16 + 1;
    int miny = (MIN(y0, y1) - w16) / 16 - 1, maxy = (MAX(y0, y1) + w16) / 16 + 1;
    long vx = x1 - x0, vy = y1 - y0, vv = vx * vx + vy * vy;
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++)
        {
            long px16 = x * 16 + 8 - x0, py16 = y * 16 + 8 - y0;
            long t = vv ? (px16 * vx + py16 * vy) * 1024 / vv : 0;
            if (t < 0) t = 0;
            if (t > 1024) t = 1024;
            long ex = px16 - vx * t / 1024, ey = py16 - vy * t / 1024;
            int d = isqrt_i((int)(ex * ex + ey * ey));       /* 1/16 px */
            int cov = (w16 / 2 + 8 - d) * 16;                /* 1 px soft edge */
            if (cov > 256) cov = 256;
            if (cov > 0) aui_aa_px(x, y, cov, rgb);
        }
}

/* inset of a rounded corner on row dy (0 = top row) */
static int corner_inset(int dy, int h, int r)
{
    int d = -1;
    if (r <= 0) return 0;
    if (dy < r) d = r - dy;
    else if (dy >= h - r) d = dy - (h - r) + 1;
    if (d < 0) return 0;
    return r - isqrt_i(r * r - d * d);
}

/* ------------------------------------------------------------------ */
/* compose                                                             */
/* ------------------------------------------------------------------ */
void aui_fill(int x, int y, int w, int h, unsigned rgb)
{
    loader_check();
    aui_round(x, y, w, h, 0, rgb, rgb);
}

void aui_vgrad(int x, int y, int w, int h, unsigned top, unsigned bot)
{
    aui_round(x, y, w, h, 0, top, bot);
}

void aui_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot)
{
    for (int dy = 0; dy < h; dy++)
    {
        int yy = y + dy, in = corner_inset(dy, h, r);
        if (yy < 0 || yy >= AUI_H) continue;
        fb_data c = px(lerp_rgb(top, bot, dy, h > 1 ? h - 1 : 1));
        int x0 = x + in, x1 = x + w - in;
        if (x0 < 0) x0 = 0;
        if (x1 > AUI_W) x1 = AUI_W;
        fb_data *p = &aui_fb[yy * AUI_W];
        for (int xx = x0; xx < x1; xx++) p[xx] = c;
    }
}

void aui_shade(int x, int y, int w, int h, int r, int keep, unsigned tint)
{
    fb_data t = px(tint);
    for (int dy = 0; dy < h; dy++)
    {
        int yy = y + dy, in = corner_inset(dy, h, r);
        if (yy < 0 || yy >= AUI_H) continue;
        int x0 = x + in, x1 = x + w - in;
        if (x0 < 0) x0 = 0;
        if (x1 > AUI_W) x1 = AUI_W;
        fb_data *p = &aui_fb[yy * AUI_W];
        for (int xx = x0; xx < x1; xx++) p[xx] = blend(t, p[xx], keep);
    }
}

void aui_blit(const fb_data *src, int sw, int sh, int x, int y)
{
    loader_check();
    for (int j = 0; j < sh; j++)
    {
        int yy = y + j;
        if (yy < 0 || yy >= AUI_H) continue;
        int x0 = x < 0 ? -x : 0, x1 = (x + sw > AUI_W) ? AUI_W - x : sw;
        if (x1 > x0)
            memcpy(&aui_fb[yy * AUI_W + x + x0], &src[j * sw + x0],
                   (x1 - x0) * sizeof(fb_data));
    }
}

/* Modern home screen picture: a soft blend of blues, violet and pink */
const fb_data *aui_modern_wallpaper(void)
{
    static fb_data *buf;
    static int handle = -1;
    if (handle > 0) return core_get_data(handle);
    handle = asher_alloc(sizeof(fb_data) * AUI_W * AUI_H);
    if (handle <= 0) { handle = -1; return NULL; }
    buf = core_get_data_pinned(handle);
    static const int blob[5][5] = {          /* x, y (of 32x24), r, g, b */
        { 3, 2, 120, 180, 255 }, { 29, 3, 190, 140, 255 }, { 16, 12, 90, 110, 245 },
        { 4, 22, 255, 150, 200 }, { 28, 21, 110, 90, 220 } };
    static const signed char dith[4][4] = {
        { -3, 1, -2, 2 }, { 3, -1, 2, -2 }, { -2, 3, -3, 1 }, { 2, -2, 1, -3 } };
    for (int y = 0; y < AUI_H; y++)
        for (int x = 0; x < AUI_W; x++)
        {
            long wsum = 0, c[3] = { 0, 0, 0 };
            for (int i = 0; i < 5; i++)
            {
                long dx = x * 32 / AUI_W - blob[i][0], dy = y * 24 / AUI_H - blob[i][1];
                long fx = (x * 32 % AUI_W) * 10 / AUI_W, fy = (y * 24 % AUI_H) * 10 / AUI_H;
                long ddx = dx * 10 + fx, ddy = dy * 10 + fy;      /* tenths of a cell */
                long d = 100 + (ddx * ddx + ddy * ddy) / 40;
                long w = 100000000L / (d * d / 10 + 1);
                wsum += w;
                for (int k = 0; k < 3; k++) c[k] += w * blob[i][2 + k];
            }
            int v[3];
            for (int k = 0; k < 3; k++)
                v[k] = MIN(255, MAX(0, (int)(c[k] / wsum) + dith[y & 3][x & 3]));
            buf[y * AUI_W + x] = LCD_RGBPACK(v[0], v[1], v[2]);
        }
    core_unpin(handle);
    return core_get_data(handle);
}

void aui_background(bool allow_wallpaper)
{
    const struct aui_theme *t = aui_theme();
    if (allow_wallpaper && t->wallpaper) asher_wp_prepare();
    const fb_data *f = (allow_wallpaper && t->wallpaper) ? asher_wp_full() : NULL;
    if (f)
        memcpy(aui_fb, f, sizeof(aui_fb));
    else
        aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
}

/* ------------------------------------------------------------------ */
/* sprites                                                             */
/* ------------------------------------------------------------------ */
static const char *spr_file[SPR_COUNT] = {
    "music", "settings", "stats", "play",
    "music_s", "settings_s", "stats_s", "play_s",
    "lbl_music", "lbl_settings", "lbl_stats", "lbl_play",
    "bar_dark", "bar_light", "note", "stats_bg",
    "moon0", "moon1", "moon2", "moon3", "moon4", "moon5", "moon6", "moon7",
    "m_music", "m_settings", "m_stats", "m_play", "bar_modern",
    "m_music_s", "m_settings_s", "m_stats_s", "m_play_s",
    "m_np_rew", "m_np_prev", "m_np_pause", "m_np_play", "m_np_next", "m_np_ff",
    "m_npbg",
    "p_music", "p_settings", "p_stats", "p_play",
    "p_music_s", "p_settings_s", "p_stats_s", "p_play_s",
    "md_music", "md_settings", "md_stats", "md_play",
    "md_music_s", "md_settings_s", "md_stats_s", "md_play_s",
    "mp_logo", "mp_mascot",
};
struct spr { int w, h; unsigned char *rgb; unsigned char *a; };
static struct spr sprs[SPR_COUNT];
static unsigned char spool[1520 * 1024];
static size_t spool_used;

static bool load_sprite(int id)
{
    char path[MAX_PATH];
    unsigned char hd[8];
    int fd;
    snprintf(path, sizeof(path), UI_DIR "%s.asi", spr_file[id]);
    fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    if (read(fd, hd, 8) != 8 || memcmp(hd, "ASI1", 4)) { close(fd); return false; }
    int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;
    size_t need = (size_t)w * h * 3;
    need = (need + 3) & ~3u;
    if (w <= 0 || h <= 0 || spool_used + need > sizeof(spool)) { close(fd); return false; }
    unsigned char *p = spool + spool_used;
    if (read(fd, p, (size_t)w * h * 3) != (ssize_t)((size_t)w * h * 3)) { close(fd); return false; }
    close(fd);
    sprs[id].w = w; sprs[id].h = h;
    sprs[id].rgb = p;
    sprs[id].a = p + (size_t)w * h * 2;
    spool_used += need;
    return true;
}

int aui_sprite_w(int id) { return sprs[id].rgb ? sprs[id].w : 0; }
int aui_sprite_h(int id) { return sprs[id].rgb ? sprs[id].h : 0; }

static bool sprite_draw(int id, int x, int y, int op)
{
    const struct spr *s = &sprs[id];
    if (!s->rgb) return false;
    for (int j = 0; j < s->h; j++)
    {
        int yy = y + j;
        if (yy < 0 || yy >= AUI_H) continue;
        const unsigned char *c = s->rgb + (size_t)j * s->w * 2;
        const unsigned char *a = s->a + (size_t)j * s->w;
        fb_data *d = &aui_fb[yy * AUI_W];
        for (int i = 0; i < s->w; i++)
        {
            int xx = x + i;
            unsigned al = a[i];
            if (!al || xx < 0 || xx >= AUI_W) continue;
            fb_data sc = (fb_data)(c[2 * i] | (c[2 * i + 1] << 8));
            unsigned w = al + (al >> 7);
            if (op < 256) w = (w * op) >> 8;
            d[xx] = (w >= 256) ? sc : blend(d[xx], sc, w);
        }
    }
    return true;
}

bool aui_sprite(int id, int x, int y) { return sprite_draw(id, x, y, 256); }

bool aui_sprite_fill(int id)
{
    const struct spr *s = &sprs[id];
    if (!s->rgb || s->w != AUI_W || s->h != AUI_H) return false;
    memcpy(aui_fb, s->rgb, sizeof(fb_data) * AUI_W * AUI_H);
    return true;
}

bool aui_sprite_c(int id, int cx, int cy)
{
    return sprite_draw(id, cx - sprs[id].w / 2, cy - sprs[id].h / 2, 256);
}

bool aui_sprite_ca(int id, int cx, int cy, int op)
{
    return sprite_draw(id, cx - sprs[id].w / 2, cy - sprs[id].h / 2, op);
}

/* ------------------------------------------------------------------ */
/* fonts                                                               */
/* ------------------------------------------------------------------ */
static bool inited;
/* 2.7: every look has its own lettering */
static const char *font_file[STY_COUNT][AF_COUNT] = {
    /* Retro */
    { "19-Nunito-ExtraBold", "15-Nunito-ExtraBold", "13-Nunito-Bold",
      "13-Nunito-SemiBold", "20-Asher-Retro", "10-Asher-Retro", "19-Nunito-ExtraBold" },
    /* Original: the iPod's own Helvetica-style lettering */
    { "18-Adobe-Helvetica-Bold", "14-Adobe-Helvetica-Bold", "12-Adobe-Helvetica-Bold",
      "12-Adobe-Helvetica", "20-Asher-Retro", "10-Asher-Retro", "21-Adobe-Helvetica-Bold" },
    /* Dark */
    { "18-Adobe-Helvetica-Bold", "14-Adobe-Helvetica-Bold", "12-Adobe-Helvetica-Bold",
      "12-Adobe-Helvetica", "20-Asher-Retro", "10-Asher-Retro", "21-Adobe-Helvetica-Bold" },
    /* Modern: Inter, smooth-edged, like a 2026 phone */
    { "20-Inter-SemiBold", "15-Inter-SemiBold", "13-Inter-SemiBold",
      "13-Inter-Regular", "20-Asher-Retro", "10-Asher-Retro", "26-InterDisplay-Bold" },
    /* MoonPod: pixel lettering */
    /* 2.7.1: crisp pixel lettering (no soft edges) with a little air
     * between letters, big enough to read at a glance */
    { "22-PixelifyCrisp", "18-PixelifyCrisp", "14-PixelifyCrisp",
      "14-PixelifyCrisp", "20-Asher-Retro", "10-Asher-Retro", "21-Jacquard12" },
};
static int fonts[AF_COUNT] = { -1, -1, -1, -1, -1, -1, -1 };
static const char *font_loaded[AF_COUNT];
static int fonts_style = -1;

int aui_style(void)
{
    extern int asher_layout;
    int i = asher_layout;
    return (i < 0 || i >= STY_COUNT) ? STY_RETRO : i;
}

/* load this look's fonts, keeping any that are the same, and letting go of
 * the old ones (fonts live in memory so they never touch the drive) */
static void fonts_for_style(int sty)
{
    char path[MAX_PATH];
    if (sty == fonts_style) return;
    fonts_style = sty;
    for (int i = 0; i < AF_COUNT; i++)
    {
        const char *want = font_file[sty][i];
        if (font_loaded[i] && !strcmp(font_loaded[i], want) && fonts[i] >= 0) continue;
        /* still used by another slot? then don't unload it */
        int old = fonts[i];
        fonts[i] = -1;
        font_loaded[i] = NULL;
        bool shared = false;
        for (int k = 0; k < AF_COUNT; k++)
            if (k != i && fonts[k] == old) shared = true;
        if (old >= 0 && old != FONT_UI && !shared) font_unload(old);
        /* reuse a slot that already has this file */
        for (int k = 0; k < AF_COUNT; k++)
            if (k != i && font_loaded[k] && !strcmp(font_loaded[k], want) && fonts[k] >= 0)
                { fonts[i] = fonts[k]; font_loaded[i] = want; break; }
        if (fonts[i] >= 0) continue;
        snprintf(path, sizeof(path), FONT_DIR "%s.fnt", want);
        fonts[i] = font_load(path);
        if (fonts[i] < 0 && sty != STY_RETRO)          /* a file missing: fall back */
        {
            snprintf(path, sizeof(path), FONT_DIR "%s.fnt", font_file[STY_RETRO][i]);
            fonts[i] = font_load(path);
        }
        if (fonts[i] >= 0) font_loaded[i] = want;
    }
}

void aui_style_changed(void)
{
    if (!inited) return;
    asher_mem_lend();                  /* fonts load into the reserve */
    fonts_for_style(aui_style());
    asher_mem_back();
    aui_dirty = true;
}
static bool load_anim(int i);
static void wp_loading_cb(int pct);

/* album art slot shared by Stats and Now Playing (120x120) */
static int aa_slot = -1;

void aui_init(void)
{
    char path[MAX_PATH];
    if (inited) return;
    inited = true;
    f3d_init();                       /* the 3D retro lettering */
    fonts_for_style(aui_style());
    (void)path;
    for (int i = 0; i < SPR_COUNT; i++)
        load_sprite(i);
    {
        /* are the picture files the ones that go with this version? */
        char v[8] = { 0 };
        int fd = open(UI_DIR "version.txt", O_RDONLY);
        if (fd >= 0) { read(fd, v, sizeof(v) - 1); close(fd); }
        aui_assets_old = strncmp(v, ASHER_ASSETS_VERSION, strlen(ASHER_ASSETS_VERSION)) != 0;
    }
    for (int i = 0; i < LDR_COUNT; i++)
        load_anim(i);
    /* memory for wallpapers, the library and pop-ups, set aside now so
     * opening things later never has to pause the music */
#if defined(IPOD_NANO3G)
    asher_mem_init(9 * 1024 * 1024);
#elif defined(IPOD_VIDEO) && !defined(SIMULATOR)
    {
        extern unsigned char probed_ramsize;
        asher_mem_init(probed_ramsize <= 32 ? 9 * 1024 * 1024 : 18 * 1024 * 1024);
    }
#else
    asher_mem_init(18 * 1024 * 1024);
#endif
    asher_wp_set_loading_cb(wp_loading_cb);
    keeper_start();
#ifdef HAVE_ALBUMART
    if (aa_slot < 0)
    {
        struct dim d = { 120, 120 };
        aa_slot = playback_claim_aa_slot(&d);
    }
#endif
}

int aui_font(int which)
{
    int sty = aui_style();
    if (sty == STY_MOON || sty == STY_MODERN)
    {
        /* their own faces stand in for the 3D lettering */
        if (which == AF_RETRO) which = AF_BIG;
        else if (which == AF_RETRO_S || which == AF_RETRO_T) which = AF_SMALL;
    }
    if (which == AF_RETRO_T) which = AF_RETRO_S;
    if (which < 0 || which >= AF_COUNT || fonts[which] < 0) return FONT_UI;
    return fonts[which];
}
/* the old pixel font (AF_RETRO, AF_RETRO_S) is drawn with the 3D lettering */
static int f3_of(int which)
{
    int sty = aui_style();
    if (sty == STY_MOON || sty == STY_MODERN) return -1;
    if (which == AF_RETRO && f3d_ok(F3D_BIG)) return F3D_BIG;
    if (which == AF_RETRO_S && f3d_ok(F3D_SMALL)) return F3D_SMALL;
    if (which == AF_RETRO_T && f3d_ok(F3D_TINY)) return F3D_TINY;
    return -1;
}
int aui_font_h(int which)
{
    int f = f3_of(which);
    if (f >= 0) return f3d_h(f);
    return font_get(aui_font(which))->height;
}
int aui_text_w(int which, const char *s)
{
    int w = 0, h = 0;
    int f = f3_of(which);
    if (f >= 0) return f3d_text_w(f, s);
    font_getstringsize((const unsigned char *)s, &w, &h, aui_font(which));
    return w;
}


/* ------------------------------------------------------------------ */
/* loading animations                                                  */
/* ------------------------------------------------------------------ */
struct anim { int handle, w, h, n, ms; size_t fsz; };
static struct anim anims[LDR_COUNT] = { { -1 }, { -1 }, { -1 }, { -1 }, { -1 } };
static const char *anim_file[LDR_COUNT] = { "ldr_music", "ldr_stats", "ldr_np", "m_ldr", "ldr_moon" };
static const unsigned anim_bg[LDR_COUNT] = { 0x000000, 0x000000, 0x000000, 0xffffff, 0x000000 };
static const unsigned anim_fg[LDR_COUNT] = { 0xffffff, 0xffffff, 0xffffff, 0x1c1c1e, 0xffffff };

/* MoonPod: always uses its own loader (ldr_moon.awp) */
static int ldr_pick(int which)
{
    if (asher_layout == 4 && anims[LDR_MOON].handle > 0) return LDR_MOON;
    return which;
}

static bool load_anim(int i)
{
    char path[MAX_PATH];
    unsigned char hd[12];
    struct anim *a = &anims[i];
    int fd;
    snprintf(path, sizeof(path), UI_DIR "%s.awp", anim_file[i]);
    fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    if (read(fd, hd, 12) != 12 || memcmp(hd, "AWP1", 4)) { close(fd); return false; }
    a->w = hd[4] | hd[5] << 8; a->h = hd[6] | hd[7] << 8;
    a->n = hd[8] | hd[9] << 8; a->ms = hd[10] | hd[11] << 8;
    if (a->w <= 0 || a->w > AUI_W || a->h <= 0 || a->h > AUI_H || a->n <= 0)
        { close(fd); return false; }
    if (a->ms < 20) a->ms = 20;
    a->fsz = (size_t)a->w * a->h * sizeof(fb_data);
    a->handle = core_alloc(a->fsz * a->n);
    if (a->handle <= 0) { a->handle = -1; close(fd); return false; }
    char *dst = core_get_data_pinned(a->handle);
    bool ok = read(fd, dst, a->fsz * a->n) == (ssize_t)(a->fsz * a->n);
    core_unpin(a->handle);
    close(fd);
    if (!ok) { core_free(a->handle); a->handle = -1; }
    return ok;
}

int aui_loading_ticks(int which)
{
    if (aui_style() == STY_ORIG || aui_style() == STY_DARK) return HZ / 12;
    if (aui_theme()->modern && anims[LDR_MODERN].handle > 0) which = LDR_MODERN;
    which = ldr_pick(which);
    int t = anims[which].handle > 0 ? anims[which].ms * HZ / 1000 : HZ / 5;
    return t < 1 ? 1 : t;
}

/* Modern theme: a simple grey spinner with "Loading" under it */
static void modern_loading(const char *sub, long start)
{
    struct anim *ma = &anims[LDR_MODERN];
    if (ma->handle > 0)
    {
        /* the spinner (with "Loading" under it) on white */
        long ms = (long)(current_tick - start) * (1000 / HZ);
        int f = (int)(ms / ma->ms) % ma->n;
        int y = AUI_BAR + (AUI_H - AUI_BAR - ma->h) / 2 - (sub ? 10 : 0);
        aui_fill(0, 0, AUI_W, AUI_H, 0xffffff);
        aui_topbar();
        aui_blit((const fb_data *)((char *)core_get_data(ma->handle) + ma->fsz * f),
                 ma->w, ma->h, (AUI_W - ma->w) / 2, y);
        aui_present();
        if (sub) aui_text(AF_SMALLR, AUI_W / 2, y + ma->h + 4, 0x8e8e93, sub, AUI_W - 20, 1);
        aui_topbar_text("");
        aui_update();
        return;
    }
    static const signed char dir[12][2] = {
        {0,-100},{50,-87},{87,-50},{100,0},{87,50},{50,87},
        {0,100},{-50,87},{-87,50},{-100,0},{-87,-50},{-50,-87} };
    int cx = AUI_W / 2, cy = AUI_BAR + 82;
    int head = (int)(((current_tick - start) * 12 / (HZ * 8 / 10)) % 12);
    aui_fill(0, 0, AUI_W, AUI_H, 0xf2f2f7);
    aui_topbar();
    for (int i = 0; i < 12; i++)
    {
        int age = (head - i + 12) % 12;              /* 0 = newest = darkest */
        int g = 0x3a + age * 13;
        unsigned c = (g << 16) | (g << 8) | (g + 4);
        for (int r = 11; r <= 20; r += 3)
        {
            int x = cx + dir[i][0] * r / 100, y = cy + dir[i][1] * r / 100;
            aui_round(x - 2, y - 2, 5, 5, 2, c, c);
        }
    }
    aui_present();
    aui_text(AF_MED, AUI_W / 2, cy + 36, 0x6e6e76, "Loading", AUI_W - 20, 1);
    if (sub) aui_text(AF_SMALLR, AUI_W / 2, cy + 56, 0x8e8e93, sub, AUI_W - 20, 1);
    aui_topbar_text("");
    aui_update();
}

/* Original / Dark: the iPod's twelve-spoke spinner */
static void ipod_loading(const char *text, const char *sub, long start, bool dk)
{
    static const short sn[12] = { 0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000, -866, -500 };
    static const short cs[12] = { 1000, 866, 500, 0, -500, -866, -1000, -866, -500, 0, 500, 866 };
    int cx = AUI_W / 2, cy = AUI_BAR + 80;
    int head = (int)(((current_tick - start) * 12 / (HZ * 9 / 10)) % 12);
    aui_vgrad(0, 0, AUI_W, AUI_H, dk ? 0x17181c : 0xffffff, dk ? 0x000000 : 0xe9ebef);
    aui_topbar();
    for (int i = 0; i < 12; i++)
    {
        int age = (head - i + 12) % 12;
        int k = 255 - age * 18;
        unsigned c = dk ? (unsigned)((k << 16) | (k << 8) | k)
                        : (unsigned)(((255 - k * 4 / 5) << 16) | ((255 - k * 4 / 5) << 8) | (255 - k * 4 / 5));
        aui_aa_line16(cx * 16 + sn[i] * 9 * 16 / 1000, cy * 16 - cs[i] * 9 * 16 / 1000,
                      cx * 16 + sn[i] * 19 * 16 / 1000, cy * 16 - cs[i] * 19 * 16 / 1000, 64, c);
    }
    aui_present();
    aui_text(AF_MED, AUI_W / 2, cy + 34, dk ? 0xffffff : 0x000000, text ? text : "Loading...", AUI_W - 20, 1);
    if (sub) aui_text(AF_SMALLR, AUI_W / 2, cy + 54, dk ? 0xa9adb5 : 0x5d6372, sub, AUI_W - 20, 1);
    aui_topbar_text("");
    aui_update();
}

static void loading_draw(int which, const char *text, const char *sub, long start, bool once)
{
    /* a screen you opened is still loading: don't let the screen time out
     * meanwhile (only these loading screens do this, not background work) */
    /* (at most twice a second: every progress step would flood the
     * backlight thread's queue while it's still busy at start-up) */
    static long last_bl;
    if (is_backlight_on(true) && TIME_AFTER(current_tick, last_bl + HZ / 2))
    {
        last_bl = current_tick;
        backlight_on();
    }
    if (aui_theme()->modern)
    {
        (void)text; (void)once;
        modern_loading(which == LDR_MUSIC ? NULL : sub, start);
        return;
    }
    if (aui_style() == STY_ORIG || aui_style() == STY_DARK)
    {
        ipod_loading(text, sub, start, aui_style() == STY_DARK);
        return;
    }
    int show = ldr_pick(which);
    struct anim *a = &anims[show];
    int h = a->handle > 0 ? a->h : 0;
    int th = text ? aui_font_h(AF_RETRO) + 6 : 0, sh = sub ? aui_font_h(AF_RETRO_S) + 4 : 0;
    int avail = AUI_H - AUI_BAR, y, ty;
    if (which == LDR_MUSIC && h > 0)
    {
        /* the record player: always in the same spot, a little below the bar */
        y = AUI_BAR + (sub ? 8 : 20);
        ty = y + h + 4;
    }
    else if (h + th + sh + 8 <= avail)
    {
        y = AUI_BAR + (avail - h - th - sh) / 2;
        ty = y + h + 6;
    }
    else      /* tall animation: pin it under the bar, text at the bottom */
    {
        y = AUI_BAR;
        ty = AUI_H - th - sh - 2;
    }
    aui_fill(0, 0, AUI_W, AUI_H, anim_bg[show]);
    if (a->handle > 0)
    {
        long ms = (long)(current_tick - start) * (1000 / HZ);
        int f = (int)(ms / a->ms);
        f = once ? MIN(f, a->n - 1) : f % a->n;
        if (f < 0) f = 0;
        aui_blit((const fb_data *)((char *)core_get_data(a->handle) + a->fsz * f),
                 a->w, a->h, (AUI_W - a->w) / 2, y);
    }
    if (text && ty < y + h)    /* soften the animation behind the text */
        aui_shade(0, ty - 4, AUI_W, AUI_H - ty + 4, 0, 60, anim_bg[show]);
    aui_topbar();
    aui_present();
    if (text) aui_text(AF_RETRO, AUI_W / 2, ty, anim_fg[show], text, AUI_W - 16, 1);
    if (sub)  aui_text(AF_RETRO_S, AUI_W / 2, ty + th, 0xd0d4ea, sub, AUI_W - 16, 1);
    aui_topbar_text("");
    aui_update();
}


/* ------------------------------------------------------------------ */
/* 2.6.1: loading animations that keep moving, and a faster feel        */
/* ------------------------------------------------------------------ */
/* While a screen loads, the work it does (reading files, the library)
 * used to hold up the animation, so it froze. A small helper thread now
 * keeps the animation going whenever the loading work is waiting on the
 * drive. The processor also runs at full speed while something loads and
 * for a moment after each button press, so menus open quicker. */
static int ldr_which;
static char ldr_text[48], ldr_sub[80];
static bool ldr_has_text, ldr_has_sub, ldr_boosted, in_boosted, keeper_up;
static long ldr_start, ldr_last, ldr_main_last, in_until;
static long keeper_stack[(DEFAULT_STACK_SIZE * 2) / sizeof(long)];
static unsigned int keeper_tid;

static void loader_stop(void)
{
    if (!ldr_live) return;
    ldr_live = false;
    if (ldr_boosted) { ldr_boosted = false; cpu_boost(false); }
}

static bool aui_live_active(void);
static void aui_live_tick(void);
static void keeper_thread(void)
{
    while (1)
    {
        /* quick while something loads, otherwise a calm 10 times a second
         * (just enough for the hold switch to feel instant) */
        bool live = !ldr_live && aui_live_active();
        sleep(ldr_live ? HZ / 25 : live ? HZ / 30          /* 2.7.4: scrolling text ~33 fps */
              : aui_screen_on() ? HZ / 10 : HZ / 4);  /* screen dark: wake less, save battery */
        if (live && !ldr_in_draw) aui_live_tick();
        asher_alert_tick();                 /* 2.7.3: low battery warning */
#if defined(HAVE_ATA_POWER_OFF) && !defined(SIMULATOR)
        {
            /* 2.7.6: flash storage stays ready while music plays */
            extern volatile bool ata_keep_power;
            int ast = audio_status();
            ata_keep_power = (ast & AUDIO_STATUS_PLAY) && !(ast & AUDIO_STATUS_PAUSE);
        }
#endif
        if (in_boosted && TIME_AFTER(current_tick, in_until))
            { in_boosted = false; cpu_boost(false); }
#ifdef HAS_BUTTON_HOLD
        {
            /* 2.6.2: the hold switch moved: light the screen and redraw at
             * once, so the padlock appears/disappears right away (it used
             * to wait for the screen's next timed redraw, or not show at
             * all while the screen was fading out) */
            static bool last_hold, hold_known;
            bool h = button_hold();
            if (!hold_known) { hold_known = true; last_hold = h; }
            else if (h != last_hold)
            {
                last_hold = h;
                backlight_on();
                button_queue_post(BUTTON_REDRAW, 0);
            }
        }
#endif
        if (!ldr_live || ldr_in_draw) continue;
        if (TIME_AFTER(current_tick, ldr_main_last + 8 * HZ)) { loader_stop(); continue; }
        int ft = aui_loading_ticks(ldr_which);
        if (TIME_BEFORE(current_tick, ldr_last + 2 * ft)) continue;   /* it's drawing itself */
        if (!aui_screen_on()) continue;
        ldr_in_draw = true;
        loading_draw(ldr_which, ldr_has_text ? ldr_text : NULL,
                     ldr_has_sub ? ldr_sub : NULL, ldr_start, false);
        ldr_in_draw = false;
        ldr_last = current_tick;
    }
}

static void keeper_start(void)
{
    if (keeper_up) return;
    keeper_up = true;
    keeper_tid = create_thread(keeper_thread, keeper_stack, sizeof(keeper_stack), 0,
                  "asher keeper" IF_PRIO(, PRIORITY_USER_INTERFACE) IF_COP(, CPU));
    if (!keeper_tid) keeper_up = false;      /* no room for it: no boosting either */
}

/* something on screen that isn't the loading animation is being drawn */
static void loader_check(void)
{
    if (ldr_live && !ldr_in_draw) loader_stop();
}

/* every button press (see action.c) */
void asher_ui_input(int action)
{
    if (!keeper_up || action == ACTION_NONE || action == ACTION_REDRAW) return;
    if (IS_SYSEVENT(action)) return;
    in_until = current_tick + 2 * HZ;
    if (!in_boosted) { in_boosted = true; cpu_boost(true); }
    /* the screen is taking input but not drawing the loader: it's done */
    if (ldr_live && TIME_AFTER(current_tick, ldr_main_last + HZ)) loader_stop();
}

void aui_loading(int which, const char *text, const char *sub, long start, bool once)
{
    if (!once)
    {
        ldr_which = which;
        ldr_has_text = text != NULL;
        ldr_has_sub = sub != NULL;
        if (text) strlcpy(ldr_text, text, sizeof(ldr_text));
        if (sub) strlcpy(ldr_sub, sub, sizeof(ldr_sub));
        ldr_start = start;
        ldr_main_last = current_tick;
        if (!ldr_live)
        {
            ldr_live = true;
            if (!ldr_boosted) { ldr_boosted = true; cpu_boost(true); }
        }
    }
    bool was = ldr_in_draw;
    ldr_in_draw = true;
    loading_draw(which, text, sub, start, once);
    ldr_in_draw = was;
    ldr_last = current_tick;
    if (once) loader_stop();
}

void aui_intro(int which)
{
    /* the iPod looks open straight away, like the real thing */
    if (aui_style() == STY_ORIG || aui_style() == STY_DARK) return;
    struct anim *a = &anims[ldr_pick(which)];
    long start = current_tick;
    long len = a->handle > 0 ? (long)a->n * a->ms * HZ / 1000 + HZ / 6 : 0;
    if (aui_theme()->modern) len = HZ / 2;          /* just a quick spin */
    /* 2.6.1: screens open quicker: the intro is just a short flourish */
    if (len > HZ * 2 / 5) len = HZ * 2 / 5;
    if (aui_quiet_until && TIME_BEFORE(current_tick, aui_quiet_until)) return;
    if (len <= 0 || !aui_screen_on()) return;
    while (TIME_BEFORE(current_tick, start + len))
    {
        aui_loading(which, NULL, NULL, start, true);
        int act = get_action(CONTEXT_STD, aui_theme()->modern ? HZ / 15 : aui_loading_ticks(which));
        if (act != ACTION_NONE) break;          /* any button skips it */
    }
}

/* shown while a wallpaper is read from the (slow) hard drive */
static long wp_load_start;
long aui_quiet_until;   /* no loading screens until then (just after USB) */

static void wp_loading_cb(int pct)
{
    char sub[16];
    if (aui_quiet_until && TIME_BEFORE(current_tick, aui_quiet_until)) return;
    if (pct == 0 || !wp_load_start) wp_load_start = current_tick;
    if (!aui_screen_on()) return;
    snprintf(sub, sizeof(sub), "%d%%", pct);
    aui_loading(LDR_STATS, "LOADING WALLPAPER", sub, wp_load_start, false);
}

int asher_splash_font(void)
{
    if (!inited) return -1;
    return aui_theme()->modern ? fonts[AF_MED] : fonts[AF_RETRO];
}
bool asher_splash_modern(void) { return inited && aui_theme()->modern; }

/* ------------------------------------------------------------------ */
/* album art / progress                                                */
/* ------------------------------------------------------------------ */
/* the current song's album art bitmap (RGB565), false if it has none */
bool aui_albumart_bitmap(const fb_data **data, int *w, int *h)
{
#ifdef HAVE_ALBUMART
    struct bitmap *bmp = NULL;
    int hid;
    if (aa_slot < 0 || !(audio_status() & AUDIO_STATUS_PLAY)) return false;
    hid = playback_current_aa_hid(aa_slot);
    if (hid < 0 || bufgetdata(hid, 0, (void **)&bmp) <= 0 || !bmp || !bmp->data)
        return false;
    *data = (const fb_data *)bmp->data;
    *w = bmp->width;
    *h = bmp->height;
    return *w > 0 && *h > 0;
#else
    (void)data; (void)w; (void)h;
    return false;
#endif
}

/* album art squeezed (or stretched) into a size x size square */
bool aui_albumart_scaled(int x, int y, int size)
{
    const fb_data *src; int w, h;
    if (!aui_albumart_bitmap(&src, &w, &h)) return false;
    for (int j = 0; j < size; j++)
    {
        int yy = y + j;
        if (yy < 0 || yy >= AUI_H) continue;
        const fb_data *row = src + (j * h / size) * w;
        fb_data *dst = &aui_fb[yy * AUI_W];
        for (int i = 0; i < size; i++)
            if (x + i >= 0 && x + i < AUI_W) dst[x + i] = row[i * w / size];
    }
    return true;
}

bool aui_albumart(int x, int y, int box)
{
#ifdef HAVE_ALBUMART
    struct bitmap *bmp = NULL;
    int hid;
    if (aa_slot < 0 || !(audio_status() & AUDIO_STATUS_PLAY)) return false;
    hid = playback_current_aa_hid(aa_slot);
    if (hid < 0 || bufgetdata(hid, 0, (void **)&bmp) <= 0 || !bmp || !bmp->data)
        return false;
    int w = MIN(bmp->width, box), h = MIN(bmp->height, box);
    const fb_data *src = (const fb_data *)bmp->data;
    int ox = x + (box - w) / 2, oy = y + (box - h) / 2;
    for (int j = 0; j < h; j++)
        if (oy + j >= 0 && oy + j < AUI_H)
            memcpy(&aui_fb[(oy + j) * AUI_W + ox], &src[j * bmp->width],
                   w * sizeof(fb_data));
    return true;
#else
    (void)x; (void)y; (void)box;
    return false;
#endif
}

void aui_progress(int x, int y, int w, int h, long pos, long len)
{
    const struct aui_theme *t = aui_theme();
    int r = h / 2, fill = 0;
    aui_round(x, y, w, h, r, t->track, t->track);
    if (len > 0)
    {
        if (pos < 0) pos = 0;
        if (pos > len) pos = len;
        fill = (int)((long long)w * pos / len);
    }
    if (fill > 0)
        aui_round(x, y, MAX(fill, h), h, r, t->sel1, t->sel2);
}

/* ------------------------------------------------------------------ */
/* top bar                                                             */
/* ------------------------------------------------------------------ */
unsigned aui_batt_rgb(int pct)
{
    /* picked so they also stay apart for red-green colour blindness
     * (protan): bright green, dark orange, deep red read as light,
     * medium and dark */
    if (pct >= 66) return 0x26ff38;      /* green */
    if (pct >= 31) return 0xd97116;      /* dark orange */
    return 0xbf1d38;                     /* deep red */
}

/* Original / Dark: a cooler green that reads as green for red-green
 * colour blindness too (with the iPod's shine on top) */
unsigned aui_batt_rgb_ipod(int pct)
{
    return pct >= 66 ? 0x14d96a : aui_batt_rgb(pct);
}
unsigned aui_batt_shine(unsigned c)
{
    unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    r += (255 - r) / 3; g += (255 - g) / 3; b += (255 - b) / 3;
    return (r << 16) | (g << 8) | b;
}

/* the charging bolt, like a phone's: white with a dark edge */
#define BOLT_H 8
static const char *const bolt_rows[BOLT_H] = {
    "....##.", "...##..", "..##...", ".######", "######.",
    "...##..", "..##...", ".##....",
};
void aui_bolt(void (*rect)(int x, int y, int w, int h, unsigned rgb), int x, int y)
{
    /* the edge: every pixel next to the bolt */
    for (int r = -1; r <= BOLT_H; r++)
        for (int c = -1; c <= 7; c++)
        {
            bool in = r >= 0 && r < BOLT_H && c >= 0 && c < 7 && bolt_rows[r][c] == '#';
            if (in) continue;
            bool near = false;
            for (int dr = -1; dr <= 1 && !near; dr++)
                for (int dc = -1; dc <= 1; dc++)
                {
                    int rr = r + dr, cc = c + dc;
                    if (rr >= 0 && rr < BOLT_H && cc >= 0 && cc < 7 && bolt_rows[rr][cc] == '#')
                        { near = true; break; }
                }
            if (near) rect(x + c, y + r, 1, 1, 0x1c1c1e);
        }
    for (int r = 0; r < BOLT_H; r++)
        for (int c = 0; c < 7; c++)
            if (bolt_rows[r][c] == '#') rect(x + c, y + r, 1, 1, 0xffffff);
}

/* 2.7: "01 - Song" / "01. Song" / "05 Song" -> "Song" (track numbers that
 * ended up in a file's name or title tag; "21 Savage" or "40 Oz." stay) */
const char *aui_skip_tracknum(const char *s)
{
    const char *p = s;
    while (*p == ' ') p++;
    const char *d = p;
    int nd = 0;
    while (*p >= '0' && *p <= '9' && nd < 4) { p++; nd++; }
    if (nd == 0 || nd > 3) return s;
    if (*p == '-' && p[1] >= '0' && p[1] <= '9')        /* disc-track "1-05" */
    {
        p++;
        while (*p >= '0' && *p <= '9') p++;
    }
    const char *q = p;
    while (*q == ' ') q++;
    bool sep = false;
    if (*q == '-' || *q == '.' || *q == '_' || *q == ')') { q++; sep = true; }
    if (sep && *(q - 1) == '.' && *q != ' ') return s;     /* "4.5 Stars" */
    while (*q == ' ' || *q == '_') q++;
    if (!*q) return s;
    if (sep) return q;
    /* no separator: only a zero-padded number like "05 Song" */
    if (d[0] == '0' && nd >= 2 && q > p) return q;
    return s;
}

const char *aui_song_title(const struct mp3entry *id3)
{
    static char buf[MAX_PATH];
    if (!id3) return "";
    if (id3->title && id3->title[0]) return aui_skip_tracknum(id3->title);
    const char *b = strrchr(id3->path, '/');
    strlcpy(buf, b ? b + 1 : id3->path, sizeof(buf));
    char *dot = strrchr(buf, '.');
    if (dot && dot != buf) *dot = '\0';
    return aui_skip_tracknum(buf);
}

/* a four-point twinkle */
void aui_sparkle(int x, int y, int r, unsigned rgb)
{
    aui_fill(x - r, y, 2 * r + 1, 1, rgb);
    aui_fill(x, y - r, 1, 2 * r + 1, rgb);
    if (r >= 3) { aui_fill(x - 1, y - 1, 3, 3, rgb); }
}

/* MoonPod: the thin line the moon sits on, at the bottom of a screen */
void aui_mp_footer(int line_y, int mascot_x)
{
    aui_fill(6, line_y, AUI_W - 12, 1, MP_FG);
    int mh = aui_sprite_h(SPR_MP_MASCOT);
    if (mh) aui_sprite(SPR_MP_MASCOT, mascot_x, line_y - mh + 3);
    aui_sparkle(mascot_x - 10, line_y - 30, 2, MP_FG);
    aui_sparkle(mascot_x + 48, line_y - 44, 3, MP_FG);
}
void aui_mp_footer_text(void)
{
    struct mp3entry *id3 = audio_current_track();
    int st = audio_status();
    int y = MP_FOOT_Y + 6;
    if (!(st & AUDIO_STATUS_PLAY) || !id3) return;
    char buf[160];
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(LCD_RGBPACK((MP_FG >> 16) & 255, (MP_FG >> 8) & 255, MP_FG & 255));
    int gy = y + 2;
    if (!(st & AUDIO_STATUS_PAUSE)) { lcd_fillrect(9, gy, 2, 7); lcd_fillrect(13, gy, 2, 7); }
    else for (int k = 0; k < 5; k++) lcd_vline(9 + k, gy + k * 7 / 10, gy + 6 - k * 7 / 10);
    snprintf(buf, sizeof(buf), "%s - %s",
             (id3->artist && id3->artist[0]) ? id3->artist : "Unknown",
             aui_song_title(id3));
    aui_marquee(AF_SMALLR, 22, y, MP_FG, buf, AUI_W - 80);
}

/* ---- little pixel pictures drawn from text rows ('#' = colour) ---- */
void aui_pix(const char *const *rows, int n, int x, int y, unsigned rgb)
{
    for (int r = 0; r < n; r++)
        for (int c = 0; rows[r][c]; c++)
            if (rows[r][c] == '#') aui_fill(x + c, y + r, 1, 1, rgb);
}

/* today's moon as a small disc (d pixels across), lit side in 'lit' */
void aui_moon_disc(int x, int y, int d, unsigned lit, unsigned dark)
{
    static const int cosv[8] = { 100, 71, 0, -71, -100, -71, 0, 71 };
    struct tm *tm = get_time();
    int p = asher_moon_phase(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                             tm->tm_hour, tm->tm_min) & 7;
    int c = cosv[p];
    int r2 = d * d;                        /* (2r)^2, in half pixels */
    for (int j = 0; j < d; j++)
    {
        int yy = 2 * j + 1 - d;
        for (int i = 0; i < d; i++)
        {
            int xx = 2 * i + 1 - d;
            if (xx * xx + yy * yy > r2) continue;
            /* half width of the disc on this row, in half pixels */
            int w = 0;
            while ((w + 1) * (w + 1) + yy * yy <= r2) w++;
            bool on = (p <= 4) ? (xx * 100 > w * c) : (xx * 100 < -w * c);
            aui_fill(x + i, y + j, 1, 1, on ? lit : dark);
        }
    }
}

static int bar_play_state(void)
{
    int st = audio_status();
    if (!(st & AUDIO_STATUS_PLAY)) return 0;
    return (st & AUDIO_STATUS_PAUSE) ? 2 : 1;      /* 1 playing, 2 paused */
}
static bool bar_hold(void)
{
#ifdef HAS_BUTTON_HOLD
    return button_hold();
#else
    return false;
#endif
}
static bool bar_charging(void)
{
#if CONFIG_CHARGING
    return charger_inserted();
#else
    return false;
#endif
}

/* play (triangle) or pause (two bars), h pixels tall, into aui_fb */
static void glyph_playpause(int x, int y, int h, bool pause, unsigned rgb)
{
    if (pause)
    {
        int bw = MAX(2, h / 4);
        aui_fill(x, y, bw, h, rgb);
        aui_fill(x + bw + MAX(2, h / 5), y, bw, h, rgb);
    }
    else
        for (int k = 0; k < h * 3 / 4 + 1; k++)
        {
            int half = (h / 2) - (k * (h / 2)) / (h * 3 / 4 + 1);
            aui_fill(x + k, y + h / 2 - half, 1, 2 * half + (h & 1), rgb);
        }
}
/* padlock, 9 x 11 */
static void glyph_lock(int x, int y, unsigned rgb, unsigned hole)
{
    aui_fill(x + 2, y, 5, 1, rgb);
    aui_fill(x + 1, y + 1, 2, 4, rgb);
    aui_fill(x + 6, y + 1, 2, 4, rgb);
    aui_round(x, y + 4, 9, 7, 1, rgb, rgb);
    aui_fill(x + 4, y + 6, 1, 3, hole);
}

/* the iPod's own battery: a glossy capsule with a nub */
static void batt_ipod(int x, int y, int pct, bool dark)
{
    unsigned edge = dark ? 0xc9ccd3 : 0x50555e;
    aui_round(x, y, 24, 12, 2, edge, edge);
    aui_round(x + 1, y + 1, 22, 10, 1, dark ? 0x26282e : 0xf6f7f9, dark ? 0x101114 : 0xd9dce2);
    aui_fill(x + 24, y + 3, 2, 6, edge);
    if (pct >= 0)
    {
        int f = (pct * 20 + 50) / 100;
        unsigned c = aui_batt_rgb_ipod(pct);
        if (f > 0)
        {
            /* a soft shine made of the same green, never white (white
             * over green read as orange) */
            aui_fill(x + 2, y + 2, f, 8, c);
            aui_vgrad(x + 2, y + 2, f, 3, aui_batt_shine(c), c);
        }
    }
    if (bar_charging()) aui_bolt(aui_fill, x + 8, y + 2);
}

bool aui_bar_dark;          /* Modern: the bar sits on a dark picture */
/* a phone battery: thin rounded outline, solid fill, pill nub */
static void batt_phone(int x, int y, int pct)
{
    bool chg = bar_charging();
    unsigned edge = aui_bar_dark ? 0xa0a0a6 : 0x9b9ba1;
    aui_round(x, y, 25, 13, 4, edge, edge);
    if (aui_bar_dark) aui_shade(x + 1, y + 1, 23, 11, 3, 120, 0x000000);
    else aui_round(x + 1, y + 1, 23, 11, 3, 0xf4f4f6, 0xf4f4f6);
    aui_round(x + 26, y + 4, 2, 5, 1, edge, edge);
    if (pct >= 0)
    {
        int f = (pct * 21 + 50) / 100;
        unsigned c = chg ? 0x30d158 : (pct <= 20 ? 0xff3b30 : (aui_bar_dark ? 0xffffff : 0x1c1c1e));
        if (f > 0) aui_round(x + 2, y + 2, MAX(f, 4), 9, 2, c, c);
    }
    if (chg) aui_bolt(aui_fill, x + 9, y + 2);
}

/* ---- 2.7: things that move between full redraws ------------------- */
static bool bar_drawn;            /* the frame being made has the Modern bar */
static bool live_ok;              /* the screen up now is ours and has it */
static int isl_x, isl_w;
static bool isl_on;               /* music playing: the level bars are live */
static int isl_lv[5];             /* bar heights, 0..256 */

/* Modern's island: five level bars that follow the music */
static void island_bars(bool advance)
{
    static const unsigned short shape[5] = { 150, 220, 256, 210, 160 };
    int ps = bar_play_state();
    if (advance || !isl_lv[2])
    {
        int lvl = 0;
        if (ps == 1)
        {
            struct pcm_peaks pk = { 0, 0, 0, 0 };
            mixer_channel_calculate_peaks(PCM_MIXER_CHAN_PLAYBACK, &pk);
            int pkv = (int)MAX(pk.left, pk.right);            /* 0..32767 */
            /* a rough loudness curve, so quiet parts still move */
            lvl = pkv <= 0 ? 0 : MIN(256, isqrt_i(pkv * 2));   /* 0..256 */
        }
        unsigned seed = (unsigned)current_tick * 2654435761u;
        for (int i = 0; i < 5; i++)
        {
            seed = seed * 1103515245u + 12345u;
            int wob = 200 + (int)((seed >> 16) % 57);          /* 200..256 */
            int target = lvl * shape[i] / 256 * wob / 256;
            if (target > isl_lv[i]) isl_lv[i] = (isl_lv[i] + 3 * target) / 4;   /* quick up */
            else isl_lv[i] = (3 * isl_lv[i] + target) / 4;                       /* slow down */
        }
    }
    /* the inside of the pill, then the bars in the middle */
    aui_round(isl_x, 4, isl_w, 22, 11, 0x000000, 0x000000);
    int cx = isl_x + isl_w / 2, cy = 15;
    for (int i = 0; i < 5; i++)
    {
        int h = ps == 1 ? 3 + isl_lv[i] * 13 / 256 : 3;
        int x = cx - 12 + i * 5;
        aui_round(x, cy - h / 2, 3, h, 1, 0x30d158, 0x30d158);
    }
}

/* text too long for its box slides along, waits, and starts over */
#define MQ_MAX 5
struct mq { bool used, live; int font, x, y, w, last; unsigned rgb; long start; char s[160]; };
static struct mq mqs[MQ_MAX];

static int mq_offset(struct mq *m, int tw)
{
    const int pause = HZ * 3 / 2, speed = 28;              /* pixels a second */
    int travel = tw - m->w;
    long run = travel * HZ / speed;
    long t = (current_tick - m->start) % (pause + run + pause);
    if (t < pause) return 0;
    if (t < pause + run) return (int)((t - pause) * speed / HZ);
    return travel;
}
static void mq_draw(struct mq *m, bool update)
{
    int fid = aui_font(m->font), tw = 0, th = 0;
    font_getstringsize((const unsigned char *)m->s, &tw, &th, fid);
    int off = mq_offset(m, tw);
    if (update && off == m->last) return;   /* hasn't moved a pixel yet */
    m->last = off;
    struct viewport *prev = lcd_set_viewport(NULL);
    struct viewport *dflt = lcd_set_viewport(prev);
    struct viewport vp = *dflt;
    vp.x = m->x; vp.y = m->y; vp.width = m->w; vp.height = th;
    vp.font = fid;
    lcd_set_viewport(&vp);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_bitmap_part(aui_fb, m->x, m->y, AUI_W, 0, 0, m->w, th);
    lcd_set_drawmode(DRMODE_FG);
    lcd_set_foreground(LCD_RGBPACK((m->rgb >> 16) & 255, (m->rgb >> 8) & 255, m->rgb & 255));
    lcd_putsxy(-off, 0, (const unsigned char *)m->s);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_viewport(NULL);
    if (update) lcd_update_rect(m->x, m->y, m->w, th);
}
/* like aui_text (left aligned), but long text scrolls instead of "..." */
void aui_marquee(int font, int x, int y, unsigned rgb, const char *s, int maxw)
{
    if (!s || !s[0]) return;
    if (f3_of(font) >= 0 || aui_text_w(font, s) <= maxw || maxw <= 0)
    {
        aui_text(font, x, y, rgb, s, maxw, 0);
        return;
    }
    struct mq *m = NULL;
    for (int i = 0; i < MQ_MAX; i++)       /* the same text in the same spot keeps going */
        if (mqs[i].used && mqs[i].x == x && mqs[i].y == y && mqs[i].font == font
            && !strcmp(mqs[i].s, s)) { m = &mqs[i]; break; }
    if (!m)
    {
        for (int i = 0; i < MQ_MAX && !m; i++) if (!mqs[i].used || !mqs[i].live) m = &mqs[i];
        if (!m) { aui_text(font, x, y, rgb, s, maxw, 0); return; }
        m->used = true; m->font = font; m->x = x; m->y = y;
        strlcpy(m->s, s, sizeof(m->s));
        m->start = current_tick;
    }
    m->w = maxw; m->rgb = rgb; m->live = true;
    mq_draw(m, false);
}

/* called from the helper thread about 20 times a second */
static bool aui_live_active(void)
{
    if (!live_ok || aui_depth <= 0 || !aui_screen_on()) return false;
    if (isl_on && aui_style() == STY_MODERN) return true;
    for (int i = 0; i < MQ_MAX; i++) if (mqs[i].used && mqs[i].live) return true;
    return false;
}
static void aui_live_tick(void)
{
    if (!aui_live_active()) return;
    if (isl_on && aui_style() == STY_MODERN)
    {
        island_bars(true);
        lcd_set_viewport(NULL);
        lcd_set_drawmode(DRMODE_SOLID);
        lcd_bitmap_part(aui_fb, isl_x, 4, AUI_W, isl_x, 4, isl_w, 22);
        lcd_update_rect(isl_x, 4, isl_w, 22);
    }
    for (int i = 0; i < MQ_MAX; i++)
        if (mqs[i].used && mqs[i].live) mq_draw(&mqs[i], true);
}

void aui_topbar(void)
{
    const struct aui_theme *t = aui_theme();
    int bat = battery_level();
    int sty = aui_style();
    int ps = bar_play_state();
    bool hold = bar_hold();

    if (sty == STY_ORIG || sty == STY_DARK)
    {
        bool dk = sty == STY_DARK;
        aui_vgrad(0, 0, AUI_W, AUI_BAR, dk ? 0x55585f : 0xfdfdfe, dk ? 0x1d1f24 : 0xc4c9d1);
        aui_fill(0, 0, AUI_W, 1, dk ? 0x6a6d75 : 0xffffff);
        aui_fill(0, AUI_BAR - 1, AUI_W, 1, dk ? 0x000000 : 0x7d838d);
        unsigned ic = dk ? 0x6ab4ff : 0x2f6fd8;
        int x = 9;
        if (ps)
        {
            glyph_playpause(x, 9, 12, ps == 1, ic);
            x += 17;
        }
        if (hold) glyph_lock(x, 9, dk ? 0xd8dbe2 : 0x4d525b, dk ? 0x2a2c31 : 0xe4e6ea);
        batt_ipod(AUI_W - 33, 9, bat, dk);
        return;
    }
    if (sty == STY_MODERN)
    {
        /* frosted strip, no rule: it melts into the page */
        if (!aui_bar_dark) aui_shade(0, 0, AUI_W, AUI_BAR, 0, 70, 0xf7f7f9);
        /* the island: live level bars from the music, centred */
        int pw = (ps || hold || bar_charging()) ? 84 : 58, px0 = (AUI_W - pw) / 2;
        aui_round(px0, 4, pw, 22, 11, 0x000000, 0x000000);
        isl_x = px0; isl_w = pw; isl_on = ps != 0 && !hold;
        bar_drawn = true;
        if (hold) glyph_lock(px0 + pw / 2 - 4, 9, 0xffffff, 0x000000);
        else if (ps) island_bars(false);
        else if (bar_charging())
            aui_bolt(aui_fill, px0 + pw / 2 - 3, 11);
        batt_phone(AUI_W - 38, 9, bat);
        return;
    }
    if (sty == STY_MOON)
    {
        /* MoonPod: the logo, the battery, and a thin line under them */
        aui_fill(0, 0, AUI_W, AUI_BAR, MP_BG);
        if (!aui_sprite(SPR_MP_LOGO, 6, 1))
            aui_moon_disc(8, 6, 16, MP_FG, MP_DIM);
        int bx = AUI_W - 30, by = 3;
        aui_fill(bx, by, 20, 10, MP_FG);
        aui_fill(bx + 1, by + 1, 18, 8, MP_BG);
        aui_fill(bx + 20, by + 3, 2, 4, MP_FG);
        if (bat >= 0)
        {
            int f = (bat * 16 + 50) / 100;
            if (f > 0) aui_fill(bx + 2, by + 2, f, 6, aui_batt_rgb(bat));
        }
        if (bar_charging()) aui_bolt(aui_fill, bx + 6, by + 1);
        aui_fill(6, AUI_BAR - 1, AUI_W - 12, 1, MP_FG);
        (void)ps; (void)hold;
        return;
    }

    /* Retro: the glossy picture bar */
    int bx = AUI_W - 34, by = 9;
    if (!aui_sprite(t->light ? SPR_BAR_LIGHT : SPR_BAR_DARK, 0, 0))
        aui_vgrad(0, 0, AUI_W, AUI_BAR, t->light ? 0xf4f5f8 : 0x15173a,
                  t->light ? 0xc9ced8 : 0x0a0b1c);
    if (bat >= 0)
    {
        int f = (bat * 22 + 50) / 100;
        unsigned c = aui_batt_rgb(bat);
        if (f > 0) aui_fill(bx + 1, by + 1, f, 10, c);
        if (bar_charging())
            aui_bolt(aui_fill, bx + 1 + 11 - 3, by + 2);
    }
    if (ps)
        glyph_playpause(224, 9, 12, ps == 1, 0xffffff);
    if (hold)
        glyph_lock(ps ? 208 : 224, 9, 0xffffff, 0x15173a);
}

static const char *const day_n[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *const mon_n[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

void aui_topbar_text(const char *title)
{
    char buf[24];
    int sty = aui_style();
    int bat = battery_level();
    struct tm *tm = get_time();

    if (sty == STY_ORIG || sty == STY_DARK)
    {
        bool dk = sty == STY_DARK;
        unsigned c = dk ? 0xffffff : 0x000000;
        int fh = aui_font_h(AF_MED), y = (AUI_BAR - fh) / 2;
        if (!title || !title[0] || !strcmp(title, "Asher OS"))
        {
            /* home: the clock in the middle, like the iPod's own option */
            aui_time_str(buf, sizeof(buf));
            title = buf;
        }
        if (!dk) aui_text(AF_MED, AUI_W / 2, y + 1, 0xffffff, title, 150, 1);   /* emboss */
        aui_text(AF_MED, AUI_W / 2, y, c, title, 150, 1);
        if (bat >= 0)
        {
            snprintf(buf, sizeof(buf), "%d%%", bat);
            aui_text(AF_SMALLR, AUI_W - 37, (AUI_BAR - aui_font_h(AF_SMALLR)) / 2, dk ? 0xc9ccd3 : 0x40444c, buf, 40, 2);
        }
        return;
    }
    if (sty == STY_MODERN)
    {
        aui_time_str(buf, sizeof(buf));
        char *sp = strchr(buf, ' ');      /* phones leave off AM / PM */
        if (sp) *sp = 0;
        int fh = aui_font_h(AF_MED);
        unsigned c = aui_bar_dark ? 0xffffff : 0x000000;
        aui_text(AF_MED, 22, (AUI_BAR - fh) / 2, c, buf, 70, 0);
        if (bat >= 0)
        {
            snprintf(buf, sizeof(buf), "%d", bat);
            aui_text(AF_SMALL, AUI_W - 42, (AUI_BAR - aui_font_h(AF_SMALL)) / 2, c, buf, 30, 2);
        }
        return;
    }
    if (sty == STY_MOON)
    {
        if (bat >= 0)
        {
            snprintf(buf, sizeof(buf), "%d%%", bat);
            aui_text(AF_SMALLR, AUI_W - 34, 1, MP_FG, buf, 44, 2);
        }
        if (bar_hold()) strlcpy(buf, "LOCKED", sizeof(buf));
        else aui_time_str(buf, sizeof(buf));
        aui_text(AF_SMALLR, AUI_W - 8, 14, MP_FG, buf, 90, 2);
        if (title && title[0] && strcmp(title, "Asher OS"))
            aui_text(AF_SMALLR, 188, 14, MP_MID, title, 104, 1);
        (void)tm;
        return;
    }

    /* Retro */
    const struct aui_theme *t = aui_theme();
    unsigned c = t->light ? 0x161616 : 0xffffff;
    unsigned c2 = t->light ? 0x55555c : 0xc8cde6;
    aui_time_str(buf, sizeof(buf));
    aui_text(AF_SMALL, 34, 1, c, buf, 84, 0);
    snprintf(buf, sizeof(buf), "%s %s %d", day_n[tm->tm_wday % 7], mon_n[tm->tm_mon % 12], tm->tm_mday);
    aui_text(AF_SMALLR, 34, 15, c2, buf, 84, 0);
    int fh = aui_font_h(AF_MED), y = (AUI_BAR - fh) / 2;
    if (title && title[0])
        aui_text(AF_MED, 168, y, c, title, 100, 1);
    if (bat >= 0)
    {
        snprintf(buf, sizeof(buf), "%d%%", bat);
        aui_text(AF_MED, AUI_W - 40, y, c, buf, 48, 2);
    }
}

/* ------------------------------------------------------------------ */
/* output                                                              */
/* ------------------------------------------------------------------ */
void aui_begin(void)
{
    aui_depth++;
    aui_init();
    asher_toast_resume();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
}

void aui_end(void)
{
    loader_stop();
    live_ok = false; isl_on = false;
    for (int i = 0; i < MQ_MAX; i++) mqs[i].used = mqs[i].live = false;
    if (aui_depth > 0) aui_depth--;
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_setfont(FONT_UI);
    lcd_set_foreground(global_settings.fg_color);
    lcd_set_background(global_settings.bg_color);
    lcd_clear_display();
    viewportmanager_theme_undo(SCREEN_MAIN, false);
}

void aui_present(void)
{
    loader_check();
    /* a new frame: what moves is whatever this frame draws again */
    live_ok = true;
    if (!bar_drawn) isl_on = false;
    bar_drawn = false;
    for (int i = 0; i < MQ_MAX; i++) mqs[i].live = false;
    lcd_set_viewport(NULL);
    lcd_bitmap(aui_fb, 0, 0, AUI_W, AUI_H);
    asher_boot_release();     /* first screen after boot is up: bar allowed again */
}

void aui_text(int font, int x, int y, unsigned rgb, const char *s, int maxw, int align)
{
    char buf[160];
    int w = 0, h = 0, fid = aui_font(font);
    if (!s || !s[0]) return;
    strlcpy(buf, s, sizeof(buf));
    int f3 = f3_of(font);
    if (f3 >= 0)
    {
        w = f3d_text_w(f3, buf);
        if (maxw > 0 && w > maxw)
        {
            size_t len = strlen(buf);
            while (len > 0)
            {
                do { len--; } while (len > 0 && (buf[len] & 0xc0) == 0x80);
                buf[len] = '\0';
                char tmp[164];
                snprintf(tmp, sizeof(tmp), "%s...", buf);
                w = f3d_text_w(f3, tmp);
                if (w <= maxw) { strlcpy(buf, tmp, sizeof(buf)); break; }
            }
        }
        if (align == 1) x -= w / 2;
        else if (align == 2) x -= w;
        lcd_set_viewport(NULL);
        f3d_draw(f3, x, y, rgb, buf);
        return;
    }
    font_getstringsize((unsigned char *)buf, &w, &h, fid);
    if (maxw > 0 && w > maxw)
    {
        size_t len = strlen(buf);
        while (len > 0)
        {
            do { len--; } while (len > 0 && (buf[len] & 0xc0) == 0x80);
            buf[len] = '\0';
            char tmp[164];
            snprintf(tmp, sizeof(tmp), "%s...", buf);
            font_getstringsize((unsigned char *)tmp, &w, &h, fid);
            if (w <= maxw) { strlcpy(buf, tmp, sizeof(buf)); break; }
        }
    }
    if (align == 1) x -= w / 2;
    else if (align == 2) x -= w;
    lcd_setfont(fid);
    lcd_set_drawmode(DRMODE_FG);
    lcd_set_foreground(LCD_RGBPACK((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
    lcd_putsxy(x, y, buf);
    lcd_set_drawmode(DRMODE_SOLID);
}

/* 2.6.2: a song that's "playing" but hasn't moved for a while (the
 * player got stuck: no sound, the time not moving, new songs won't start)
 * is restarted where it was, and noted in skips.txt */
static void playback_watchdog(void)
{
    static char path[MAX_PATH];
    static unsigned long el;
    static long since;
    int st = audio_status();
    struct mp3entry *id3 = audio_current_track();
    if (!(st & AUDIO_STATUS_PLAY) || (st & AUDIO_STATUS_PAUSE) || !id3 || !id3->path[0])
        { since = 0; return; }
    if (!since || strcmp(path, id3->path) || el != id3->elapsed)
    {
        strlcpy(path, id3->path, sizeof(path));
        el = id3->elapsed;
        since = current_tick;
        return;
    }
    if (TIME_BEFORE(current_tick, since + 10 * HZ)) return;
    since = 0;
    struct playlist_info *pl = playlist_get_current();
    int idx = pl ? pl->index : -1;
    {
        extern void asher_skiplog_note(const char *what, const char *path,
                                       unsigned long el, unsigned long len);
        asher_skiplog_note("got stuck - restarted it", id3->path, el, id3->length);
    }
    audio_stop();
    if (idx >= 0) playlist_start(idx, el, 0);
}

void aui_update(void)
{
    extern void asher_skiplog_flush(void);
    asher_toast_overlay(); lcd_update();
    /* let the music decode between frames: a screen that redraws fast
     * (scrolling) must never hold up the sound */
    yield();
    if (thread_self() != keeper_tid) playback_watchdog();
    if (!(ldr_in_draw && keeper_up && thread_self() == keeper_tid))
    {
        asher_batt_save_if_due();
        asher_skiplog_flush();
    }
}
void aui_update_rect(int x, int y, int w, int h) { lcd_update_rect(x, y, w, h); }

/* ------------------------------------------------------------------ */
/* misc                                                                */
/* ------------------------------------------------------------------ */
void aui_time_str(char *buf, size_t n)
{
    struct tm *t = get_time();
    snprintf(buf, n, "%d:%02d %s", t->tm_hour % 12 ? t->tm_hour % 12 : 12,
             t->tm_min, t->tm_hour >= 12 ? "PM" : "AM");
}

void aui_fmt_time(char *buf, size_t n, long ms)
{
    long s = ms < 0 ? 0 : ms / 1000;
    if (s >= 3600)
        snprintf(buf, n, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else
        snprintf(buf, n, "%ld:%02ld", s / 60, s % 60);
}

int aui_volume_pct(void)
{
    int mn = sound_min(SOUND_VOLUME), mx = sound_max(SOUND_VOLUME);
    if (mx <= mn) return 0;
    return (global_status.volume - mn) * 100 / (mx - mn);
}

bool aui_screen_on(void)
{
    return is_backlight_on(true);
}

bool aui_dirty;     /* something drew over the screen: redraw it */
bool aui_assets_old;

bool aui_woke(void)
{
    static bool last_on = true;
    bool on = is_backlight_on(true), woke = on && !last_on;
    last_on = on;
    if (aui_dirty) { aui_dirty = false; woke = true; }
#ifdef HAS_BUTTON_HOLD
    static bool last_hold;                /* hold switch moved: show/hide the lock */
    bool hold = button_hold();
    if (hold != last_hold) { last_hold = hold; woke = true; }
#endif
    if (asher_toast_expired()) woke = true;     /* a pop-up ran out: redraw */
    return woke;
}
