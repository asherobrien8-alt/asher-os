/* Taylor OS (built with -DTAYLOR only): the Hello Kitty theme. Its pictures
 * are files on the iPod (/.rockbox/asher/ui/k_*.asi, f3d_bubble.atf); none of
 * them are in the source. Like Mirage and Nocturne it is Retro to the
 * firmware, and everything that looks different is drawn here. */
#include "ext.h"
#include "ext_int.h"
#include "playlist.h"

#define PINK  0xff2c8b
#define DEEP  0xc5006a
#define INK   0x5c0a35
#define INK2  0x8c2a5c
#define BLUSH 0xffc6e6
#define WHITE 0xffffff

/* ---- pictures ---- */
enum { K_MUSIC, K_SETTINGS, K_STATS, K_PLAY, K_CURSOR, K_DISC, K_JEWEL, K_ERR, K_SLEEP, K_WAVE, K_CANDO, K_START, K_COUNT };
static const char *const files[K_COUNT] = { "music", "settings", "stats", "play", "cursor", "disc", "jewel", "errkitty", "sleep", "wave", "youcan", "start" };
struct pic { short w, h; const fb_data *px; const unsigned char *a; };
static struct pic pics[K_COUNT];
static unsigned char pool[200 * 1024] __attribute__((aligned(4)));
static struct { int h, first, n, aw; unsigned short ox[96]; unsigned char w[96], adv[96]; const unsigned char *pl; } bub;
static unsigned char bub_px[56 * 1024];
static bool loaded;

static void load(void)
{
    char p[64];
    unsigned char hd[12];
    size_t at = 0;
    if (loaded) return;
    loaded = true;
    for (int i = 0; i < K_COUNT; i++)
    {
        snprintf(p, sizeof(p), "/.rockbox/asher/ui/k_%s.asi", files[i]);
        int fd = open(p, O_RDONLY);
        if (fd < 0) continue;
        if (read(fd, hd, 8) == 8 && !memcmp(hd, "ASI1", 4))
        {
            int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;
            size_t n = (size_t)w * h * 3;
            if (w > 0 && h > 0 && w <= 200 && h <= 200 && at + n <= sizeof(pool) && read(fd, pool + at, n) == (ssize_t)n)
            {
                pics[i].px = (const fb_data *)(pool + at);
                pics[i].a = pool + at + w * h * 2;
                pics[i].w = w; pics[i].h = h;
                at = (at + n + 3) & ~3;
            }
        }
        close(fd);
    }
    int fd = open("/.rockbox/asher/ui/f3d_bubble.atf", O_RDONLY);
    if (fd < 0) return;
    if (read(fd, hd, 8) == 8 && !memcmp(hd, "ATF1", 4) && hd[6] <= 96)
    {
        unsigned char m[4];
        bool ok = true;
        for (int i = 0; i < hd[6] && ok; i++)
        {
            ok = read(fd, m, 4) == 4;
            bub.ox[i] = m[0] | m[1] << 8; bub.w[i] = m[2]; bub.adv[i] = m[3];
        }
        if (ok && read(fd, m, 2) == 2)
        {
            bub.aw = m[0] | m[1] << 8; bub.first = hd[5]; bub.n = hd[6];
            size_t n = (size_t)bub.aw * hd[4] * 3;
            if (n <= sizeof(bub_px) && read(fd, bub_px, n) == (ssize_t)n) { bub.pl = bub_px; bub.h = hd[4]; }
        }
    }
    close(fd);
}
bool kit_files(void) { return file_exists("/.rockbox/asher/ui/k_music.asi") && file_exists("/.rockbox/fonts/19-Jersey10.fnt"); }

static inline void dot(fb_data *p, unsigned c, int a)      /* a 0..255 */
{
    unsigned d = *p, r = (d >> 11) << 3, g = ((d >> 5) & 63) << 2, b = (d & 31) << 3;
    if (a >= 250) { *p = FB_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255); return; }
    r += (((int)((c >> 16) & 255) - (int)r) * a) >> 8;
    g += (((int)((c >> 8) & 255) - (int)g) * a) >> 8;
    b += (((int)(c & 255) - (int)b) * a) >> 8;
    *p = FB_RGBPACK(r, g, b);
}
static inline unsigned wide16(fb_data d) { return ((d >> 11) << 19) | (((d >> 5) & 63) << 10) | ((d & 31) << 3); }
static void put(fb_data *to, int id, int x, int y)
{
    const struct pic *k = &pics[id];
    for (int j = 0; j < k->h; j++)
    {
        if (y + j < 0 || y + j >= LCD_HEIGHT) continue;
        const fb_data *s = k->px + j * k->w;
        const unsigned char *a = k->a + j * k->w;
        fb_data *p = &to[(y + j) * LCD_WIDTH + x];
        for (int i = 0; i < k->w; i++)
        {
            if (!a[i] || x + i < 0 || x + i >= LCD_WIDTH) continue;
            if (a[i] > 247) p[i] = s[i]; else dot(p + i, wide16(s[i]), a[i]);
        }
    }
}
static void put_mid(int id, int cx, int cy) { put(aui_fb, id, cx - pics[id].w / 2, cy - pics[id].h / 2); }
/* the disc, turned by 'ang' of 256 */
static void disc(int cx, int cy, int ang)
{
    const struct pic *k = &pics[K_DISC];
    if (!k->px) return;
    int s = isin(ang), c = icos(ang), sh = 14;               /* 14-bit sines */
    int half = k->w * 8;                                     /* 1/16 dots */
    for (int j = 0; j < k->h; j++)
    {
        int v = 2 * j + 1 - k->h;
        fb_data *p = &aui_fb[(cy - k->h / 2 + j) * LCD_WIDTH + cx - k->w / 2];
        int u = 1 - k->w, sx = (u * c + v * s) >> 1, sy = (v * c - u * s) >> 1;
        for (int i = 0; i < k->w; i++, p++, sx += c, sy -= s)
        {
            int x = ((sx >> (sh - 4)) + half) >> 4, y = ((sy >> (sh - 4)) + half) >> 4;
            if (x < 0 || y < 0 || x >= k->w || y >= k->h) continue;
            int n = y * k->w + x, a = k->a[n];
            if (a > 247) *p = k->px[n]; else if (a > 6) dot(p, wide16(k->px[n]), a);
        }
    }
}

/* ---- lettering ---- */
static bool plain_ascii(const char *s) { for (; *s; s++) if ((unsigned char)*s >= 0x7f || (unsigned char)*s < 32) return false; return true; }
bool kit_bubble(int font, const char *s) { load(); return (font == AF_BIG || font == AF_MED) && bub.pl && s && plain_ascii(s); }
int kit_bub_h(void) { return bub.h; }
static int gl(char c) { int i = (unsigned char)c - bub.first; return i < 0 || i >= bub.n ? '?' - bub.first : i; }
int kit_bub_w(const char *s)
{
    int w = 0, ex = 0;
    for (; *s; s++) { int g = gl(*s); w += bub.adv[g]; ex = bub.w[g] - bub.adv[g]; }
    return w + MAX(0, ex);
}
/* white letters with an outline: pink on the light background, dark on a picked row */
void kit_bub_draw(int x, int y, unsigned line, const char *s, int maxw)
{
    int end = maxw > 0 ? x + maxw : LCD_WIDTH;
    char cut[128];
    if (maxw > 0 && kit_bub_w(s) > maxw)                     /* too long: cut it off with dots */
    {
        strlcpy(cut, s, sizeof(cut) - 3);
        int n = strlen(cut);
        do { strcpy(cut + n, "..."); } while (kit_bub_w(cut) > maxw && --n > 0);
        s = cut;
    }
    const unsigned col[3] = { line, 0xff8cc4, WHITE };
    for (; *s; s++)
    {
        int g = gl(*s);
        if (x + bub.w[g] > end + 2) break;
        for (int p = 0; p < 3; p++)
            for (int j = 0; j < bub.h; j++)
            {
                if (y + j < 0 || y + j >= LCD_HEIGHT) continue;
                const unsigned char *a = bub.pl + (p * bub.h + j) * bub.aw + bub.ox[g];
                fb_data *d = &lcd_fb[(y + j) * LCD_WIDTH + x];
                for (int i = 0; i < bub.w[g]; i++) if (a[i] > 6 && x + i >= 0 && x + i < LCD_WIDTH) dot(d + i, col[p], a[i]);
            }
        x += bub.adv[g];
    }
}
/* the firmware writes for a dark screen: on pink, light words turn dark */
unsigned kit_ink(int x, int y, unsigned rgb)
{
    int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255, l = (r * 2 + g * 5 + b) >> 3, lo = 255 * 8, hi = 0;
    for (int i = 0; i < 6; i++)
    {
        unsigned d = lcd_fb[MIN(LCD_HEIGHT - 1, MAX(0, y + 2 + i * 2)) * LCD_WIDTH + MIN(LCD_WIDTH - 1, MAX(0, x - 3))];
        int m = ((d >> 11) << 3) * 2 + (((d >> 5) & 63) << 2) * 5 + ((d & 31) << 3);
        lo = MIN(lo, m); hi = MAX(hi, m);
    }
    int under = (lo + hi) >> 4;
    if (under > 145 && l > 105) return l > 200 ? INK : INK2;
    if (under < 110 && l < 105) return WHITE;
    return rgb;
}
/* the pixel letters: f = AF_SMALL (16) or the big clock ones (24); straight onto the screen */
static int vt_font(bool big) { return big ? aui_fonts[AF_RETRO] : aui_font(AF_RETRO_S); }
static int vt_w(bool big, const char *s) { int w, h; font_getstringsize((const unsigned char *)s, &w, &h, vt_font(big)); return w; }
enum { L, C, R, LIT = 8, BIGF = 16 };
static void vt(int x, int y, unsigned c, const char *s, int maxw, int how)
{
    char b[96];
    bool big = how & BIGF;
    if (!s || !*s) return;
    strlcpy(b, s, sizeof(b));
    int n = strlen(b), w;
    while ((w = vt_w(big, b)) > maxw && n > 0)
    {
        do n--; while (n > 0 && (b[n] & 0xc0) == 0x80);
        b[n] = 0;
    }
    if ((how & 3) == C) x -= w / 2; else if ((how & 3) == R) x -= w;
    if (!big) y += 2;
    lcd_set_viewport(NULL);
    lcd_setfont(vt_font(big));
    lcd_set_drawmode(DRMODE_FG);
    for (int i = how & LIT ? 0 : 1; i < 2; i++)
    {
        unsigned k = !i && (how & LIT) ? (c == WHITE ? 0xa8005a : WHITE) : c;
        lcd_set_foreground(LCD_RGBPACK((k >> 16) & 255, (k >> 8) & 255, k & 255));
        lcd_putsxy(x + !i, y + !i, (const unsigned char *)b);
    }
    lcd_set_drawmode(DRMODE_SOLID);
}

/* ---- shapes ---- */
static void box(int x, int y, int w, int h, unsigned top, unsigned bot, unsigned edge)     /* pixel-style: cut corners */
{
    aui_fill(x + 2, y, w - 4, h, edge); aui_fill(x, y + 2, w, h - 4, edge); aui_fill(x + 1, y + 1, w - 2, h - 2, edge);
    aui_vgrad(x + 2, y + 2, w - 4, h - 4, top, bot);
}
static bool in_heart(int x, int y, int r)                  /* r: half its width; (x2 + y2 - 1)^3 <= x2 y3 */
{
    int s = r * 7 / 8;
    y = r / 8 - y;
    long long a = x * x + y * y - s * s;
    return a * a * a <= (long long)x * x * y * y * y * s;
}
/* from 'full' down it's c1, above it c2 */
static void heart(int cx, int cy, int r, int full, unsigned c1, unsigned c2)
{
    for (int y = -r; y <= r * 9 / 8; y++)
        for (int x = -r; x <= r; x++)
        {
            int in = 0;                                      /* 4 looks at each dot: smooth edges */
            for (int q = 0; q < 4; q++) in += in_heart(4 * x + (q & 1) * 2, 4 * y + (q >> 1) * 2, 4 * r);
            if (in && cy + y >= 0 && cy + y < LCD_HEIGHT) dot(&aui_fb[(cy + y) * LCD_WIDTH + cx + x], cy + y >= full ? c1 : c2, in * 63);
        }
}
static void tiny_heart(int x, int y, unsigned c)
{
    static const unsigned char m[6] = { 0x6c, 0xfe, 0xfe, 0x7c, 0x38, 0x10 };
    for (int j = 0; j < 6; j++) for (int i = 0; i < 7; i++) if (m[j] & (0x80 >> i)) aui_fill(x + i, y + j, 1, 1, c);
}
static void plus(int x, int y) { aui_fill(x, y + 2, 5, 1, 0xffd2e6); aui_fill(x + 2, y, 1, 5, 0xffd2e6); }
static void battery(int x, int y, int pct, unsigned line, unsigned bar)
{
    aui_fill(x, y, 25, 1, line); aui_fill(x, y + 11, 25, 1, line); aui_fill(x, y, 1, 12, line); aui_fill(x + 24, y, 1, 12, line);
    aui_fill(x + 25, y + 3, 1, 6, line);
    int n = (MAX(0, pct) * 21 + 50) / 100;
    for (int i = 0; i < n; i++) if (i % 5 != 4 && i < 20) aui_fill(x + 3 + i, y + 3, 1, 6, bar);
}

/* ---- top bar ---- */
extern void kit_sign(int x, int y, unsigned c);              /* charging: a bolt, or a plug while it's held */
void kit_bar(void)
{
    int st = bar_play_state();
    load();
    aui_fill(0, 0, LCD_WIDTH, 29, PINK);
    aui_fill(0, 29, LCD_WIDTH, 1, DEEP);
    int x = 10;
    if (st == 1) { aui_fill(x, 9, 3, 11, WHITE); aui_fill(x + 5, 9, 3, 11, WHITE); x += 16; }
    else if (st) { for (int i = 0; i < 8; i++) aui_fill(x + i, 9 + i * 5 / 8, 1, 11 - 2 * (i * 5 / 8), WHITE); x += 16; }
    if (button_hold())
    {
        aui_fill(x + 2, 9, 5, 1, WHITE); aui_fill(x + 1, 10, 2, 4, WHITE); aui_fill(x + 6, 10, 2, 4, WHITE);
        aui_fill(x, 13, 9, 7, WHITE); aui_fill(x + 4, 15, 1, 3, PINK);
    }
    else if (sleep_on) corner_mark(x - 2, 9, WHITE);
    tiny_heart(92, 12, WHITE); plus(78, 6); plus(106, 19);
    tiny_heart(222, 12, WHITE);
    battery(286, 9, battery_level(), WHITE, 0xffd2e6);
    if (charger_inserted()) kit_sign(243, 10, WHITE);
}
static char *clock_str(char *b, size_t n)                    /* "3:47" and, apart from it, "PM" */
{
    aui_time_str(b, n);
    char *sp = strchr(b, ' ');
    if (sp) *sp++ = 0;
    return sp;
}
void kit_bar_text(const char *title)
{
    char b[24], c[12];
    char *pm = clock_str(b, sizeof(b));
    if (title && *title)
    {
        int st = bar_play_state();
        vt(160, 6, WHITE, title, 112, C | LIT);
        vt(st || button_hold() || sleep_on ? 28 : 10, 6, WHITE, b, 48, L | LIT);
    }
    else
    {
        int w = vt_w(true, b), p = pm ? vt_w(false, pm) + 2 : 0, x = 161 - (w + p) / 2;
        vt(x, 3, WHITE, b, 90, L | LIT | BIGF);
        if (pm) vt(x + w + 2, 9, WHITE, pm, 30, L | LIT);
    }
    snprintf(c, sizeof(c), "%d%%", battery_level());
    vt(283, 6, WHITE, c, 40, R | LIT);
}

/* ---- main screen ---- */
void kit_home(int sel)
{
    static const char *const names[4] = { "Music", "Settings", "Info", "Now Playing" };
    load();
    aui_background(true);
    kit_bar();
    for (int i = 0; i < 4; i++)
    {
        int bx = i & 1 ? 192 : 44, by = i & 2 ? 214 : 109;
        put_mid(i, bx + 49, by - 43);
        if (i == sel) box(bx, by, 100, 22, 0xff79bd, DEEP, 0x7b6994); else box(bx, by, 100, 22, 0xffd2e6, 0xf679b4, 0x7b6994);
        aui_fill(bx + 3, by + 3, 94, 1, i == sel ? 0xffa5d5 : WHITE);
        aui_fill(bx + 3, by + 4, 94, 9, i == sel ? PINK : 0xffa5d5);
        aui_fill(bx + 4, by + 5, 2, 2, WHITE);
    }
    put(aui_fb, K_CURSOR, (sel & 1 ? 192 : 44) + 74, (sel & 2 ? 214 : 109) - 36);
    aui_present();
    for (int i = 0; i < 4; i++) vt((i & 1 ? 192 : 44) + 50, (i & 2 ? 214 : 109) + 3, i == sel ? WHITE : DEEP, names[i], 94, C | LIT);
    kit_bar_text("");
    aui_update();
}

/* ---- the wave that shows how far the song is ---- */
static void wave(int x, int y, int w, int h, long pos, long len)
{
    const struct pic *k = &pics[K_WAVE];
    aui_round(x, y, w, h, h / 2, 0xeeaab4, 0xeeaab4);
    if (!k->px) return;
    int x0 = x + (w - k->w) / 2, y0 = y + (h - k->h) / 2, cut = len > 0 ? (int)((long long)k->w * MIN(pos, len) / len) : 0;
    for (int j = 0; j < k->h; j++)
        for (int i = 0; i < k->w; i++)
        {
            int a = k->a[j * k->w + i];
            if (a > 6) dot(&aui_fb[(y0 + j) * LCD_WIDTH + x0 + i], i < cut ? 0x1a0610 : 0xffeef6, a);
        }
    if (len > 0)                                             /* a heart rides along on it */
    {
        int hx = MIN(x0 + k->w - 2, MAX(x0 + 2, x0 + cut));
        heart(hx, y + h / 2 - 1, 8, 0, WHITE, WHITE);
        heart(hx, y + h / 2 - 1, 6, 0, PINK, PINK);
    }
}
static void mmss(char *b, size_t n, long ms)
{
    int s = MAX(0, ms) / 1000;
    if (s >= 3600) snprintf(b, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else snprintf(b, n, "%d:%02d", s / 60, s % 60);
}
static struct mp3entry *song_now(void) { struct mp3entry *i = np_track(); return i && (audio_status() & AUDIO_STATUS_PLAY) ? i : NULL; }

/* ---- Info ---- */
static void num(char *b, size_t n, int v) { if (v >= 1000) snprintf(b, n, "%d,%03d", v / 1000, v % 1000); else snprintf(b, n, "%d", v); }
extern void kit_moon(int cx, int cy, int r, unsigned lit, unsigned dark, const char **name);
extern unsigned kit_free10(void);                            /* free space, 1/10 GB */
void kit_info(void)
{
    char v[6][28], a[12], b[12];
    static const char *const nm[6] = { "Battery", "Time left", "Free space", "Songs", "Artists / Albums", "Shuffle" };
    int ar, al, ns = lib_songs(&ar, &al), left = battery_time();
    struct mp3entry *id3 = song_now();
    const char *moon = "";
    unsigned gb = kit_free10();
    load();
    if (charger_inserted()) charge_words(v[0], sizeof(v[0])); else snprintf(v[0], sizeof(v[0]), "%d%%", battery_level());
    if (left > 0 && !charger_inserted()) snprintf(v[1], sizeof(v[1]), "%dh %02dm", left / 60, left % 60); else strlcpy(v[1], "--", sizeof(v[1]));
    snprintf(v[2], sizeof(v[2]), "%u.%u GB", gb / 10, gb % 10);
    if (ns) num(v[3], sizeof(v[3]), ns); else strlcpy(v[3], "--", sizeof(v[3]));
    num(a, sizeof(a), ar); num(b, sizeof(b), al);
    if (ns) snprintf(v[4], sizeof(v[4]), "%s / %s", a, b); else strlcpy(v[4], "--", sizeof(v[4]));
    strlcpy(v[5], asher_shuffle_word(), sizeof(v[5]));
    aui_vgrad(0, 0, LCD_WIDTH, LCD_HEIGHT, 0xffaed5, 0xff91c5);
    kit_bar();
    box(14, 35, 96, 22, 0xff5cab, PINK, DEEP);
    box(14, 53, 200, 109, BLUSH, BLUSH, DEEP);
    for (int i = 1; i < 6; i++) aui_fill(20, 56 + i * 17, 188, 1, 0xff8dc5);
    kit_moon(203, 43, 7, WHITE, DEEP, &moon);
    box(219, 35, 100, 84, WHITE, WHITE, DEEP);
    put(aui_fb, K_SLEEP, 221, 37);
    put(aui_fb, K_CANDO, 238, 146);
    long len = id3 ? (long)id3->length : 0, el = id3 ? MIN(np_elapsed(id3), len) : 0;
    wave(16, 200, 196, 34, el, len);
    aui_present();
    vt(62, 37, WHITE, "my iPod", 90, C | LIT);
    vt(191, 36, DEEP, moon, 80, R);
    for (int i = 0; i < 6; i++) { vt(22, 56 + i * 17, INK, nm[i], 130, L); vt(206, 56 + i * 17, INK, v[i], 120, R); }
    if (id3)
    {
        char t[40];
        mmss(a, sizeof(a), el); mmss(b, sizeof(b), len);
        snprintf(t, sizeof(t), "%s / %s", a, b);
        aui_marquee(AF_SMALL, 18, 166, INK, aui_song_title(id3), 192);
        vt(18, 181, INK2, t, 190, L);
    }
    else vt(18, 172, INK2, "Nothing playing", 190, L);
    kit_bar_text("Info");
    aui_update();
}

/* ---- Now Playing ---- */
#define DX 262
#define DY 92
static long kit_pop_at;                    /* when a pop-up was last drawn */
static bool np_mine;                       /* what's on the screen is still ours */
void kit_shown(void) { np_mine = false; }
static void np_body(void)
{
    aui_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, 0xf9a5d0);
    aui_round(2, 3, 316, 234, 10, 0xe62c8b, 0xe62c8b);
    aui_round(4, 5, 312, 230, 8, 0xffa5d5, 0xffa5d5);
    aui_round(5, 6, 310, 228, 8, 0xf68dc5, 0xf679bd);
}
static void np_disc(int ang)
{
    int r = 51;
    for (int y = -r; y <= r; y++)                            /* what's behind it, then its ring */
    {
        int w = 0, yy = DY + y;
        while ((w + 1) * (w + 1) + y * y <= r * r) w++;
        aui_fill(DX - w, yy, 2 * w + 1, 1, 0xe62c8b);
    }
    aui_fill(DX - 1, DY - r + 2, 2, 1, 0xffa5d5);
    disc(DX, DY, ang);
    put(aui_fb, K_JEWEL, DX + 6, DY + 14);
}
static void note(int x, int y, unsigned c)
{
    aui_fill(x + 4, y, 9, 3, c); aui_fill(x + 4, y, 2, 13, c); aui_fill(x + 11, y, 2, 11, c);
    aui_fill(x + 1, y + 11, 5, 4, c); aui_fill(x + 8, y + 9, 5, 4, c);
}
static void key(int x, int w, int what, bool down)
{
    int y = 186, o = down ? 1 : 0;
    box(x, y, w, 35, down ? 0xe05aa0 : 0xff9ad0, down ? 0xe86aac : 0xff81c5, 0xd54494);
    if (!down) { aui_fill(x + 3, y + 2, w - 6, 1, 0xffd2e6); aui_fill(x + 3, y + 32, w - 6, 1, 0xd54494); }
    int cx = x + w / 2 + o, cy = y + 17 + o;
    if (what == 0) for (int i = 0; i < 6; i++) { aui_fill(cx - 7 + i, cy - i, 1, 2 * i + 1, 0x7a0840); aui_fill(cx + i, cy - i, 1, 2 * i + 1, 0x7a0840); }
    if (what == 1) { aui_fill(cx - 6, cy - 6, 4, 13, 0x7a0840); aui_fill(cx + 2, cy - 6, 4, 13, 0x7a0840); }
    if (what == 2) for (int i = 0; i < 6; i++) { aui_fill(cx - 6 + i, cy - 5 + i, 1, 11 - 2 * i, 0x7a0840); aui_fill(cx + 1 + i, cy - 5 + i, 1, 11 - 2 * i, 0x7a0840); }
    if (what == 3) for (int i = 0; i < 10; i++) aui_fill(cx - 4 + i, cy - 7 + i * 7 / 10, 1, 15 - 2 * (i * 7 / 10), 0x7a0840);
}
struct media { bool seeking; long pos; int step; long vol_until; int next_step; };
/* sp: the Now Playing screen's own variables (stub_np). Gives back how many
 * ticks until it wants to be drawn again */
int kit_np(const int *sp, long due)
{
    static int ang, was_key[8];
    static long spun;
    const struct media *m = (const void *)((const char *)sp + 180);
    struct mp3entry *id3 = sp[5] ? (struct mp3entry *)sp[6] : NULL;
    bool vol = sp[12], shuf = sp[21] < 0, paused = sp[23] & 1, going = id3 && !paused && !m->seeking;
    long pos = id3 ? sp[7] : 0, len = id3 ? sp[8] : 0;
    int k[8] = { pos / 1000, paused | shuf << 1 | vol << 2 | m->seeking << 3 | button_hold() << 4 | charger_inserted() << 5, battery_level(),
                 vol ? aui_volume_pct() : 0, (int)len, 0, len ? (int)((long long)pos * 88 / len) : 0, going };
    if (id3) for (const char *s = id3->path; *s; s++) k[5] = k[5] * 33 + *s;
    if (going)
    {
        long d = current_tick - spun;
        ang = (ang + MIN(40, MAX(0, d)) * 256 / (HZ * 4)) & 255;          /* once round in 4 s */
    }
    spun = current_tick;
    load();
    if (!due) np_mine = false;
    if (np_mine && !memcmp(k, was_key, sizeof(k)))    /* nothing new: only the disc turns */
    {
        if (!going || TIME_BEFORE(current_tick, kit_pop_at + HZ * 3 / 2)) return HZ / 4;     /* (don't paint over a pop-up) */
        np_disc(ang);
        lcd_set_viewport(NULL);
        lcd_bitmap_part(aui_fb, DX - 52, DY - 52, STRIDE_MAIN(LCD_WIDTH, LCD_HEIGHT), DX - 52, DY - 52, 104, 104);
        lcd_update_rect(DX - 52, DY - 52, 104, 104);
        return HZ / 8;
    }
    memcpy(was_key, k, sizeof(k));
    if (!np_mine) np_body();               /* else it's all still in aui_fb */
    np_disc(ang);
    aui_fill(9, 12, 200, 165, 0xe06aa8); aui_fill(10, 13, 198, 163, 0xffc0e0); aui_fill(11, 14, 197, 162, 0xff99cd);
    heart(110, 22, 6, 0, DEEP, DEEP); heart(110, 22, 5, 0, 0xff5cab, 0xff5cab);
    battery(175, 17, battery_level(), INK, INK);
    if (charger_inserted()) kit_sign(162, 18, INK);
    note(17, 37, INK); note(186, 37, INK);
    aui_fill(17, 59, 184, 2, 0xe62c8b);
    int tx = 20, tw = 182;
    if (id3 && aui_albumart_scaled(18, 67, 62))
    {
        aui_fill(17, 66, 64, 1, DEEP); aui_fill(17, 129, 64, 1, DEEP); aui_fill(17, 66, 1, 64, DEEP); aui_fill(80, 66, 1, 64, DEEP);
        tx = 87; tw = 114;
    }
    wave(14, 137, 190, 34, pos, len);
    for (int i = 0; i < 3; i++) { aui_round(9 + i * 66, 199, 9, 9, 4, 0xd54494, 0xd54494); aui_round(10 + i * 66, 200, 7, 7, 3, 0xffc6e6, 0xffc6e6); }
    key(24, 42, 0, m->seeking && m->step < 0); key(90, 42, id3 && !paused ? 1 : 3, false); key(156, 42, 2, m->seeking && m->step > 0);
    box(211, 186, 97, 35, 0xff9ad0, 0xff81c5, 0xd54494);
    aui_round(284, 194, 19, 19, 9, INK2, INK2); aui_round(285, 195, 17, 17, 8, 0xffe2f0, 0xffb3d6); aui_round(290, 200, 7, 7, 3, PINK, PINK); aui_fill(293, 203, 1, 1, WHITE);
    int vp = vol ? aui_volume_pct() : 0;
    if (vol) { aui_round(60, 50, 98, 6, 3, 0xffd2e6, 0xffd2e6); if (vp > 3) aui_round(60, 50, vp * 98 / 100, 6, 3, DEEP, PINK); }
    aui_present();
    char a[12], b[12], t[48];
    mmss(a, sizeof(a), pos); mmss(b, sizeof(b), len);
    snprintf(t, sizeof(t), "%s/%s", a, b);
    vt(17, 15, INK, t, 86, L);
    if (vol) snprintf(t, sizeof(t), "VOLUME %d%%", vp);
    else if (shuf) snprintf(t, sizeof(t), "SHUFFLE: %s", asher_shuffle_word());
    else strlcpy(t, m->seeking ? m->step < 0 ? "<< REWIND" : "FAST FORWARD >>" : id3 && paused ? "PAUSED" : "NOW PLAYING", sizeof(t));
    vt(109, vol ? 34 : 37, INK, t, 146, C);
    if (id3)
    {
        const char *ti = aui_song_title(id3), *ar = id3->artist, *al = id3->album;
        if (vt_w(false, ti) + 1 > tw) aui_marquee(AF_SMALL, tx, 72, INK, ti, tw); else vt(tx, 70, INK, ti, tw, L);
        if (ar && *ar) { if (vt_w(false, ar) > tw) aui_marquee(AF_SMALL, tx, 92, INK2, ar, tw); else vt(tx, 90, INK2, ar, tw, L); }
        if (al && *al) vt(tx, 110, INK2, al, tw, L);
        char n[MAX_PATH];
        const char *p = "";
        if (playlist_get_name(NULL, n, sizeof(n)))
        {
            int l = strlen(n);
            while (l > 1 && n[l - 1] == '/') n[--l] = 0;
            p = strrchr(n, '/'); p = p ? p + 1 : n;
            char *dt = strrchr(p, '.');
            if (dt && dt[1] == 'm' && dt[2] == '3') *dt = 0;
        }
        vt(217, 188, INK, "PLAYLIST:", 66, L);
        vt(217, 203, INK2, *p ? p : "Music", 66, L);
    }
    else vt(tx, 84, INK2, "Nothing playing", tw, L);
    aui_update();
    np_mine = true;
    return going ? HZ / 8 : HZ / 4;
}

/* ---- connected to a computer ---- */
void kit_usb(bool full, bool ej, int pct)
{
    static int shown = -1;
    int now = battery_level() * 2 + charge_held() + (ej && pct >= 990 ? 1000 : 0) + (ej ? 2000 : 0), cx = 160, cy = 92;
    bool safe = ej && pct >= 990;
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    if (now != shown) { shown = now; full = true; }
    if (full)
    {
        aui_vgrad(0, 0, LCD_WIDTH, LCD_HEIGHT, 0xffb3d9, 0xffdcec);
        aui_round(56, 192, 208, 14, 7, DEEP, DEEP); aui_round(57, 193, 206, 12, 6, WHITE, WHITE);
        int w = battery_level() * 202 / 100;
        if (w > 8) aui_round(59, 195, w, 8, 4, 0xff79bd, PINK);
    }
    aui_round(cx - 48, cy - 48, 96, 96, 48, WHITE, WHITE);
    if (ej) heart(cx, cy + 1, 32, cy + 34 - pct * 70 / 1000, PINK, 0xffc6e6);      /* fills up as it finishes */
    else
    {                                                        /* two beats, then a rest */
        int t = current_tick % (HZ * 5 / 4), b = t < 16 ? t : t < 32 ? 32 - t : t < 48 ? t - 32 : t < 64 ? 64 - t : 0;
        heart(cx, cy + 1, 28 + b / 3, 0, 0xff5cab, 0xff5cab);
    }
    if (safe)
    {
        aui_aa_line16(145 * 16, 92 * 16, 156 * 16, 103 * 16, 80, WHITE);
        aui_aa_line16(156 * 16, 103 * 16, 176 * 16, 80 * 16, 80, WHITE);
    }
    if (!full)
    {
        lcd_bitmap_part(aui_fb, cx - 48, cy - 48, STRIDE_MAIN(LCD_WIDTH, LCD_HEIGHT), cx - 48, cy - 48, 96, 96);
        lcd_update_rect(cx - 48, cy - 48, 96, 96);
        return;
    }
    lcd_bitmap(aui_fb, 0, 0, LCD_WIDTH, LCD_HEIGHT);
    char b[24];
    charge_words(b, sizeof(b));
    vt(160, 158, INK, ej ? safe ? "Safe to unplug" : "Almost done" : "Eject before you unplug", 292, C);
    vt(160, 210, INK2, b, 200, C);
    lcd_update();
}

/* ---- loading: a pink bar that fills, over what was on screen ---- */
void kit_loading(void)
{
    enum { W = 176, H = 40, X = (LCD_WIDTH - W) / 2, Y = 108 };
    fb_data *f = lcd_fb;
    int t = current_tick % (HZ * 6 / 5), n = t * (W - 20) / (HZ * 6 / 5);
    lcd_set_viewport(NULL);
    round_on(f, X, Y, W, H, 12, 0xffe2f0, DEEP);
    for (int y = Y + 12; y < Y + 28; y++)                    /* the pixel bar */
        for (int x = X + 8; x < X + W - 8; x++)
        {
            bool e = y < Y + 14 || y >= Y + 26 || x < X + 10 || x >= X + W - 10, corner = (y < Y + 14 || y >= Y + 26) && (x < X + 10 || x >= X + W - 10);
            if (corner) continue;
            unsigned c = e ? 0x1a0610 : x - X - 10 < n ? y < Y + 17 ? 0xff9ccf : PINK : WHITE;
            f[y * LCD_WIDTH + x] = FB_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255);
        }
    lcd_update_rect(X, Y, W, H);
}

/* ---- pop-ups: the letters above; for a real error Hello Kitty's own window ---- */
bool kit_error(const char *s)
{
    static const char *const bad[] = { "Can't", "can't", "Couldn't", "couldn't", "rror", "ailed", "damaged", "missing", "aren't on", "isn't on", "not found", "No such", "is full", "Not enough" };
    for (unsigned i = 0; i < ARRAYLEN(bad); i++) if (strstr(s, bad[i])) return true;
    return false;
}
void kit_pop(bool err)
{
    kit_pop_at = current_tick;
    int x = pop_x, y = pop_y, w = pop_w, h = pop_h, lh = bub.pl ? bub.h : 16;
    round_on(lcd_fb, x, y, w, h, 5, DEEP, DEEP);
    round_on(lcd_fb, x + 2, y + 2, w - 4, h - 4, 4, BLUSH, 0xffe2f0);
    int tx = x, tw = w, ty = y;
    if (err)
    {
        round_on(lcd_fb, x + 2, y + 2, w - 4, 20, 3, PINK, 0xff79bd);
        round_on(lcd_fb, x + w - 20, y + 4, 15, 15, 1, 0xe8433a, 0x7a0840);
        vt(x + 8, y + 4, WHITE, "System Error", 160, L | LIT);
        vt(x + w - 12, y + 4, WHITE, "X", 12, C);
        put(lcd_fb, K_ERR, x + 8, y + 22 + (h - 24 - pics[K_ERR].h) / 2);
        tx += 96; tw -= 100; ty += 22; h -= 22;
    }
    ty += (h - pop_n * (lh + 3)) / 2 + 1;
    for (int i = 0; i < pop_n; i++, ty += lh + 3)
    {
        if (bub.pl && plain_ascii(pop_line[i])) kit_bub_draw(tx + (tw - kit_bub_w(pop_line[i])) / 2, ty, DEEP, pop_line[i], tw);
        else vt(tx + tw / 2, ty, INK, pop_line[i], tw, C);
    }
}

/* ---- start-up with "click to start": her start button ---- */
void x_boot_draw(int steps)
{
    if (!XT || xt_sel != XT_KIT || !*(volatile char *)&by_button) { ORIG(void (*)(int), t_bootdraw)(steps); return; }
    load();
    asher_boot_logo();
    put(lcd_fb, K_START, (LCD_WIDTH - pics[K_START].w) / 2, 152 + (steps ? 2 : 0));
    lcd_update();
}
