/* Retro V2 (cyberpunk HUD) and Nocturne (after the Nocturne app), the
 * Connected screens, and the Theme menu.
 * Both are Retro as far as the firmware knows (asher_layout 0); everything
 * that looks different comes from here. Colours never carry meaning on
 * their own: picked things also change shape or brightness. */
#include "ext.h"
#include "ext_int.h"
#include "gen.h"

const short *const sin_tab = sin_t;
int xt_sel;

#define CY   0x35e6ff
#define YE   0xf6ff3c
#define MG   0xff4fd8
#define INK  0x05060f
#define EMB  0xff9e5c
#define CRM  0xfff2e6
#define DIM  0xb39a8a

static const struct aui_theme th[2] = {
    { false, true,  0x070a1c, 0x120a2a, 0xf2f7ff, 0x8fb0dc, CY, 0x21d4ff, 0x7a5cff, YE, 0x0d1736, 0x23345f, false },
    { false, false, 0x0e0806, 0x0a0504, CRM, DIM, EMB, 0xffb27a, 0xe8743a, CRM, 0x1f130f, 0x3a2820, false },
};
const struct aui_theme *x_theme(void)
{
    if (XT) return &th[XT - 1];
    return ORIG(const struct aui_theme *(*)(void), t_theme)();
}

/* ------------------------------------------------ drawing ---- */
unsigned mix(unsigned a, unsigned b, int t)
{
    unsigned rb = (((a & 0xff00ff) * (256 - t) + (b & 0xff00ff) * t) >> 8) & 0xff00ff;
    unsigned g = (((a & 0x00ff00) * (256 - t) + (b & 0x00ff00) * t) >> 8) & 0x00ff00;
    return rb | g;
}
static inline fb_data rgb16(unsigned c) { return FB_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255); }
static const unsigned char bayer[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
static inline fb_data dith(int r, int g, int b, int x, int y)
{
    int d = bayer[y & 3][x & 3];
    r += d >> 1; g += d >> 2; b += d >> 1;
    return FB_RGBPACK(MIN(r, 255), MIN(g, 255), MIN(b, 255));
}
static inline void blend(fb_data *p, unsigned c, int a)      /* a 0..256 */
{
    unsigned d = *p, r = (d >> 11) << 3, g = ((d >> 5) & 63) << 2, b = (d & 31) << 3;
    r += (((int)((c >> 16) & 255) - (int)r) * a) >> 8;
    g += (((int)((c >> 8) & 255) - (int)g) * a) >> 8;
    b += (((int)(c & 255) - (int)b) * a) >> 8;
    *p = FB_RGBPACK(r, g, b);
}
/* an 8-bit mask in one colour; zoom 2 = each dot is 2x2 (for the soft glows) */
void mask_draw(const unsigned char *m, int w, int h, int x, int y, unsigned rgb, int op, int zoom)
{
    int sh = zoom - 1, x0 = MAX(0, -x), x1 = MIN(w << sh, LCD_WIDTH - x);
    for (int j = 0; j < h << sh; j++)
    {
        int yy = y + j;
        if (yy < 0 || yy >= LCD_HEIGHT) continue;
        const unsigned char *r = m + (j >> sh) * w;
        fb_data *p = &aui_fb[yy * LCD_WIDTH + x + x0];
        for (int i = x0; i < x1; i++, p++)
        {
            int a = r[i >> sh];
            if (a > 6) blend(p, rgb, a * op >> 8);
        }
    }
}
/* a box with its top left and bottom right corners cut off */
static inline void cut_row(int j, int w, int h, int c, int *l, int *r)
{
    *l = j < c ? c - j : 0;
    *r = w - (j >= h - c ? j - (h - c) + 1 : 0);
}
void cut_box(int x, int y, int w, int h, int c, unsigned top, unsigned bot)
{
    for (int j = 0; j < h; j++)
    {
        int l, r;
        cut_row(j, w, h, c, &l, &r);
        if (r > l) aui_fill(x + l, y + j, r - l, 1, mix(top, bot, j * 256 / h));
    }
}
void cut_shade(int x, int y, int w, int h, int c, int keep, unsigned tint)
{
    for (int j = 0; j < h; j++)
    {
        int l, r;
        if (y + j < 0 || y + j >= LCD_HEIGHT) continue;
        cut_row(j, w, h, c, &l, &r);
        fb_data *p = &aui_fb[(y + j) * LCD_WIDTH + x + l];
        for (int i = l; i < r; i++) blend(p++, tint, 256 - keep);
    }
}
void cut_line(int x, int y, int w, int h, int c, unsigned rgb)
{
    aui_fill(x + c, y, w - c, 1, rgb);
    aui_fill(x, y + h - 1, w - c, 1, rgb);
    aui_fill(x, y + c, 1, h - c, rgb);
    aui_fill(x + w - 1, y, 1, h - c, rgb);
    for (int k = 0; k < c; k++)
    {
        aui_fill(x + c - k - 1, y + k, 2, 1, rgb);
        aui_fill(x + w - k - 2, y + h - c + k, 2, 1, rgb);
    }
}
/* the same in twos, for the big areas of the main screen: a quarter (or
 * three quarters, or three eighths) of the picture stays, plus a tint */
#define Q2(w) (((w) >> 2) & 0x39e739e7u)
#define Q3(w) (((w) >> 3) & 0x18e318e3u)
static void dim_row(int x, int y, int n, int how, unsigned add)
{
    fb_data *p = &aui_fb[y * LCD_WIDTH + x];
    add |= add << 16;
    if (((unsigned)p & 2) && n) { unsigned w = *p; *p++ = how == 3 ? w - Q2(w) : (how == 1 ? Q2(w) : Q2(w) + Q3(w)) + (add & 0xffff); n--; }
    unsigned *q = (unsigned *)p;
    if (how == 3) for (; n >= 2; n -= 2, q++) *q -= Q2(*q);
    else if (how == 1) for (; n >= 2; n -= 2, q++) *q = Q2(*q) + add;
    else for (; n >= 2; n -= 2, q++) { unsigned w = *q; *q = Q2(w) + Q3(w) + add; }
    p = (fb_data *)q;
    if (n) { unsigned w = *p; *p = how == 3 ? w - Q2(w) : (how == 1 ? Q2(w) : Q2(w) + Q3(w)) + (add & 0xffff); }
}
static void cut_dim(int x, int y, int w, int h, int c, unsigned add)
{
    for (int j = 0; j < h; j++) { int l, r; cut_row(j, w, h, c, &l, &r); dim_row(x + l, y + j, r - l, 2, add); }
}
static void o_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot)
{ ORIG(void (*)(int, int, int, int, int, unsigned, unsigned), t_round)(x, y, w, h, r, top, bot); }

/* ---- the backdrop behind lists, settings and so on ---- */
static fb_data backdrop[LCD_WIDTH * LCD_HEIGHT];
static unsigned glow = EMB, made_glow;
static int made;                           /* 1 + the theme the backdrop is for */

static void make_v2(void)
{
    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            int r = 7 + y * 7 / 240, g = 9 + y / 80, b = 26 + y * 16 / 240;
            int dx = x - 330, dy = y - 10, d = 52000 - (dx * dx + dy * dy);          /* violet, top right */
            if (d > 0) { d = d / 52 * (d / 52) >> 10; r += d * 52 >> 10; g += d * 8 >> 10; b += d * 78 >> 10; }
            dx = x + 10; dy = y - 260; d = 42000 - (dx * dx + dy * dy);              /* cyan, bottom left */
            if (d > 0) { d = d / 42 * (d / 42) >> 10; g += d * 44 >> 10; b += d * 56 >> 10; }
            int gx = (x + 8) % 24, gy = (y + 6) % 24;
            if (gx == 0 || gy == 0) { r += 4; g += 9; b += 17; }                     /* the grid */
            if ((gx == 0 && (gy < 3 || gy > 21)) || (gy == 0 && (gx < 3 || gx > 21))) { r += 6; g += 26; b += 38; }
            backdrop[y * LCD_WIDTH + x] = dith(r, g, b, x, y);
        }
}
static void make_noc(unsigned c)
{
    int cr = (c >> 16) & 255, cg = (c >> 8) & 255, cb = c & 255;
    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            int r = 15, g = 9, b = 7, dx = x - 262, dy = y - 62, d = 74000 - (dx * dx + dy * dy);
            if (d > 0) { d = d / 74 * (d / 74) >> 10; d = d * d >> 10; r += d * cr * 5 >> 14; g += d * cg * 5 >> 14; b += d * cb * 5 >> 14; }
            dx = x + 30; dy = y - 270; d = 40000 - (dx * dx + dy * dy);
            if (d > 0) { d = d / 40 * (d / 40) >> 10; r += d * cr >> 14; g += d * cg >> 14; b += d * cb >> 14; }
            backdrop[y * LCD_WIDTH + x] = dith(r, g, b, x, y);
        }
}
static void make_v1(void)                  /* Retro's Connected screen: night blue, a glow from below */
{
    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            int dx = x - 160, dy = (y - 300) * 2, d = 78000 - (dx * dx + dy * dy), r = 13 - y / 40, g = 15 - y / 34, b = 34 - y / 16;
            if (d > 0) { d = d / 78 * (d / 78) >> 10; r += d * 70 >> 10; g += d * 38 >> 10; b += d * 130 >> 10; }
            backdrop[y * LCD_WIDTH + x] = dith(r, g, b, x, y);
        }
}
static const fb_data *bg(void)
{
    if (made != 1 + XT || (XT == XT_NOC && made_glow != glow))
    {
        if (XT == XT_V2) make_v2(); else if (XT == XT_NOC) make_noc(glow); else make_v1();
        made = 1 + XT; made_glow = glow;
    }
    return backdrop;
}
/* Nocturne takes the colour of its glow from the cover that's playing */
static void glow_from_art(void)
{
    static char was[80];
    static bool had;
    struct mp3entry *id3 = np_track();
    const fb_data *d;
    int w, h;
    bool have = id3 && (audio_status() & AUDIO_STATUS_PLAY) && aui_albumart_bitmap(&d, &w, &h);
    if (!have) { if (!id3 || !(audio_status() & AUDIO_STATUS_PLAY)) { glow = EMB; had = false; } return; }
    const char *key = id3->path + MAX(0, (int)strlen(id3->path) - 79);
    if (had && !strcmp(was, key)) return;
    strlcpy(was, key, sizeof(was)); had = true;
    long r = 0, g = 0, b = 0, n = 0;
    for (int j = 0; j < 20; j++)
        for (int i = 0; i < 20; i++)
        {
            unsigned p = d[(j * h / 20) * w + i * w / 20];
            int pr = (p >> 11) << 3, pg = ((p >> 5) & 63) << 2, pb = (p & 31) << 3;
            int hi = MAX(pr, MAX(pg, pb)), lo = MIN(pr, MIN(pg, pb)), k = 4 + (hi - lo);
            r += pr * k; g += pg * k; b += pb * k; n += k;
        }
    r /= n; g /= n; b /= n;
    long hi = MAX(r, MAX(g, b));
    if (hi < 24) { glow = EMB; return; }                    /* a black cover */
    r = r * 235 / hi; g = g * 235 / hi; b = b * 235 / hi;
    glow = ((unsigned)r << 16) | ((unsigned)g << 8) | b;
}

/* ------------------------------------------------ hooks into the drawing layer ---- */
void x_vgrad(int x, int y, int w, int h, unsigned top, unsigned bot)
{
    if (XT && !x && !y && w == LCD_WIDTH && h == LCD_HEIGHT) { memcpy(aui_fb, bg(), sizeof(backdrop)); return; }
    ORIG(void (*)(int, int, int, int, unsigned, unsigned), t_vgrad)(x, y, w, h, top, bot);
}
/* Nocturne is never blue: the firmware's night-blue panels turn warm */
static unsigned warm(unsigned c)
{
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    if (b <= r || b < g || b > 0x90) return c;
    int l = (r * 2 + g * 3 + b * 2) / 7;
    return ((unsigned)MIN(255, l * 5 / 4 + 4) << 16) | ((unsigned)(l * 3 / 4) << 8) | (l * 5 / 8);
}
void x_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot)
{
    if (XT && x == 6 && r == 9 && h > 24)                   /* the picked row of a list */
    {
        if (XT == XT_V2)
        {
            cut_box(x, y, w, h, 8, 0x12466a, 0x0c2a56);
            cut_line(x, y, w, h, 8, CY);
            aui_fill(x, y + 11, 4, h - 14, YE);
        }
        else
        {
            o_round(x, y, w, h, 10, 0x4a2c1f, 0x33201a);
            o_round(x + 5, y + h / 2 - 8, 3, 16, 1, EMB, EMB);
        }
        return;
    }
    if (XT == XT_NOC) { top = warm(top); bot = warm(bot); }
    if (XT == XT_V2 && r >= 6 && w >= 24 && h >= 16) { cut_box(x, y, w, h, MIN(r, 9), top, bot); return; }
    o_round(x, y, w, h, r, top, bot);
}
/* the 3D letters are Retro's: V2 gets Orbitron, Nocturne its own bold */
static int face(int f)
{
    if (!XT) return f;
    if (f == AF_RETRO) return XT == XT_V2 ? AF_TITLE : AF_BIG;
    return f == AF_RETRO_S || f == AF_RETRO_T ? AF_SMALL : f;
}
static bool usb_words;                     /* another look's Connected screen is being drawn */
void x_text(int font, int x, int y, unsigned rgb, const char *s, int maxw, int align)
{
    if (usb_words && s)                    /* Modern and MoonPod: don't say what the picture shows */
    {
        if (!strcmp(s, "Connected")) return;
        if (!strncmp(s, "Eject from", 10)) y -= 18;
        if (!strcmp(s, "USB CONNECTED")) s = "EJECT TO UNPLUG";
        else if (strstr(s, "EJECT BEFORE DISC")) return;
    }
    ORIG(void (*)(int, int, int, unsigned, const char *, int, int), t_text)(face(font), x, y, rgb, s, maxw, align);
}
int x_text_w(int font, const char *s) { return ORIG(int (*)(int, const char *), t_textw)(face(font), s); }
int x_font_h(int font) { return ORIG(int (*)(int), t_fonth)(face(font)); }

/* no cover: a drawn note instead of the old glossy picture */
bool x_sprite_c(int id, int cx, int cy)
{
    if (XT && id == SPR_NOTE)
    {
        if (XT == XT_V2) { mask_draw(ic_music_g, 32, 32, cx - 32, cy - 32, CY, 200, 2); mask_draw(ic_music, 46, 46, cx - 23, cy - 23, 0xe8fbff, 256, 1); }
        else mask_draw(ic_moon, 96, 96, cx - 48, cy - 48, EMB, 150, 1);
        return true;
    }
    return ORIG(bool (*)(int, int, int), t_spritec)(id, cx, cy);
}

/* ---- top bar ---- */
static bool home_bar;                      /* Nocturne's main screen has its own clock */
static void glyph_play(int x, int y, bool pause, unsigned c)
{
    if (pause) { aui_fill(x, y, 3, 11, c); aui_fill(x + 6, y, 3, 11, c); }
    else for (int i = 0; i < 9; i++) aui_fill(x + i, y + i * 5 / 9, 1, 11 - 2 * (i * 5 / 9), c);
}
static void glyph_lock(int x, int y, unsigned c, unsigned hole)
{
    aui_fill(x + 2, y, 5, 1, c); aui_fill(x + 1, y + 1, 2, 4, c); aui_fill(x + 6, y + 1, 2, 4, c);
    aui_fill(x, y + 4, 9, 7, c); aui_fill(x + 4, y + 6, 1, 3, hole);
}
static void bolt(int x, int y) { aui_bolt(aui_fill, x, y); }

void x_topbar(void)
{
    if (!XT) { ORIG(void (*)(void), t_bar)(); return; }
    int bat = battery_level(), st = bar_play_state();
    bool ch = charger_inserted(), lock = button_hold();
    if (XT == XT_V2)
    {
        for (int y = 0; y < 29; y++) dim_row(0, y, LCD_WIDTH, 1, 0x0001);
        aui_fill(0, 28, 96, 1, CY);                        /* a line with a notch for the title */
        for (int k = 0; k < 5; k++) { aui_fill(96 + k, 28 - k, 1, 1, CY); aui_fill(243 - k, 28 - k, 1, 1, CY); }
        aui_fill(101, 24, 138, 1, CY);
        aui_fill(244, 28, 76, 1, CY);
        aui_fill(0, 28, 34, 2, YE);
        int on = bat < 0 ? 0 : (bat + 10) / 20;            /* five cells */
        for (int i = 0; i < 5; i++)
            aui_fill(280 + i * 7, 8, 5, 12, i < on || (i == 0 && bat >= 0) ? (bat <= 20 ? YE : CY) : 0x22345a);
        if (ch) bolt(294, 10);
        int x = 228;
        if (st) { glyph_play(x, 8, st == 1, YE); x -= 15; }
        if (lock) { glyph_lock(x, 8, YE, INK); x -= 15; }
        if (sleep_on) corner_mark(x - 2, 7, YE);
        return;
    }
    o_round(287, 9, 24, 12, 4, 0x6e5a4e, 0x6e5a4e);
    o_round(288, 10, 22, 10, 3, 0x1a100c, 0x1a100c);
    aui_fill(312, 13, 2, 4, 0x6e5a4e);
    if (bat >= 0) o_round(289, 11, MAX(3, bat * 20 / 100), 8, 2, bat <= 20 ? 0xffd36a : CRM, bat <= 20 ? 0xffd36a : CRM);
    if (ch) bolt(296, 11);
    int x = 240;
    if (st) { glyph_play(x, 10, st == 1, EMB); x -= 15; }
    if (lock) { glyph_lock(x, 9, EMB, 0x1a100c); x -= 15; }
    if (sleep_on) corner_mark(x - 2, 8, EMB);
}
static const char *const days[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *const dayl[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const mons[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

void x_topbar_text(const char *title)
{
    if (!XT) { ORIG(void (*)(const char *), t_bartext)(title); return; }
    char b[32];
    int bat = battery_level();
    struct tm *tm = get_time();
    aui_time_str(b, sizeof(b));
    if (XT == XT_V2)
    {
        aui_text(AF_SMALL, 8, -1, YE, b, 84, 0);
        snprintf(b, sizeof(b), "%s %s %d", days[tm->tm_wday % 7], mons[tm->tm_mon % 12], tm->tm_mday);
        aui_text(AF_SMALLR, 8, 12, 0xa9c4ea, b, 84, 0);
        if (title && *title) aui_text(AF_MED, 164, (24 - aui_font_h(AF_MED)) / 2, 0xffffff, title, 112, 1);
        if (bat >= 0) { snprintf(b, sizeof(b), "%d", bat); aui_text(AF_SMALL, 275, (28 - aui_font_h(AF_SMALL)) / 2, 0xffffff, b, 40, 2); }
        return;
    }
    if (!home_bar) aui_text(AF_SMALL, 12, (30 - aui_font_h(AF_SMALL)) / 2, CRM, b, 84, 0);
    if (title && *title) aui_text(AF_MED, 160, (30 - aui_font_h(AF_MED)) / 2, CRM, title, 140, 1);
    if (bat >= 0) { snprintf(b, sizeof(b), "%d%%", bat); aui_text(AF_SMALLR, 282, (30 - aui_font_h(AF_SMALLR)) / 2, DIM, b, 40, 2); }
}

/* ------------------------------------------------ main screen ---- */
static const char *const items[4] = { "Music", "Settings", "Stats", "Now Playing" };
static long home_song;                     /* what the main screen last showed */
static long song_mark(void)
{
    struct mp3entry *id3 = np_track();
    if (!id3) return 0;
    long k = 5381;
    for (const char *s = id3->path; *s; s++) k = k * 33 + (unsigned char)*s;
    return k ^ audio_status();
}
static void commas(char *b, size_t n, int v)
{
    if (v >= 1000) snprintf(b, n, "%d,%03d", v / 1000, v % 1000); else snprintf(b, n, "%d", v);
}
static void home_v2(int sel)
{
    static const unsigned char *const ic[4] = { ic_music, ic_settings, ic_stats, ic_play },
                               *const icg[4] = { ic_music_g, ic_settings_g, ic_stats_g, ic_play_g };
    aui_background(true);
    for (int y = 29; y < LCD_HEIGHT; y++) dim_row(0, y, LCD_WIDTH, 3, 0);
    aui_topbar();
    char sub[4][72];
    int ar, al, ns = lib_songs(&ar, &al), bat = battery_level();
    struct mp3entry *id3 = np_track();
    if (ns) { char c[16]; commas(c, sizeof(c), ns); snprintf(sub[0], sizeof(sub[0]), "%s songs", c); } else strlcpy(sub[0], "Your library", sizeof(sub[0]));
    strlcpy(sub[1], "Sound, theme, more", sizeof(sub[1]));
    snprintf(sub[2], sizeof(sub[2]), "Battery %d%%", bat);
    strlcpy(sub[3], id3 && (audio_status() & AUDIO_STATUS_PLAY) ? aui_song_title(id3) : "Nothing playing", sizeof(sub[3]));
    for (int i = 0; i < 4; i++)
    {
        int x = 8 + (i & 1) * 156, y = 38 + (i >> 1) * 100;
        bool s = i == sel;
        if (s)
        {
            cut_line(x + 4, y + 4, 148, 92, 14, MG);       /* an offset outline behind it */
            cut_box(x, y, 148, 92, 14, YE, 0xffd83c);
            for (int k = 0; k < 7; k++) aui_fill(x + 112 + k * 4 - (k & 1), y + 8, 1 + (k % 3 == 0), 10, INK);
        }
        else
        {
            cut_dim(x, y, 148, 92, 14, 0x0022);
            cut_line(x, y, 148, 92, 14, 0x2f86a8);
            aui_fill(x + 122, y + 8, 18, 2, 0x2f86a8);
            aui_fill(x + 130, y + 12, 10, 2, 0x2f86a8);
            mask_draw(icg[i], 32, 32, x + 14 - 9, y + 9 - 9, i == 3 ? MG : CY, 150, 2);
        }
        mask_draw(ic[i], 46, 46, x + 14, y + 9, s ? INK : 0xe8fbff, 256, 1);
    }
    aui_present();
    for (int i = 0; i < 4; i++)
    {
        int x = 8 + (i & 1) * 156, y = 38 + (i >> 1) * 100;
        aui_text(AF_BIG, x + 12, y + 54, i == sel ? INK : 0xffffff, items[i], 130, 0);
        if (i == 3 && i == sel) aui_marquee(AF_SMALLR, x + 12, y + 74, 0x2a2c10, sub[i], 118);
        else aui_text(AF_SMALLR, x + 12, y + 74, i == sel ? 0x2a2c10 : 0x9fc0ea, sub[i], 118, 0);
    }
    aui_topbar_text("");
    aui_update();
}
static void home_noc(int sel)
{
    glow_from_art();
    memcpy(aui_fb, bg(), sizeof(backdrop));
    home_bar = true;
    aui_topbar();
    struct mp3entry *id3 = np_track();
    bool on = id3 && (audio_status() & AUDIO_STATUS_PLAY);
    const int ax = 190, ay = 48, as = 112;
    if (on)
    {
        if (aui_albumart_scaled(ax, ay, as)) aui_corners(ax, ay, as, as, 12, bg(), 0);
        else { o_round(ax, ay, as, as, 12, 0x3a241b, 0x24150f); mask_draw(ic_moon, 96, 96, ax + 8, ay + 8, EMB, 120, 1); }
        long len = id3->length ? (long)id3->length : 1, el = MIN(np_elapsed(id3), len);
        o_round(ax, ay + as + 46, as, 4, 2, 0x4a362c, 0x4a362c);
        o_round(ax, ay + as + 46, MAX(4, (int)((long long)as * el / len)), 4, 2, EMB, EMB);
    }
    else mask_draw(ic_moon, 96, 96, ax + 10, ay + 14, CRM, 235, 1);
    for (int i = 0; i < 4; i++)
        if (i == sel) { o_round(10, 116 + i * 29, 164, 28, 10, 0x4a2c1f, 0x33201a); o_round(15, 122 + i * 29, 3, 16, 1, EMB, EMB); }
    aui_present();
    char b[40];
    struct tm *tm = get_time();
    aui_time_str(b, sizeof(b));
    char *sp = strchr(b, ' ');
    if (sp) *sp = 0;
    aui_text(AF_TITLE, 20, 26, CRM, b, 160, 0);
    snprintf(b, sizeof(b), "%s, %s %d", dayl[tm->tm_wday % 7], mons[tm->tm_mon % 12], tm->tm_mday);
    aui_text(AF_SMALL, 22, 88, EMB, b, 160, 0);
    int fh = aui_font_h(AF_BIG);
    for (int i = 0; i < 4; i++) aui_text(AF_BIG, 26, 116 + i * 29 + (28 - fh) / 2, i == sel ? CRM : 0xbfa898, items[i], 146, 0);
    if (on)
    {
        aui_marquee(AF_SMALL, ax, ay + as + 8, CRM, aui_song_title(id3), as);
        aui_text(AF_SMALLR, ax, ay + as + 25, DIM, id3->artist ? id3->artist : "", as, 0);
    }
    aui_topbar_text("");
    home_bar = false;
    aui_update();
}
int x_home_draw(int sel)
{
    home_song = song_mark();
    if (!XT) return 0;
    if (XT == XT_V2) home_v2(sel); else home_noc(sel);
    return 1;
}
bool x_home_woke(void)                     /* also when the song changes, and for Nocturne's bar */
{
    static long next;
    bool r = aui_woke();
    charge_save();
    if (XT && song_mark() != home_song) r = true;
    if (XT == XT_NOC && (audio_status() & (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE)) == AUDIO_STATUS_PLAY
        && (!next || TIME_AFTER(current_tick, next))) { next = current_tick + 2 * HZ; r = true; }
    return r;
}

/* ---- Now Playing's backdrop ---- */
void x_np_bg(fb_data *dst, const fb_data *src, size_t n)
{
    if (!XT) { memcpy(dst, src, n); return; }
    if (XT == XT_V2)
    {
        for (int y = 0; y < LCD_HEIGHT; y++)
        {
            int keep = y & 1 ? 118 : 146;                  /* scanlines */
            for (int x = 0; x < LCD_WIDTH; x++)
            {
                unsigned d = src[y * LCD_WIDTH + x];
                unsigned r = (d >> 11) * keep >> 8, g = ((d >> 5) & 63) * keep >> 8, b = (d & 31) * keep >> 8;
                dst[y * LCD_WIDTH + x] = (r << 11) | (g << 5) | MIN(b + 2, 31u);
            }
        }
        cut_line(6, 34, 308, 200, 12, 0x2f86a8);
        aui_fill(6, 60, 3, 26, YE); aui_fill(311, 150, 3, 26, CY);
        return;
    }
    for (int y = 0; y < LCD_HEIGHT; y++)                   /* the cover's colours, sinking into the dark */
    {
        int keep = 150 - y * 90 / LCD_HEIGHT;
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            unsigned d = src[y * LCD_WIDTH + x];
            dst[y * LCD_WIDTH + x] = dith(((d >> 11) << 3) * keep / 256 + 8, (((d >> 5) & 63) << 2) * keep / 256 + 4, ((d & 31) << 3) * keep / 256 + 3, x, y);
        }
    }
}

/* ------------------------------------------------ stats ---- */
static const char *const moons[8] = { "New Moon", "Waxing Crescent", "First Quarter", "Waxing Gibbous",
                                      "Full Moon", "Waning Gibbous", "Last Quarter", "Waning Crescent" };
/* the moon as it is tonight; phase 0 new .. 4 full .. 7 */
static void moon_now(int cx, int cy, int r, int ph, unsigned lit, unsigned dark)
{
    static const signed char term[8] = { 0, 55, 0, -55, -100, -55, 0, 55 };   /* where the edge of the light runs, % of the width */
    for (int j = -r; j <= r; j++)
    {
        int w = 0;
        while ((w + 1) * (w + 1) + j * j <= r * r) w++;
        aui_fill(cx - w, cy + j, 2 * w + 1, 1, dark);
        if (ph == 0) continue;
        int e = w * term[ph] / 100;
        if (ph <= 4) aui_fill(cx + e, cy + j, w - e + 1, 1, lit);
        else aui_fill(cx - w, cy + j, w - e + 1, 1, lit);
    }
}
static void gb(char *b, size_t n, unsigned long long kb)
{
    unsigned t = (unsigned)(kb * 10 / 1048576);
    snprintf(b, n, "%u.%u", t / 10, t % 10);
}
void x_stats(void *media)
{
    if (!XT) { stats_orig(media); return; }
    bool v2 = XT == XT_V2;
    unsigned long long size = 0, fr = 0;
    int bat = battery_level(), ar, al, ns = lib_songs(&ar, &al);
    struct tm *tm = get_time();
    int ph = asher_moon_phase(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min) & 7;
    struct mp3entry *id3 = np_track();
    bool on = id3 && (audio_status() & AUDIO_STATUS_PLAY);
    volume_size(0, &size, &fr);
    if (!v2) glow_from_art();
    memcpy(aui_fb, bg(), sizeof(backdrop));
    aui_topbar();
    /* six panels */
    static const short box[6][4] = { {8,36,148,84}, {164,36,148,84}, {8,126,96,56}, {112,126,96,56}, {216,126,96,56}, {8,188,304,46} };
    for (int i = 0; i < 6; i++)
    {
        const short *q = box[i];
        if (v2)
        {
            cut_shade(q[0], q[1], q[2], q[3], 9, 110, 0x081028);
            cut_line(q[0], q[1], q[2], q[3], 9, i == 0 || i == 5 ? CY : 0x2f86a8);
        }
        else o_round(q[0], q[1], q[2], q[3], 12, 0x2c1a13, 0x1e120d);
    }
    unsigned hi = v2 ? YE : EMB, lo = v2 ? 0x8fb0dc : DIM, tx = v2 ? 0xffffff : CRM, tr = v2 ? 0x22345a : 0x4a362c;
    /* battery: twenty little cells */
    if (v2) for (int i = 0; i < 20; i++) aui_fill(18 + i * 6 + (i / 5) * 2, 100, 4, 11, i * 5 < bat ? hi : tr);
    else { o_round(20, 104, 124, 6, 3, tr, tr); if (bat > 2) o_round(20, 104, bat * 124 / 100, 6, 3, hi, hi); }
    /* storage */
    int used = size ? (int)((unsigned long long)(size - fr) * 128 / size) : 0;
    if (v2) { aui_fill(174, 100, 128, 11, tr); aui_fill(174, 100, used, 11, CY); for (int k = 8; k < 128; k += 8) aui_fill(174 + k, 100, 1, 11, 0x081028); }
    else { o_round(176, 104, 124, 6, 3, tr, tr); if (used > 2) o_round(176, 104, used * 124 / 128, 6, 3, hi, hi); }
    moon_now(290, 209, 13, ph, v2 ? 0xe8fbff : CRM, v2 ? 0x22345a : 0x3a281f);
    if (on)
    {
        long len = id3->length ? (long)id3->length : 1, el = MIN(np_elapsed(id3), len);
        int w = (int)(250LL * el / len);
        aui_fill(18, 227, 250, 2, tr); aui_fill(18, 227, w, 2, hi);
    }
    aui_present();
    char b[48], c[24];
    aui_text(AF_SMALLR, 18, 40, lo, "BATTERY", 100, 0);
    snprintf(b, sizeof(b), "%d%%", bat);
    if (v2) aui_text(AF_TITLE, 18, 62, tx, b, 130, 0); else aui_text(AF_BIG, 20, 66, tx, b, 130, 0);
    if (charger_inserted()) aui_text(AF_SMALLR, 146, 40, hi, charge_held() ? "HOLDING" : bat >= 100 ? "FULL" : "CHARGING", 80, 2);
    aui_text(AF_SMALLR, 174, 40, lo, "STORAGE", 90, 0);
    gb(c, sizeof(c), fr);
    aui_text(v2 ? AF_BIG : AF_BIG, 174, 57, tx, c, 90, 0);
    { char t[16]; gb(t, sizeof(t), size); snprintf(b, sizeof(b), "GB free of %s", t); }
    aui_text(AF_SMALLR, 174, 79, lo, b, 130, 0);
    static const char *const nm[3] = { "SONGS", "ARTISTS", "ALBUMS" };
    int v[3] = { ns, ar, al };
    for (int i = 0; i < 3; i++)
    {
        int cx = 56 + i * 104;
        if (v[i]) commas(b, sizeof(b), v[i]); else strlcpy(b, "--", sizeof(b));
        aui_text(AF_BIG, cx, 131, tx, b, 88, 1);
        aui_text(AF_SMALLR, cx, 157, lo, nm[i], 88, 1);
    }
    aui_text(AF_SMALLR, 18, 192, lo, on ? "NOW PLAYING" : "THE MOON TONIGHT", 200, 0);
    if (on)
    {
        snprintf(b, sizeof(b), "%s", aui_song_title(id3));
        aui_marquee(AF_SMALL, 18, 207, tx, b, 250);
    }
    else aui_text(AF_MED, 18, 207, tx, moons[ph], 250, 0);
    aui_topbar_text("Stats");
    aui_update();
}

/* ------------------------------------------------ connected to a computer ----
 * Nothing here reads the drive: it belongs to the computer right now. */
struct usb_look { unsigned line, dim, c1, c2, text, sub; };
static void usb_look(struct usb_look *k)
{
    static const struct usb_look v1 = { 0xe9ecff, 0x262a55, 0x7b5cff, 0x2fb4ff, 0xffffff, 0xaab0da },
        v2 = { 0xe8fbff, 0x1d3157, CY, YE, 0xffffff, 0x9fc0ea },
        noc = { CRM, 0x43291e, EMB, 0xffd9b8, CRM, DIM };
    *k = XT == XT_V2 ? v2 : XT == XT_NOC ? noc : v1;
}
#define UY 60                                              /* the moving strip */
#define UH 72
#define UX 96
#define UW 116
/* little packets running between the two, some each way */
static void usb_stream(const struct usb_look *k, long t)
{
    static const signed char lane[7][3] = { {8,3,0}, {17,-2,40}, {26,4,75}, {35,-3,20}, {44,2,90}, {53,-4,55}, {62,3,10} };
    for (int l = 0; l < 7; l++)
    {
        int v = lane[l][1], y = UY + lane[l][0];
        for (int x = 98; x < 208; x += 4) aui_fill(x, y + 1, 1, 1, k->dim);
        for (int n = 0; n < 3; n++)
        {
            int p = (int)((t * (v < 0 ? -v : v) / 5 + lane[l][2] + n * 44) % 132);
            int x = v > 0 ? 214 - p : 82 + p, len = 8 + ((l * 7 + n * 5) % 4) * 5;
            for (int i = 0; i < len; i++)                  /* a tail that fades out */
            {
                int xx = v > 0 ? x + i : x - i;
                if (xx < 98 || xx > 207) continue;
                int f = 256 - i * 220 / len;
                aui_fill(xx, y, 1, 4, i < 2 ? k->line : mix(XT == XT_NOC ? 0x1a0f0a : 0x0c0d22, mix(k->c1, k->c2, (xx - 98) * 256 / 110), f));
            }
        }
    }
}
static void usb_draw(bool full, bool ej, int pct)
{
    static bool said;                      /* "Safe to unplug" is already up */
    struct usb_look k;
    usb_look(&k);
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    bool safe = ej && pct >= 990;
    static int shown;                      /* keep the battery up to date */
    int now = battery_level() * 2 + charge_held();
    if (full) said = false;
    if (now != shown) { shown = now; full = true; }
    if (safe && !said) { full = true; said = true; }
    if (full)
    {
        memcpy(aui_fb, bg(), sizeof(backdrop));
        mask_draw(ic_pod, 46, 72, 36, UY, k.line, 256, 1);
        mask_draw(ic_pc, 76, 68, 216, UY + 3, k.line, 256, 1);
    }
    else for (int y = UY; y < UY + UH; y++)
        memcpy(&aui_fb[y * LCD_WIDTH + UX], &bg()[y * LCD_WIDTH + UX], UW * sizeof(fb_data));
    if (!ej) usb_stream(&k, current_tick);
    else
    {
        int w = pct * 108 / 1000;
        x_round(98, UY + 32, 110, 8, 3, k.dim, k.dim);
        if (w > 3) x_round(99, UY + 33, w, 6, 2, k.c1, k.c2);
        if (safe)                          /* a tick over the bar */
        {
            o_round(137, UY + 20, 32, 32, 16, k.c2, k.c1);
            aui_aa_line16(145 * 16, (UY + 36) * 16, 151 * 16, (UY + 42) * 16, 48, 0x101018);
            aui_aa_line16(151 * 16, (UY + 42) * 16, 162 * 16, (UY + 30) * 16, 48, 0x101018);
        }
    }
    if (!full)
    {
        lcd_bitmap_part(aui_fb, UX, UY, STRIDE_MAIN(LCD_WIDTH, LCD_HEIGHT), UX, UY, UW, UH);
        lcd_update_rect(UX, UY, UW, UH);
        return;
    }
    int bat = battery_level(), bw = 96, bx = 112, by = 188;
    if (XT == XT_V2)
    {
        cut_line(10, 10, 300, 220, 14, 0x2f86a8);
        aui_fill(10, 60, 3, 30, YE); aui_fill(307, 150, 3, 30, CY);
        for (int i = 0; i < 10; i++) aui_fill(bx + i * 10, by, 7, 9, i * 10 < bat ? CY : k.dim);
    }
    else
    {
        o_round(bx, by, bw, 9, 4, k.dim, k.dim);
        if (bat > 4) o_round(bx, by, bat * bw / 100, 9, 4, k.c1, k.c2);
    }
    lcd_bitmap(aui_fb, 0, 0, LCD_WIDTH, LCD_HEIGHT);
    /* no title: the picture says it's connected */
    if (ej) aui_text(AF_BIG, 160, 150, k.text, safe ? "Safe to unplug" : "Almost done", 292, 1);
    else aui_text(AF_SMALL, 160, 154, k.text, "Eject before you unplug", 292, 1);
    char b[24];
    charge_words(b, sizeof(b));
    aui_text(AF_SMALLR, 160, 202, k.sub, b, 200, 1);
    lcd_update();
}
static bool mine(void) { return asher_layout == 0; }       /* the other looks have their own */
bool x_usbs_on(void) { return mine() || ORIG(bool (*)(void), t_usbon)(); }
void x_usbs_draw(bool full)
{
    if (mine()) { usb_draw(full, false, 0); return; }
    usb_words = true;
    ORIG(void (*)(bool), t_usbdraw)(full);
    usb_words = false;
}
void x_usbs_eject(bool full, int pct)
{
    if (mine()) usb_draw(full, true, pct); else ORIG(void (*)(bool, int), t_usbej)(full, pct);
}

/* ------------------------------------------------ Settings > Theme ---- */
#define SAVE "/.rockbox/asher/theme2.txt"
static const char *o_font[7], *o_file, *o_name;
static const char *const n_font[2][7] = {
    { "20-ChakraPetch-Bold", "16-ChakraPetch-Bold", "14-ChakraPetch-SemiBold", "13-ChakraPetch-SemiBold", "20-Asher-Retro", "10-Asher-Retro", "26-Orbitron-Black" },
    { "20-NunitoSans-Bold", "16-NunitoSans-Bold", "14-NunitoSans-Bold", "13-NunitoSans-SemiBold", "20-Asher-Retro", "10-Asher-Retro", "46-NunitoSans-Light" } };
static const char *const n_file[2] = { "retrov2", "nocturne" }, *const n_name[2] = { "Retro V2", "Nocturne" };

static bool have(int n)                    /* its files are on the iPod */
{
    char p[96];
    snprintf(p, sizeof(p), "/.rockbox/asher/themes/%s.cfg", n_file[n - 1]);
    if (!file_exists(p)) return false;
    snprintf(p, sizeof(p), "/.rockbox/fonts/%s.fnt", n_font[n - 1][0]);
    return file_exists(p);
}
static void use(int n)
{
    xt_sel = n;
    for (int i = 0; i < 7; i++) font_names[i] = n ? n_font[n - 1][i] : o_font[i];
    theme_files[0] = n ? n_file[n - 1] : o_file;
    theme_names[0] = n ? n_name[n - 1] : o_name;
    static unsigned chev;                  /* the grey of a list's > marks */
    if (!chev) chev = list_chevron;
    list_chevron = n == XT_V2 ? 0x5a8fc0 : n == XT_NOC ? 0x8a6f60 : chev;
    xfonts[0x98 / 4] = -1;                 /* the fonts have to be looked at again */
}
static int pick(int v)
{
    int n = v >= 5 ? v - 4 : 0;
    if (n && !have(n)) { splashf(HZ * 2, "That theme's files aren't on the iPod"); return 0; }
    use(n);
    int fd = open(SAVE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { char c = '0' + n; write(fd, &c, 1); close(fd); }
    return pick_theme(n ? 0 : v);
}
static int which(void) { return XT ? 4 + XT : asher_layout; }

ASHER_CHOICE(ti0, "Retro", pick, 0, which, 0);
ASHER_CHOICE(ti1, "Retro V2", pick, 5, which, 5);
ASHER_CHOICE(ti2, "Nocturne", pick, 6, which, 6);
ASHER_CHOICE(ti3, "Original", pick, 1, which, 1);
ASHER_CHOICE(ti4, "Dark", pick, 2, which, 2);
ASHER_CHOICE(ti5, "Modern", pick, 3, which, 3);
ASHER_CHOICE(ti6, "MoonPod", pick, 4, which, 4);
static const struct menu_item_ex *const ti[7] = { &ti0, &ti1, &ti2, &ti3, &ti4, &ti5, &ti6 };

void themes_start(void)
{
    for (int i = 0; i < 7; i++) o_font[i] = font_names[i];
    o_file = theme_files[0];
    o_name = theme_names[0];
    theme_menu_item.flags = 0x7010;
    *(const void **)((char *)&theme_menu_item + 4) = ti;
    char c = 0;
    int fd = open(SAVE, O_RDONLY);
    if (fd >= 0) { if (read(fd, &c, 1) != 1) c = 0; close(fd); }
    int n = c == '1' ? XT_V2 : c == '2' ? XT_NOC : XT_NONE;
    if (n && have(n)) use(n);
}
