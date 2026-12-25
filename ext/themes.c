/* Mirage (the wallpaper with smoked glass and white on top) and Nocturne (after the Nocturne app), the
 * Connected screens, and the Theme menu.
 * Both are Retro as far as the firmware knows (asher_layout 0); everything
 * that looks different comes from here. Colours never carry meaning on
 * their own: picked things also change shape or brightness. */
#include "ext.h"
#include "ext_int.h"
#include "gen.h"
#include "gen_words.h"

const short *const sin_tab = sin_t;
int xt_sel;

#define ICE  0x9cc0ff                      /* Mirage: bars and marks */
#define SNOW 0xf5f6fb                      /* picked things */
#define MIST 0xb4b9c8
#define INK  0x0d0e14
#define SMOKE 0x0c0d13
#define EMB  0xff9e5c
#define CRM  0xfff2e6
#define DIM  0xf5a56c                      /* Nocturne's fancy italic words */

static const struct aui_theme th[3] = {
    { false, true,  0x0d0e14, 0x12131b, 0xf5f6fb, MIST, ICE, 0x69718a, 0x50576e, 0xffffff, 0x1a1c26, 0x3a3e4c, false },
    { false, false, 0x0e0806, 0x0a0504, CRM, DIM, 0xffbe8c, 0xffb27a, 0xe8743a, CRM, 0x1f130f, 0x3a2820, false },
    { false, true,  0xffaed5, 0xff91c5, 0x5c0a35, 0x8c2a5c, 0xc2006b, 0xff3c9c, 0xc2006b, 0xffffff, 0xffc6e0, 0xff7dbd, false },     /* Hello Kitty */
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
static void o_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot);
/* a rounded sheet of glass over what's there: 'keep' of 256 stays, plus a
 * thin edge that catches the light at the top. edge 0 = none */
static void glass(int x, int y, int w, int h, int r, int keep, unsigned tint, unsigned edge)
{
    unsigned flat = FB_RGBPACK((tint >> 16) & 255, (tint >> 8) & 255, tint & 255);
    flat = ((flat | flat << 16) & 0x07e0f81f) * (32 - (keep >> 3));
    for (int j = 0; j < h; j++)
    {
        int dy = j < r ? 2 * (r - j) - 1 : j >= h - r ? 2 * (j - (h - r)) + 1 : 0;
        int yy = y + j, k2 = edge ? 200 - j * 130 / h : 0;
        if (yy < 0 || yy >= LCD_HEIGHT) continue;
        fb_data *p = &aui_fb[yy * LCD_WIDTH + x];
        for (int i = 0; i < w; i++, p++)
        {
            int dx = i < r ? 2 * (r - i) - 1 : i >= w - r ? 2 * (i - (w - r)) + 1 : 0, cov = 256, rim = 0;
            if (dx && dy)                  /* a corner: how far inside the curve, in 1/256 dots */
            {
                int in = (4 * r * r - dx * dx - dy * dy) * 64 / r;
                cov = MIN(256, MAX(0, in + 128));
                if (in < 256 + 128) rim = MIN(256, 384 - in);
            }
            else if (j == 0 || j == h - 1 || i == 0 || i == w - 1) rim = 256;
            if (!cov) continue;
            if (cov == 256 && !rim)
            {
                unsigned m = *p; m = (m | m << 16) & 0x07e0f81f;
                m = ((m * (keep >> 3) + flat) >> 5) & 0x07e0f81f; *p = m | m >> 16;
                continue;
            }
            blend(p, tint, (256 - keep) * cov >> 8);
            if (rim && k2) blend(p, edge, (rim * cov >> 8) * k2 >> 8);
        }
    }
}
#define NOEDGE 0x1000000
/* a solid rounded box with a thin edge, onto any picture the size of the screen; 'fill' dots of it in the first colour */
static void round_fill(fb_data *to, int x, int y, int w, int h, int r, int fill, unsigned c1, unsigned c2, unsigned edge)
{
    for (int j = 0; j < h; j++)
    {
        int dy = j < r ? 2 * (r - j) - 1 : j >= h - r ? 2 * (j - (h - r)) + 1 : 0;
        fb_data *p = &to[(y + j) * LCD_WIDTH + x];
        for (int i = 0; i < w; i++, p++)
        {
            int dx = i < r ? 2 * (r - i) - 1 : i >= w - r ? 2 * (i - (w - r)) + 1 : 0, cov = 256, rim = 0;
            if (dx && dy)
            {
                int in = (4 * r * r - dx * dx - dy * dy) * 64 / r;
                cov = MIN(256, MAX(0, in + 128));
                rim = in < 384 ? MIN(256, 384 - in) : 0;
            }
            else if (j == 0 || j == h - 1 || i == 0 || i == w - 1) rim = 256;
            unsigned c = i < fill ? c1 : c2;
            blend(p, rim && edge != NOEDGE ? mix(c, edge, rim) : c, cov);
        }
    }
}
void round_on(fb_data *to, int x, int y, int w, int h, int r, unsigned c, unsigned edge)
{ round_fill(to, x, y, w, h, r, w, c, c, edge); }
/* the battery: a pill with the number in it (drawn by battery_num() once the picture is up) */
#define BX 283
#define BY 7
/* next to it: a bolt while it charges, a plug while the charge limit holds it */
static void power_sign(int x, int y, unsigned c)
{
    static const unsigned char plug[9] = { 0x24, 0x24, 0x7e, 0x7e, 0x7e, 0x3c, 0x18, 0x18, 0x18 }, spark[9] = { 0x0c, 0x18, 0x18, 0x30, 0x7e, 0x0c, 0x18, 0x18, 0x30 };
    const unsigned char *m = charge_held() ? plug : spark;
    for (int j = 0; j < 9; j++) for (int i = 0; i < 8; i++) if (m[j] & (0x80 >> i)) aui_fill(x + i, y + j, 1, 1, c);
}
static void battery_pill(int bat, unsigned full, unsigned empty)
{
    unsigned c = bat <= 20 ? 0xffc14d : full;
    round_fill(aui_fb, BX, BY, 29, 15, 5, bat >= 98 ? 29 : MAX(2, bat * 29 / 100), c, empty, NOEDGE);
    aui_fill(BX + 30, BY + 5, 2, 5, bat >= 98 ? c : empty);
}
/* darker towards an edge of the screen, so words can be read over a picture */
static void shade(int y0, int y1, int k0, int k1)
{
    for (int y = y0; y < y1; y++)
    {
        int k = k0 + (k1 - k0) * (y - y0) / (y1 - y0);     /* 0..32 stays */
        fb_data *p = &aui_fb[y * LCD_WIDTH];
        for (int x = 0; x < LCD_WIDTH; x++, p++)
        {
            unsigned d = *p, m = (d | d << 16) & 0x07e0f81f;
            m = (m * k >> 5) & 0x07e0f81f;
            *p = m | m >> 16;
        }
    }
}
static void o_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot)
{ ORIG(void (*)(int, int, int, int, int, unsigned, unsigned), t_round)(x, y, w, h, r, top, bot); }

/* ---- the backdrop behind lists, settings and so on ---- */
static fb_data backdrop[LCD_WIDTH * LCD_HEIGHT];
static unsigned glow = EMB, made_glow;
static int made;                           /* 1 + the theme the backdrop is for */

static void make_v2(void)                  /* until there's a wallpaper: charcoal, a little light from above */
{
    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            int r = 13, g = 14, b = 20, dx = x - 230, dy = y + 30, d = 90000 - (dx * dx + dy * dy);
            if (d > 0) { d = d / 90 * (d / 90) >> 10; r += d * 24 >> 10; g += d * 28 >> 10; b += d * 46 >> 10; }
            backdrop[y * LCD_WIDTH + x] = dith(r, g, b, x, y);
        }
}
/* the wallpaper as frosted glass: it stays behind the lists, stats and
 * settings too. aui_fb holds the wallpaper when this is called */
static void frost(void)
{
    static unsigned was;
    static unsigned char c[31][41][3];
    unsigned k = 1;
    for (int i = 0; i < 96; i++) k = k * 31 + aui_fb[(i * 797 + 111) % (LCD_WIDTH * LCD_HEIGHT)];
    if (made == 1 + XT && k == was) return;
    was = k;
    for (int j = 0; j < 31; j++)
        for (int i = 0; i < 41; i++)
        {
            int r = 0, g = 0, b = 0;
            for (int v = 0; v < 4; v++)    /* 16 dots out of the 16 x 16 around each point */
                for (int u = 0; u < 4; u++)
                {
                    int x = MIN(LCD_WIDTH - 1, MAX(0, i * 8 - 6 + u * 4)), y = MIN(LCD_HEIGHT - 1, MAX(0, j * 8 - 6 + v * 4));
                    unsigned d = aui_fb[y * LCD_WIDTH + x];
                    r += d >> 11; g += (d >> 5) & 63; b += d & 31;
                }
            r = r / 2; g = g / 4; b = b / 2;                       /* 0..248 */
            int l = (r * 2 + g * 5 + b) >> 3, most = l > 110 ? 110 * 256 / l : 256;   /* bright ones are held back */
            c[j][i][0] = 9 + (r * 100 >> 8) * most / 256; c[j][i][1] = 9 + (g * 100 >> 8) * most / 256; c[j][i][2] = 13 + (b * 100 >> 8) * most / 256;
        }
    for (int y = 0; y < LCD_HEIGHT; y++)
    {
        int j = y >> 3, fy = y & 7;
        for (int i = 0; i < 40; i++)
        {
            int e[3], q[3];
            for (int n = 0; n < 3; n++)
            {
                int l = c[j][i][n] * (8 - fy) + c[j + 1][i][n] * fy, r = c[j][i + 1][n] * (8 - fy) + c[j + 1][i + 1][n] * fy;
                e[n] = l * 8; q[n] = r - l;
            }
            for (int x = i * 8; x < i * 8 + 8; x++)
            {
                backdrop[y * LCD_WIDTH + x] = dith(e[0] >> 6, e[1] >> 6, e[2] >> 6, x, y);
                e[0] += q[0]; e[1] += q[1]; e[2] += q[2];
            }
        }
    }
    made = 1 + XT;
}
/* the settings menus draw over a picture of their own: give them ours */
void x_backdrop(fb_data *b)
{
    if (b && XT == XT_V2 && made == 1 + XT_V2) b = backdrop;
    ORIG(void (*)(fb_data *), t_backdrop)(b);
}
static void make_noc(unsigned c)
{
    int cr = (c >> 16) & 255, cg = (c >> 8) & 255, cb = c & 255;
    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++)
        {
            int top = y < 170 ? (170 - y) * (170 - y) >> 8 : 0;      /* light from above, as in the app */
            int r = 17 + (cr * top >> 10), g = 10 + (cg * top >> 10), b = 8 + (cb * top >> 10), dx = x - 262, dy = y - 62, d = 74000 - (dx * dx + dy * dy);
            if (d > 0) { d = d / 74 * (d / 74) >> 10; d = d * d >> 10; r += d * cr * 5 >> 14; g += d * cg * 5 >> 14; b += d * cb * 5 >> 14; }
            dx = x + 30; dy = y - 270; d = 40000 - (dx * dx + dy * dy);
            if (d > 0) { d = d / 40 * (d / 40) >> 10; r += d * cr >> 14; g += d * cg >> 14; b += d * cb >> 14; }
            backdrop[y * LCD_WIDTH + x] = dith(r, g, b, x, y);
        }
}
static void make_kit(void)
{
    for (int y = 0; y < LCD_HEIGHT; y++)
        for (int x = 0; x < LCD_WIDTH; x++) backdrop[y * LCD_WIDTH + x] = dith(255, 174 - y * 29 / LCD_HEIGHT, 211 - y * 16 / LCD_HEIGHT, x, y);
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
        if (XT == XT_V2) make_v2(); else if (XT == XT_NOC) make_noc(glow); else if (KIT) make_kit(); else make_v1();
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
/* and in Mirage they turn to smoke */
static unsigned smoke(unsigned c)
{
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    if (b < r + 12 || b < g || b > 0x68) return c;
    int l = (r * 2 + g * 3 + b * 2) / 7;
    return ((unsigned)l << 16) | ((unsigned)(l + 1) << 8) | (l + 8);
}
static unsigned pinkish(unsigned c)        /* Hello Kitty: dark panels turn light pink, brighter blues hot pink */
{
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255, l = (r * 2 + g * 5 + b) >> 3;
    if (r >= b) return c;                  /* pink already (or grey) */
    if (b - r < 60 || l < 50) return mix(0xffe6f3, 0xffb6da, MIN(256, l * 2));
    return l > 170 ? 0xffd2e8 : 0xff4a9f;
}
void x_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot)
{
    if (KIT)
    {
        if (x == 6 && r == 9 && h > 24) o_round(x, y, w, h, 9, 0xff3c9c, 0xc2006b);
        else o_round(x, y, w, h, r, pinkish(top), pinkish(bot));
        return;
    }
    if (XT && x == 6 && r == 9 && h > 24)                   /* the picked row of a list */
    {
        if (XT == XT_V2)
        {
            glass(x, y, w, h, 12, 96, 0x79819b, 0xffffff);
        }
        else
        {
            o_round(x, y, w, h, 10, 0x4a2c1f, 0x33201a);
            o_round(x + 5, y + h / 2 - 8, 3, 16, 1, EMB, EMB);
        }
        return;
    }
    if (XT == XT_NOC) { top = warm(top); bot = warm(bot); }
    if (XT == XT_V2) { top = smoke(top); bot = smoke(bot); }
    o_round(x, y, w, h, r, top, bot);
}
/* the 3D letters are Retro's: V2 gets a big plain one, Nocturne its own bold */
static int face(int f)
{
    if (!XT) return f;
    if (KIT) return f == AF_RETRO ? AF_TITLE : f >= AF_RETRO_S && f != AF_TITLE ? AF_SMALL : f;
    if (f == AF_RETRO) return XT == XT_V2 ? AF_TITLE : AF_BIG;
    return f == AF_RETRO_S || f == AF_RETRO_T ? AF_SMALL : f;
}
static int raw_w(int f, const char *t);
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
    if (XT == XT_NOC && font == AF_SMALLR && rgb != EMB && rgb != DIM)     /* the firmware's cool greys */
    {
        int r = (rgb >> 16) & 255, b = rgb & 255;
        if (b + 6 >= r && r < 0xf4) rgb = r < 0x70 ? 0x9a6443 : DIM;
    }
    char hold[24];
    if (s && s[0] == 'C' && charge_held() && (!strncmp(s, "Charging", 8) || !strncmp(s, "Charged", 7)))
    {
        charge_words(hold, sizeof(hold));
        s = hold;
    }
    if (KIT && s && *s)
    {
        int w = kit_bubble(font, s) ? kit_bub_w(s) : 0;
        int x0 = x;
        if (align) { int tw = w ? w : raw_w(face(font), s); if (maxw > 0 && tw > maxw) tw = maxw; x0 -= align == 1 ? tw / 2 : tw; }
        unsigned ink = kit_ink(x0, y, rgb);
        if (w) { kit_bub_draw(x0, y, ink == 0xffffff ? 0x7a0840 : 0xc2006b, s, maxw); return; }
        rgb = ink;
    }
    ORIG(void (*)(int, int, int, unsigned, const char *, int, int), t_text)(face(font), x, y, rgb, s, maxw, align);
}
int x_text_w(int font, const char *s)
{
    if (KIT && kit_bubble(font, s)) return kit_bub_w(s);
    return ORIG(int (*)(int, const char *), t_textw)(face(font), s);
}
int x_font_h(int font)
{
    if (KIT && (font == AF_BIG || font == AF_MED) && kit_bub_h()) return kit_bub_h();
    return ORIG(int (*)(int), t_fonth)(face(font)); }

/* no cover: a drawn note instead of the old glossy picture */
/* Nocturne's look: a thick word and, next to it, a fancy one in the other colour */
static int asc(int f) { return f == AF_TITLE ? 37 : f == AF_BIG ? 14 : f == AF_MED ? 11 : f == AF_SMALLR ? 13 : 10; }
static void raw(int f, int x, int y, unsigned c, const char *t, int w)
{ ORIG(void (*)(int, int, int, unsigned, const char *, int, int), t_text)(f, x, y, c, t, w, 0); }
static int raw_w(int f, const char *t) { return ORIG(int (*)(int, const char *), t_textw)(f, t); }
/* the large fancy words are pictures: they go in before aui_present(), next to where text 'a' will be */
static void word(int n, int x, int y, int f, const char *a, unsigned c)
{ mask_draw(words[n].m, words[n].w, WORD_H, x + raw_w(f, a) + 4, y + asc(f) - WORD_BASE, c, 256, 1); }
static void pair(int x, int y, int f1, unsigned c1, const char *a, int f2, unsigned c2, const char *b, bool mid)
{
    int gap = f1 == AF_TITLE || f1 == AF_BIG ? 6 : 5, w1 = raw_w(f1, a), w2 = raw_w(f2, b);
    if (mid) x -= (w1 + gap + w2) / 2;
    raw(f1, x, y, c1, a, w1 + 2);
    raw(f2, x + w1 + gap, y + asc(f1) - asc(f2), c2, b, w2 + 4);
}
bool x_sprite_c(int id, int cx, int cy)
{
    if (XT && id == SPR_NOTE)
    {
        if (KIT) mask_draw(ic_music, 34, 34, cx - 17, cy - 17, 0xc5006a, 256, 1);
        else if (XT == XT_V2) mask_draw(ic_music, 34, 34, cx - 17, cy - 17, MIST, 256, 1);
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
/* the charging sign: two bars while the charge limit has it paused */
void x_bolt(void (*rect)(int, int, int, int, unsigned), int x, int y)
{
    if (!charge_held()) { ORIG(void (*)(void (*)(int, int, int, int, unsigned), int, int), t_bolt)(rect, x, y); return; }
    rect(x - 1, y - 1, 9, 10, 0x101010);
    rect(x, y, 2, 8, 0xffffff); rect(x + 5, y, 2, 8, 0xffffff);
}

void x_topbar(void)
{
    if (!XT) { ORIG(void (*)(void), t_bar)(); return; }
    if (KIT) { kit_bar(); return; }
    int bat = battery_level(), st = bar_play_state();
    bool ch = charger_inserted(), lock = button_hold();
    if (XT == XT_V2)
    {
        shade(0, 34, 10, 32);
        if (bat >= 0) battery_pill(bat, 0xffffff, 0x8d92a2);
        int x = BX - 11;
        if (ch) { power_sign(x - 1, 10, SNOW); x -= 6; } else x += 1;
        x -= 9;
        if (st) { glyph_play(x, 9, st == 1, SNOW); x -= 15; }
        if (lock) { glyph_lock(x, 9, SNOW, INK); x -= 15; }
        if (sleep_on) corner_mark(x - 2, 8, SNOW);
        return;
    }
    if (bat >= 0) battery_pill(bat, CRM, 0x9c7f6e);
    int x = BX - 11;
    if (ch) { power_sign(x - 1, 10, EMB); x -= 6; } else x += 1;
    x -= 9;
    if (st) { glyph_play(x, 9, st == 1, EMB); x -= 15; }
    if (lock) { glyph_lock(x, 9, EMB, 0x1a100c); x -= 15; }
    if (sleep_on) corner_mark(x - 2, 8, EMB);
}
static const char *const dayl[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const mons[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

void x_topbar_text(const char *title)
{
    if (!XT) { ORIG(void (*)(const char *), t_bartext)(title); return; }
    if (KIT) { kit_bar_text(title); return; }
    char b[32];
    int bat = battery_level();
    aui_time_str(b, sizeof(b));
    if (XT == XT_V2)
    {
        int th = aui_font_h(AF_SMALL);
        aui_text(AF_SMALL, 10, (30 - th) / 2, 0xffffff, b, 90, 0);
        if (title && *title) aui_text(AF_MED, 158, (30 - aui_font_h(AF_MED)) / 2, 0xffffff, title, 126, 1);
        if (bat >= 0) { snprintf(b, sizeof(b), "%d", bat); aui_text(AF_SMALL, BX + 14, BY + (16 - th) / 2, INK, b, 40, 1); }
        return;
    }
    if (!home_bar) aui_text(AF_SMALL, 12, (30 - aui_font_h(AF_SMALL)) / 2, CRM, b, 84, 0);
    if (title && *title)
    {
        char t[64];
        strlcpy(t, title, sizeof(t));
        char *sp = strrchr(t, ' ');
        if (sp) *sp++ = 0;
        if (sp && *sp && raw_w(AF_MED, t) + raw_w(AF_SMALLR, sp) + 5 <= 140) pair(158, 9, AF_MED, CRM, t, AF_SMALLR, EMB, sp, true);
        else aui_text(AF_MED, 158, 9, CRM, title, 140, 1);
    }
    if (bat >= 0) { snprintf(b, sizeof(b), "%d", bat); aui_text(AF_SMALL, BX + 15, BY + 2, 0x24110a, b, 40, 1); }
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
static void home_v2(int sel)               /* the wallpaper gets the screen; everything else is a strip of glass */
{
    static const unsigned char *const ic[4] = { ic_music, ic_settings, ic_stats, ic_play };
    aui_background(true);
    frost();
    aui_topbar();
    shade(100, 150, 32, 13); shade(150, LCD_HEIGHT, 13, 9);
    glass(10, 174, 300, 56, 20, 136, SMOKE, 0xc9cede);
    for (int i = 0; i < 4; i++)
    {
        int cx = 49 + i * 74, cy = 202;
        if (i == sel) o_round(cx - 32, cy - 23, 64, 46, 15, 0xffffff, 0xe3e7f1);
        mask_draw(ic[i], 34, 34, cx - 17, cy - 17, i == sel ? INK : SNOW, i == sel ? 256 : 215, 1);
    }
    char sub[72];
    int ar, al, ns = lib_songs(&ar, &al);
    struct mp3entry *id3 = np_track();
    bool on = id3 && (audio_status() & AUDIO_STATUS_PLAY);
    if (sel == 0 && ns) { char c[16]; commas(c, sizeof(c), ns); snprintf(sub, sizeof(sub), "%s songs", c); }
    else if (sel == 0) strlcpy(sub, "Your library", sizeof(sub));
    else if (sel == 1) strlcpy(sub, "Sound, theme and more", sizeof(sub));
    else if (sel == 2) snprintf(sub, sizeof(sub), "Battery %d%%", battery_level());
    else strlcpy(sub, on ? aui_song_title(id3) : "Nothing playing", sizeof(sub));
    aui_present();
    aui_text(AF_TITLE, 18, 124, 0xffffff, items[sel], 284, 0);
    if (sel == 3 && on) aui_marquee(AF_SMALL, 18, 151, 0xe4e7f0, sub, 280);
    else aui_text(AF_SMALL, 18, 151, 0xe4e7f0, sub, 280, 0);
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
    char b[40];
    struct tm *tm = get_time();
    aui_time_str(b, sizeof(b));
    char *sp = strchr(b, ' ');
    if (sp) { *sp++ = 0; word(*sp == 'A' || *sp == 'a' ? W_AM : W_PM, 18, 32, AF_TITLE, b, EMB); }
    word(W_PLAYING, 26, 116 + 3 * 29 + 6, AF_BIG, "Now", sel == 3 ? EMB : 0xb87850);
    aui_present();
    raw(AF_TITLE, 18, 32, CRM, b, 170);
    snprintf(b, sizeof(b), "%s %d", mons[tm->tm_mon % 12], tm->tm_mday);
    pair(20, 87, AF_MED, CRM, dayl[tm->tm_wday % 7], AF_SMALLR, EMB, b, false);
    int ar, al, ns = lib_songs(&ar, &al);
    for (int i = 0; i < 4; i++)
    {
        int y = 116 + i * 29 + 6;
        unsigned c = i == sel ? CRM : 0xc4afa0;
        if (i == 3) { raw(AF_BIG, 26, y, c, "Now", 60); continue; }
        b[0] = 0;
        if (i == sel)                      /* the one you're on says a little more */
        {
            if (i == 0 && ns) { char n[16]; commas(n, sizeof(n), ns); snprintf(b, sizeof(b), "%s songs", n); }
            else if (i == 0) strlcpy(b, "your library", sizeof(b));
            else if (i == 1) strlcpy(b, "your way", sizeof(b));
            else snprintf(b, sizeof(b), "%d%% battery", battery_level());
        }
        if (b[0]) pair(26, y, AF_BIG, c, items[i], AF_SMALLR, EMB, b, false); else raw(AF_BIG, 26, y, c, items[i], 146);
    }
    if (on)
    {
        aui_marquee(AF_SMALL, ax, ay + as + 8, CRM, aui_song_title(id3), as);
        aui_text(AF_SMALLR, ax, ay + as + 23, EMB, id3->artist ? id3->artist : "", as, 0);
    }
    aui_topbar_text("");
    home_bar = false;
    aui_update();
}
int x_home_draw(int sel)
{
    home_song = song_mark();
    if (!XT) return 0;
    if (KIT) kit_home(sel); else if (XT == XT_V2) home_v2(sel); else home_noc(sel);
    return 1;
}
bool x_home_woke(void)                     /* also when the song changes, and for Nocturne's bar */
{
    static long next;
    bool r = aui_woke();
    charge_save();
    skip_log();
    if (charge_news()) { splashf(HZ * 5 / 2, "Charging paused"); r = true; }
    if (XT && song_mark() != home_song) r = true;
    if (XT == XT_NOC && (audio_status() & (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE)) == AUDIO_STATUS_PLAY
        && (!next || TIME_AFTER(current_tick, next))) { next = current_tick + 2 * HZ; r = true; }
    return r;
}

/* ---- Now Playing's backdrop ---- */
void x_np_bg(fb_data *dst, const fb_data *src, size_t n)
{
    if (!XT || KIT) { memcpy(dst, src, n); return; }
    if (XT == XT_V2)
    {
        for (int y = 0; y < LCD_HEIGHT; y++)               /* the cover's colours, dark */
        {
            int keep = 130 - y * 40 / LCD_HEIGHT;
            for (int x = 0; x < LCD_WIDTH; x++)
            {
                unsigned d = src[y * LCD_WIDTH + x];
                dst[y * LCD_WIDTH + x] = dith(((d >> 11) << 3) * keep / 256 + 9, (((d >> 5) & 63) << 2) * keep / 256 + 9, ((d & 31) << 3) * keep / 256 + 13, x, y);
            }
        }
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
    if (KIT) { kit_info(); return; }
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
            glass(q[0], q[1], q[2], q[3], 14, 136, SMOKE, 0xc9cede);
        }
        else o_round(q[0], q[1], q[2], q[3], 12, 0x2c1a13, 0x1e120d);
    }
    unsigned hi = v2 ? ICE : EMB, lo = v2 ? MIST : DIM, tx = v2 ? 0xffffff : CRM, tr = v2 ? 0x3a3e4c : 0x4a362c;
    { o_round(20, 104, 124, 6, 3, tr, tr); if (bat > 2) o_round(20, 104, bat * 124 / 100, 6, 3, hi, hi); }
    /* storage */
    int used = size ? (int)((unsigned long long)(size - fr) * 128 / size) : 0;
    { o_round(176, 104, 124, 6, 3, tr, tr); if (used > 2) o_round(176, 104, used * 124 / 128, 6, 3, hi, hi); }
    moon_now(290, 209, 13, ph, v2 ? SNOW : CRM, v2 ? 0x3a3e4c : 0x3a281f);
    if (on)
    {
        long len = id3->length ? (long)id3->length : 1, el = MIN(np_elapsed(id3), len);
        int w = (int)(250LL * el / len);
        aui_fill(18, 227, 250, 2, tr); aui_fill(18, 227, w, 2, hi);
    }
    char b[48], c[24];
    gb(c, sizeof(c), fr);
    if (!v2)
    {
        snprintf(b, sizeof(b), "%d", bat);
        word(W_PCT, 19, 56, AF_TITLE, b, EMB); word(W_GBFREE, 174, 61, AF_BIG, c, EMB);
    }
    aui_present();
    const int up = v2 ? 43 : 40;
    aui_text(AF_SMALLR, 18, up, lo, v2 ? "BATTERY" : "Battery", 100, 0);
    snprintf(b, sizeof(b), "%d%%", bat);
    if (v2) aui_text(AF_TITLE, 18, 60, tx, b, 130, 0);
    else { snprintf(b, sizeof(b), "%d", bat); raw(AF_TITLE, 19, 56, tx, b, 110); }
    if (charger_inserted()) aui_text(AF_SMALLR, 146, up, hi, charge_held() ? v2 ? "HOLDING" : "holding" : bat >= 100 ? v2 ? "FULL" : "full" : v2 ? "CHARGING" : "charging", 80, 2);
    aui_text(AF_SMALLR, 174, up, lo, v2 ? "STORAGE" : "Storage", 90, 0);
    if (v2) aui_text(AF_BIG, 174, 60, tx, c, 90, 0); else raw(AF_BIG, 174, 61, tx, c, 60);
    { char t[16]; gb(t, sizeof(t), size); snprintf(b, sizeof(b), v2 ? "GB free of %s" : "out of %s", t); }
    aui_text(AF_SMALLR, 174, 80, lo, b, 130, 0);
    static const char *const nm[2][3] = { { "songs", "artists", "albums" }, { "SONGS", "ARTISTS", "ALBUMS" } };
    int v[3] = { ns, ar, al };
    for (int i = 0; i < 3; i++)
    {
        int cx = 56 + i * 104;
        if (v[i]) commas(b, sizeof(b), v[i]); else strlcpy(b, "--", sizeof(b));
        aui_text(AF_BIG, cx, v2 ? 131 : 136, tx, b, 88, 1);
        aui_text(AF_SMALLR, cx, 157, lo, nm[v2][i], 88, 1);
    }
    aui_text(AF_SMALLR, 18, v2 ? 194 : 189, lo, on ? v2 ? "NOW PLAYING" : "Now playing" : v2 ? "THE MOON TONIGHT" : "The moon tonight", 200, 0);
    if (on)
    {
        snprintf(b, sizeof(b), "%s", aui_song_title(id3));
        aui_marquee(AF_SMALL, 18, v2 ? 209 : 207, tx, b, 250);
    }
    else aui_text(AF_MED, 18, 207, tx, moons[ph], 250, 0);
    aui_topbar_text(v2 ? "Stats" : "Your Stats");
    aui_update();
}

/* ------------------------------------------------ connected to a computer ----
 * Nothing here reads the drive: it belongs to the computer right now. */
struct usb_look { unsigned line, dim, c1, c2, text, sub; };
static void usb_look(struct usb_look *k)
{
    static const struct usb_look v1 = { 0xe9ecff, 0x262a55, 0x7b5cff, 0x2fb4ff, 0xffffff, 0xaab0da },
        v2 = { SNOW, 0x3a3e4c, 0x6f9bf0, 0xd6e4ff, 0xffffff, MIST },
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
                aui_fill(xx, y, 1, 4, i < 2 ? k->line : mix(XT == XT_NOC ? 0x1a0f0a : XT == XT_V2 ? 0x12131b : 0x0c0d22, mix(k->c1, k->c2, (xx - 98) * 256 / 110), f));
            }
        }
    }
}
static void usb_draw(bool full, bool ej, int pct)
{
    static bool said;                      /* "Safe to unplug" is already up */
    if (KIT) { kit_usb(full, ej, pct); return; }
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
    o_round(bx, by, bw, 9, 4, k.dim, k.dim);
    if (bat > 4) o_round(bx, by, bat * bw / 100, 9, 4, k.c1, k.c2);
    const char *ejw = safe ? "Safe" : "Almost";
    int ejn = safe ? W_UNPLUG : W_DONE, ejx = 0;
    if (ej && XT == XT_NOC) { ejx = 160 - (raw_w(AF_BIG, ejw) + 4 + words[ejn].w) / 2; word(ejn, ejx, 150, AF_BIG, ejw, EMB); }
    lcd_bitmap(aui_fb, 0, 0, LCD_WIDTH, LCD_HEIGHT);
    /* no title: the picture says it's connected */
    if (XT == XT_NOC)
    {
        if (ej) raw(AF_BIG, ejx, 150, CRM, ejw, 90);
        else pair(160, 152, AF_MED, CRM, "Eject", AF_SMALLR, EMB, "before you unplug", true);
    }
    else if (ej) aui_text(AF_BIG, 160, 150, k.text, safe ? "Safe to unplug" : "Almost done", 292, 1);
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
    live_ok = false;                       /* a long song name must stop sliding: it would draw over this */
    if (mine()) { usb_draw(full, false, 0); return; }
    usb_words = true;
    ORIG(void (*)(bool), t_usbdraw)(full);
    usb_words = false;
}
void x_usbs_eject(bool full, int pct)
{
    live_ok = false;
    if (mine()) usb_draw(full, true, pct); else ORIG(void (*)(bool, int), t_usbej)(full, pct);
}

/* ------------------------------------------------ Settings > Theme ---- */
#define SAVE "/.rockbox/asher/theme2.txt"
static const char *o_font[7], *o_file, *o_name;
static const char *const n_font[3][7] = {
    { "20-Figtree-Bold", "16-Figtree-Bold", "14-Figtree-SemiBold", "13-Figtree-Medium", "20-Asher-Retro", "10-Asher-Retro", "29-Figtree-Bold" },
    { "19-ArchivoBlack", "15-ArchivoBlack", "13-Archivo-Bold", "16-Fraunces-Italic", "20-Asher-Retro", "10-Asher-Retro", "50-ArchivoBlack" },
    { "18-PixelifyCrisp", "18-PixelifyCrisp", "19-Jersey10", "19-Jersey10", "27-Jersey15", "19-Jersey10", "27-Jersey15" } };
static const char *const n_file[3] = { "retrov2", "nocturne", "kitty" }, *const n_name[3] = { "Mirage", "Nocturne", "Hello Kitty" };

static bool have(int n)                    /* its files are on the iPod */
{
    char p[96];
    snprintf(p, sizeof(p), "/.rockbox/asher/themes/%s.cfg", n_file[n - 1]);
    if (!file_exists(p)) return false;
#ifdef TAYLOR
    if (n == XT_KIT) return kit_files();
#endif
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
    list_chevron = n == XT_V2 ? 0x868b9a : n == XT_NOC ? 0x8a6f60 : n == XT_KIT ? 0xc2006b : chev;
#ifdef TAYLOR
    list_tick = n == XT_KIT ? 0xc00d : 0x0c3f;     /* the tick in the settings lists (RGB565) */
#endif
    pop_fonts();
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
ASHER_CHOICE(ti1, "Mirage", pick, 5, which, 5);
ASHER_CHOICE(ti2, "Nocturne", pick, 6, which, 6);
ASHER_CHOICE(ti3, "Original", pick, 1, which, 1);
ASHER_CHOICE(ti4, "Dark", pick, 2, which, 2);
ASHER_CHOICE(ti5, "Modern", pick, 3, which, 3);
ASHER_CHOICE(ti6, "MoonPod", pick, 4, which, 4);
#ifdef TAYLOR
ASHER_CHOICE(ti7, "Hello Kitty", pick, 7, which, 7);
static const struct menu_item_ex *const ti[8] = { &ti7, &ti0, &ti1, &ti2, &ti3, &ti4, &ti5, &ti6 };
#else
static const struct menu_item_ex *const ti[7] = { &ti0, &ti1, &ti2, &ti3, &ti4, &ti5, &ti6 };
#endif

void themes_start(void)
{
    for (int i = 0; i < 7; i++) o_font[i] = font_names[i];
    o_file = theme_files[0];
    o_name = theme_names[0];
    theme_menu_item.flags = 0x10 | ARRAYLEN(ti) << 12;
    *(const void **)((char *)&theme_menu_item + 4) = ti;
#ifdef TAYLOR
    char c = '3';                          /* hers until she picks another */
#else
    char c = 0;
#endif
    int fd = open(SAVE, O_RDONLY);
    if (fd >= 0) { if (read(fd, &c, 1) != 1) c = 0; close(fd); }
    int n = c == '1' ? XT_V2 : c == '2' ? XT_NOC : c == '3' && ARRAYLEN(ti) == 8 ? XT_KIT : XT_NONE;
    if (n && have(n)) use(n); else { pop_fonts(); xfonts[0x98 / 4] = -1; }
}

#ifdef TAYLOR
/* ---- what kitty.c needs from here ---- */
void kit_sign(int x, int y, unsigned c) { power_sign(x, y, c); }
void kit_moon(int cx, int cy, int r, unsigned lit, unsigned dark, const char **name)
{
    struct tm *tm = get_time();
    int ph = asher_moon_phase(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min) & 7;
    moon_now(cx, cy, r, ph, lit, dark);
    *name = moons[ph];
}
unsigned kit_free10(void)
{
    unsigned long long size = 0, fr = 0;
    volume_size(0, &size, &fr);
    return (unsigned)(fr * 10 / 1048576);
}
int kit_np_(const int *sp, long due) { return KIT ? kit_np(sp, due) : 0; }
void x_sm_card(int x, int y, int w, int h, unsigned *fg, unsigned *sub)
{
    ORIG(void (*)(int, int, int, int, unsigned *, unsigned *), t_smcard)(x, y, w, h, fg, sub);
    if (KIT) { *fg = 0x5c0a35; *sub = 0x8c2a5c; }
}
#endif
