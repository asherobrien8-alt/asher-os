/* Loading screens.
 *  - opening something from the main screen: the Stats animation, once
 *    through at its own speed. If the thing is still loading after that, the
 *    same animation carries on until its first screen is there.
 *  - anything else: straight away a small panel over what was already on
 *    screen, with a knot that keeps tying itself */
#include "ext.h"
#include "ext_int.h"

#define KW     104                         /* the knot's box */
#define KH     70
#define PTS    176

struct look { unsigned bg, edge, c1, c2, text; int cut; };
static void look_now(struct look *k)
{
    static const struct look v1 = { 0x0b0d22, 0x6a57e6, 0x7b5cff, 0x39b6ff, 0xffffff, 0 },
        v2  = { 0x060a1a, 0x35e6ff, 0x35e6ff, 0xf6ff3c, 0xf6ff3c, 10 },
        noc = { 0x1a100c, 0x3a2820, 0xff9e5c, 0xfff2e6, 0xfff2e6, 0 },
        orig = { 0xffffff, 0xb9bdc6, 0x1b67d4, 0x8ec3fa, 0x000000, 0 },
        dark = { 0x15161a, 0x3a3c42, 0x4f9cf0, 0xffffff, 0xffffff, 0 },
        modern = { 0xffffff, 0xe5e5ea, 0xfa2346, 0x0a84ff, 0x1c1c1e, 0 },
        moon = { 0x231d3d, 0xece4cf, 0xece4cf, 0x8a82a6, 0xece4cf, 0 };
    static const struct look *const by_style[] = { &v1, &orig, &dark, &modern, &moon };
    *k = XT == XT_V2 ? v2 : XT == XT_NOC ? noc : *by_style[MIN((unsigned)aui_style(), 4)];
}

static void knot(int x0, int y0, long t, const struct look *k)
{
    static unsigned char zb[KW * KH];
    memset(zb, 0, sizeof(zb));
    int a = t * 5 / 4, b = t * 2 / 3, sa = isin(a), ca = icos(a), sb = isin(b), cb = icos(b);
    int fat = 74 + (isin(t * 2) >> 9);     /* it breathes */
    for (int i = 0; i < PTS; i++)
    {
        int u = i * 256 / PTS;             /* a trefoil: 2 around, 3 through */
        int r = 128 + (icos(3 * u) * fat >> 14);
        int x = icos(2 * u) * r >> 14, y = isin(2 * u) * r >> 14, z = isin(3 * u) * fat >> 14;
        int y1 = (y * ca - z * sa) >> 14, z1 = (y * sa + z * ca) >> 14;
        int x2 = (x * cb + z1 * sb) >> 14, z2 = (z1 * cb - x * sb) >> 14;
        int d = 560 - z2;                  /* a little perspective */
        int sx = KW / 2 + x2 * 118 / d, sy = KH / 2 + y1 * 86 / d;
        int s = z2 > 70 ? 5 : z2 > 0 ? 4 : z2 > -90 ? 3 : 2;
        int depth = MIN(255, MAX(1, (z2 + 230) * 255 / 460));
        int run = (i * 256 / PTS - t * 5) & 255;                    /* the light running along it */
        unsigned c = mix(k->c1, k->c2, run < 128 ? run * 2 : (255 - run) * 2);
        c = mix(k->bg, c, 70 + depth * 186 / 255);
        fb_data v = LCD_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255);
        for (int j = sy - s / 2; j < sy - s / 2 + s; j++)
            for (int q = sx - s / 2; q < sx - s / 2 + s; q++)
                if (q >= 0 && q < KW && j >= 0 && j < KH && zb[j * KW + q] <= depth)
                {
                    zb[j * KW + q] = depth;
                    aui_fb[(y0 + j) * LCD_WIDTH + x0 + q] = v;
                }
    }
}

static void panel(const char *text, const char *sub)
{
    struct look k;
    look_now(&k);
    int w = 148, h = KH + 20 + (text ? 18 : 0) + (sub ? 15 : 0);
    int tw = text ? aui_text_w(AF_SMALL, text) + 28 : 0, sw = sub ? aui_text_w(AF_SMALLR, sub) + 28 : 0;
    w = MIN(300, MAX(w, MAX(tw, sw)));
    int x = (LCD_WIDTH - w) / 2, y = (LCD_HEIGHT - h) / 2 + 8;
    if (k.cut) { cut_box(x, y, w, h, k.cut, k.bg, k.bg); cut_line(x, y, w, h, k.cut, k.edge); }
    else
    {
        int r = aui_style() == STY_MOON ? 0 : 14;
        ORIG(void (*)(int, int, int, int, int, unsigned, unsigned), t_round)(x, y, w, h, r, k.edge, k.edge);
        ORIG(void (*)(int, int, int, int, int, unsigned, unsigned), t_round)(x + 2, y + 2, w - 4, h - 4, r ? r - 2 : 0, k.bg, k.bg);
    }
    knot(x + (w - KW) / 2, y + 10, current_tick, &k);
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_bitmap_part(aui_fb, x, y, STRIDE_MAIN(LCD_WIDTH, LCD_HEIGHT), x, y, w, h);
    if (text) aui_text(AF_SMALL, LCD_WIDTH / 2, y + KH + 13, k.text, text, w - 16, 1);
    if (sub) aui_text(AF_SMALLR, LCD_WIDTH / 2, y + KH + 13 + (text ? 17 : 0), mix(k.bg, k.text, 170), sub, w - 16, 1);
    lcd_update_rect(x, y, w, h);
}

/* ---- opening something from the main screen ---- */
static bool opening, in_stats;             /* its first screen isn't up yet / we're drawing */
static long open_start, open_last;

static void stats_frame(bool once)
{
    in_stats = true;
    ORIG(void (*)(int, const char *, const char *, long, bool), t_loading)(LDR_STATS, NULL, NULL, open_start, once);
    in_stats = false;
    open_last = current_tick;
}
void x_present(void)                       /* a screen is being shown */
{
    if (!in_stats) opening = false;
    ORIG(void (*)(void), t_present)();
}

void x_loading_draw(int which, const char *text, const char *sub, long start, bool once)
{
    static long lit;
    (void)which; (void)start;
    if (once) return;                      /* the short intros: x_home_open does that now */
    if (!is_backlight_on(true)) return;
    if (opening && TIME_BEFORE(current_tick, open_last + HZ / 2)) { stats_frame(false); return; }
    opening = false;                       /* (Settings has no aui_present: time tells) */
    long now = current_tick;
    if (TIME_AFTER(now, lit + HZ / 2)) { lit = now; backlight_on(); }
    panel(text, sub);
    yield();
}
int x_loading_ticks(int which) { (void)which; return 3; }
void x_intro(int which) { (void)which; }

/* a main screen item was clicked: aui_end() goes here */
void x_home_open(void)
{
    opening = false;
    if (aui_style() == STY_RETRO && XT != XT_NOC && is_backlight_on(true) && !(quiet_until && TIME_BEFORE(current_tick, quiet_until)))
    {
        open_start = current_tick;         /* 9 pictures, 0.12 s each */
        while (TIME_BEFORE(current_tick, open_start + HZ * 108 / 100))
        {
            stats_frame(true);
            if (get_action(CONTEXT_STD, 3) != ACTION_NONE) break;
        }
        opening = true;
    }
    aui_end();
}
