/* Loading screens.
 *  - opening something from the main screen: the Stats animation, once
 *    through at its own speed. If the thing is still loading after that, the
 *    same animation carries on until its first screen is there.
 *  - anything else: straight away the click wheel, with a light running round
 *    it, on its own over what was already on screen. No box, no words.
 *  - building the music library takes minutes, so it's a page of its own
 *    (2.11.1): how many songs so far, or which step it's on. */
#include "ext.h"
#include "ext_int.h"
#include "action.h"
#include "tagcache.h"

#include "gen_wheel.h"

#define BUILD_STEPS 10                     /* tagcache_get_max_commit_step() */
#define WB  104                            /* the square it's drawn in, soft shadow included */
#define WX  ((LCD_WIDTH - WB) / 2)
#define WY  ((LCD_HEIGHT - WB) / 2 + 8)
#define WM  ((WB - 72) / 2)

struct look { unsigned bg, c1, c2; };      /* shadow, tail, head */
static void look_now(struct look *k)
{
    static const struct look v1 = { 0x05060f, 0x7b5cff, 0x4fc8ff }, v2 = { 0x08090e, 0x6f9bf0, 0xffffff },
        noc = { 0x0e0704, 0xc8602c, 0xffe2c8 }, orig = { 0xffffff, 0x1b67d4, 0x0b4fb4 }, dark = { 0x08090c, 0x3a78c8, 0xffffff },
        modern = { 0xffffff, 0xff7d90, 0xfa2346 }, moon = { 0x17122b, 0x8a82a6, 0xece4cf };
    static const struct look *const by_style[] = { &v1, &orig, &dark, &modern, &moon };
    *k = XT == XT_V2 ? v2 : XT == XT_NOC ? noc : *by_style[MIN((unsigned)aui_style(), 4)];
}

static bool fresh = true;                  /* a new screen has come up since */
static void wheel(void)
{
    static fb_data under[WB * WB], pic[WB * WB];
    static long last;
    struct look k;
    look_now(&k);
    long now = current_tick;
    if (fresh || TIME_AFTER(now, last + HZ / 2))
    {                                      /* what it goes over, sinking into a soft round shadow */
        for (int y = 0; y < WB; y++)
            for (int x = 0; x < WB; x++)
            {
                int dx = 2 * x - WB + 1, dy = 2 * y - WB + 1, d = WB * WB - dx * dx - dy * dy;
                int a = d <= 0 ? 0 : MIN(236, d * 460 / (WB * WB));
                unsigned p = lcd_fb[(WY + y) * LCD_WIDTH + WX + x];
                unsigned c = mix(((p >> 11) << 19) | (((p >> 5) & 63) << 10) | ((p & 31) << 3), k.bg, a);
                under[y * WB + x] = FB_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255);
            }
        fresh = false;
    }
    last = now;
    memcpy(pic, under, sizeof(pic));
    /* round in 1.2 s, quicker over the top and slower at the bottom */
    int t = now * 256 / (HZ * 6 / 5), head = (t + (isin(t) * 26 >> 14)) & 255, beat = 40 + (isin(t * 2) >> 11);
    unsigned ring[256];
    for (int i = 0; i < 256; i++)          /* brightest at the head, fading behind it */
    {
        int f = MAX(0, 210 - i) * 256 / 210;
        ring[i] = mix(k.c1, k.c2, f) & 0xffffff;
        ring[i] |= (unsigned)(44 + (f * f >> 8) * 211 / 256) << 24;
    }
    int hx = isin(head) * 27 >> 10, hy = -(icos(head) * 27 >> 10);     /* 1/16 dots */
    for (int y = 0; y < 72; y++)
        for (int x = 0; x < 72; x++)
        {
            int d = wh_dist[y * 72 + x], a = 0;                        /* 1/5 dots */
            unsigned c = 0;
            if (d < 60) { a = MIN(5, beat + 3 - d) * 51; c = k.c2; }
            else if (d > 98 && d < 172)                                /* the wheel: 20.5 to 33.5 dots out */
            {
                unsigned v = ring[(head - wh_ang[y * 72 + x]) & 255];
                a = MIN(5, MIN(d - 99, 171 - d)) * (int)(v >> 24) / 5; c = v & 0xffffff;
                int qx = x * 16 - 568 - hx, qy = y * 16 - 568 - hy, q = qx * qx + qy * qy;     /* its round front */
                if (q < 104 * 104) { int e = MIN(255, (104 * 104 - q) / 13); if (e > a) { a = e; c = k.c2; } }
            }
            if (a <= 0) continue;
            fb_data *p = &pic[(y + WM) * WB + x + WM];
            unsigned u = *p;
            c = mix(((u >> 11) << 19) | (((u >> 5) & 63) << 10) | ((u & 31) << 3), c, MIN(a, 255) + 1);
            *p = FB_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255);
        }
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_bitmap(pic, WX, WY, WB, WB);
    lcd_update_rect(WX, WY, WB, WB);
}

/* ---- opening something from the main screen ---- */
static bool build_up;                      /* the library page is what's on screen */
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
    if (KIT) kit_shown();
    if (!in_stats) opening = false;
    build_up = false;
    fresh = true;
    ORIG(void (*)(void), t_present)();
    skip_save();
}

/* ---- building the music library ---- */
/* The database can only be saved while no music is loaded: until then it
 * waits. That used to be written nowhere, so it looked stuck. */
static bool waits_for_music(void) { return tagcache_get_stat()->commit_delayed && audio_status() != 0; }
static void build_page(const char *text, const char *sub)
{
    static long drawn;
    static char was[64];
    const struct tagcache_stat *st = tagcache_get_stat();
    /* the helper thread only keeps the bar moving, and only while this page is
     * up: it used to paint it over the music controls (hold Menu) */
    if (in_helper()) { if (build_up) { if (KIT) kit_loading(); else wheel(); } return; }
    bool wait = waits_for_music(), new = strcmp(was, sub);
    if (!build_up || TIME_AFTER(current_tick, drawn + (new ? HZ / 3 : HZ)))
    {
        const struct aui_theme *t = aui_theme();
        char big[40], small[64] = "";
        int step = 0;
        if (wait) { strcpy(big, "Almost done"); strcpy(small, "Press the center to stop the music and finish"); }
        else if (st->commit_delayed) { strcpy(big, "Almost done"); strcpy(small, "Restart your iPod to finish"); }
        else if (st->commit_step > 0)
        {
            step = MIN(st->commit_step, BUILD_STEPS);
            strcpy(big, "Saving your library");
            snprintf(small, sizeof(small), "Step %d of %d", step, BUILD_STEPS);
        }
        else if (st->initialized && st->processed_entries > 0)
        {
            int n = st->processed_entries;
            if (n >= 1000) snprintf(big, sizeof(big), "%d,%03d songs found", n / 1000, n % 1000);
            else snprintf(big, sizeof(big), "%d song%s found", n, n == 1 ? "" : "s");
            strcpy(small, "Looking through your music");
        }
        else strcpy(big, st->initialized ? "Looking for songs" : "Opening your library");
        strlcpy(was, sub, sizeof(was));
        drawn = current_tick;
        aui_background(false);
        aui_topbar();
        if (step) aui_progress(60, 206, 200, 8, step, BUILD_STEPS);
        aui_present();
        aui_topbar_text("Music Library");
        aui_text(AF_BIG, 160, 46, t->text, big, 300, 1);
        aui_text(AF_SMALL, 160, 182, t->sub, small, 304, 1);
        if (KIT) kit_loading(); else wheel();
        aui_update();
        build_up = true;
        return;
    }
    if (KIT) kit_loading(); else wheel();
}
bool build_showing(void) { return build_up; }
/* the wheel and buttons on that page: the center stops the music it's waiting for */
int x_build_action(int context, int tmo)
{
    int a = get_action(context, tmo);
    if (a != ACTION_STD_OK || !waits_for_music()) return a;
    audio_stop();
    return ACTION_NONE;
}

void x_loading_draw(int which, const char *text, const char *sub, long start, bool once)
{
    static long lit;
    (void)which; (void)start;
    if (once) return;                      /* the short intros: x_home_open does that now */
    if (!is_backlight_on(true)) return;
    if (opening && TIME_BEFORE(current_tick, open_last + HZ / 2)) { stats_frame(false); return; }
    if (text && !strncmp(text, "BUILDING", 8)) { opening = false; build_page(text, sub ? sub : ""); yield(); return; }
    opening = false;                       /* (Settings has no aui_present: time tells) */
    long now = current_tick;
    if (TIME_AFTER(now, lit + HZ / 2)) { lit = now; backlight_on(); }
    if (KIT) kit_loading(); else wheel();
    yield();
}
int x_loading_ticks(int which) { (void)which; return 3; }
void x_intro(int which) { (void)which; }

/* a main screen item was clicked: aui_end() goes here */
void x_home_open(void)
{
    opening = false;
    if (aui_style() == STY_RETRO && XT != XT_NOC && !KIT && is_backlight_on(true) && !(quiet_until && TIME_BEFORE(current_tick, quiet_until)))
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
