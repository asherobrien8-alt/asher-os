/* Asher OS settings extras: click wheel sound toggle and the version screen. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "misc.h"
#include "menu.h"
#include "splash.h"
#include "settings.h"
#include "powermgmt.h"
#include "tagcache.h"
#include "mv.h"
#include "backlight.h"
#include "string-extra.h"
#include "asher_ui.h"
#include "asher_settings.h"
#include "asher_quick.h"
#include "asher_prefs.h"
#include "button.h"
#include "asher_check.h"
#include "asher_model.h"

#if defined(IPOD_VIDEO) && defined(ASHER_VIDEO_GEN) && ASHER_VIDEO_GEN == 55
#define MODEL_LABEL "iPod Video (5.5 gen)"
#elif defined(IPOD_VIDEO)
#define MODEL_LABEL "iPod Video (5th gen)"
#elif defined(IPOD_NANO3G)
#define MODEL_LABEL "iPod nano (3rd gen)"
#else
#define MODEL_LABEL "iPod Classic (6th/7th gen)"
#endif

static int click_set(void *p)
{
#ifdef HAVE_HARDWARE_CLICK
    global_settings.keyclick_hardware = (int)(intptr_t)p != 0;
    global_settings.keyclick_repeats = false;   /* holding buttons clicks once */
    settings_save();
    splash(HZ, global_settings.keyclick_hardware ? "Click Sound / Haptics: On"
                                                 : "Click Sound / Haptics: Off");
#else
    (void)p;
    splash(HZ, "Not available on this device");
#endif
    return 0;
}
static int click_get(void)
{
#ifdef HAVE_HARDWARE_CLICK
    return global_settings.keyclick_hardware ? 1 : 0;
#else
    return 0;
#endif
}
ASHER_CHOICE(clk1, "On", click_set, 1, click_get, 1);
ASHER_CHOICE(clk0, "Off", click_set, 0, click_get, 0);
MAKE_MENU(asher_click_item, "Click Sound / Haptics", NULL, Icon_NOICON, &clk1, &clk0);

static void gb_str(char *buf, size_t n, sector_t kib)
{
    /* GB the way Windows counts them (1 GB = 1024 x 1024 x 1024 bytes) */
    unsigned long long h = ((unsigned long long)kib * 100 + 524288) / 1048576;
    snprintf(buf, n, "%llu.%02llu GB", h / 100, h % 100);
}

/* 2.7.6: what the music is stored on */
#if (CONFIG_STORAGE & STORAGE_ATA) && !defined(SIMULATOR)
#include "ata.h"
#endif
static const char *storage_kind(void)
{
#ifdef SIMULATOR
    return "Simulator";
#elif defined(IPOD_NANO3G) || defined(IPOD_NANO2G)
    return "Built-in flash";
#elif (CONFIG_STORAGE & STORAGE_ATA)
    static char kind[48];
    if (kind[0]) return kind;
    unsigned short *id = ata_get_identify();
    char model[41];
    for (int i = 0; i < 20; i++)
    {
        model[2 * i] = id[27 + i] >> 8;
        model[2 * i + 1] = id[27 + i] & 0xff;
    }
    model[40] = 0;
    for (int i = 39; i >= 0 && (model[i] == ' ' || model[i] == 0); i--) model[i] = 0;
    char *m = model; while (*m == ' ') m++;
    bool flash = ata_disk_isssd();
    if (strcasestr(m, "iflash")) strlcpy(kind, "iFlash (SD card)", sizeof(kind));
    else if (flash) strlcpy(kind, "Flash card / SSD", sizeof(kind));
    else strlcpy(kind, "Hard drive (stock)", sizeof(kind));
    return kind;
#else
    return "";
#endif
}

static void version_draw(void)
{
    const struct aui_theme *t = aui_theme();
    char buf[64], b1[24], b2[24];
    sector_t size = 0, freek = 0;
    int bat = battery_level();
    int y = AUI_BAR + 8;

    volume_size(IF_MV(0,) &size, &freek);
    aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();
    /* storage card */
    int cy = 134, ch = 94;
    if (aui_style() == STY_MOON) aui_px_box(10, cy, AUI_W - 20, ch, 0x0d0a17, 0x5f5388);
    else aui_round(10, cy, AUI_W - 20, ch, 12, t->light ? 0xffffff : (t->modern ? 0xffffff : t->panel),
              t->light ? 0xf4f5f8 : (t->modern ? 0xffffff : t->panel));
    if (size)
        aui_progress(24, cy + 50, AUI_W - 48, 12, (long)((size - freek) / 1024),
                     (long)(size / 1024));
    aui_present();

    aui_text(AF_RETRO, AUI_W / 2, y, t->accent, "ASHER OS", AUI_W - 20, 1);
    y += 26;
    aui_text(AF_BIG, AUI_W / 2, y, t->text, "Version " ASHER_OS_VERSION, AUI_W - 20, 1);
    y += 22;
    /* 2.5.2: exactly which iPod this is (read once, then kept) */
    aui_text(AF_SMALL, AUI_W / 2, y, t->text, asher_model_name(), AUI_W - 20, 1);
    y += 15;
    aui_text(AF_SMALLR, AUI_W / 2, y, t->sub, asher_model_detail(), AUI_W - 20, 1);
    y += 15;
    {
        const char *num = asher_model_number(), *ser = asher_model_serial();
        char bb[16] = "";
        if (bat >= 0) snprintf(bb, sizeof(bb), "Battery %d%%", bat);
        if (num[0] && ser[0]) snprintf(buf, sizeof(buf), "Model %s   -   Serial %s", num, ser);
        else if (num[0]) snprintf(buf, sizeof(buf), "Model %s   -   %s", num, bb);
        else strlcpy(buf, bb, sizeof(buf));
        aui_text(AF_SMALLR, AUI_W / 2, y, t->sub, buf, AUI_W - 20, 1);
    }

    aui_text(AF_SMALL, 24, cy + 8, t->sub, "STORAGE", 120, 0);
    aui_text(AF_SMALL, AUI_W - 24, cy + 8, t->sub, storage_kind(), AUI_W - 150, 2);
    if (size)
    {
        gb_str(b1, sizeof(b1), freek);
        snprintf(buf, sizeof(buf), "%s free", b1);
        aui_text(AF_BIG, 24, cy + 24, t->text, buf, AUI_W - 48, 0);
        gb_str(b1, sizeof(b1), size - freek);
        gb_str(b2, sizeof(b2), size);
        snprintf(buf, sizeof(buf), "%s used of %s", b1, b2);
        aui_text(AF_MED, 24, cy + 70, t->text, buf, AUI_W - 48, 0);
    }
    else
        aui_text(AF_MED, 24, cy + 30, t->sub, "Couldn't read the drive", AUI_W - 48, 0);
    aui_topbar_text("About");
    aui_update();
}

static int version_screen(void)
{
    static bool counted;
    aui_begin();
    if (!counted)
    {
        /* count the free space exactly once (reads the whole drive table) */
        aui_loading(LDR_STATS, "CHECKING STORAGE", NULL, current_tick, false);
#ifndef SIMULATOR
        volume_recalc_free(IF_MV(0));
#endif
        counted = true;
    }
    while (1)
    {
        version_draw();
        int a = get_action(CONTEXT_STD, HZ * 5);
        if (a == ACTION_STD_QUICKSCREEN) { asher_music_mode(); continue; }
        if (a == ACTION_STD_CANCEL || a == ACTION_STD_MENU || a == ACTION_STD_OK) break;
        if (a != ACTION_NONE && default_event_handler(a) == SYS_USB_CONNECTED) break;
    }
    aui_end();
    return 0;
}
MENUITEM_FUNCTION(asher_version_item, 0, "Asher OS Version", version_screen, NULL, Icon_NOICON);

/* Headphones: what happens when they're unplugged */
#ifdef HAVE_HEADPHONE_DETECTION
static const char *unplug_names[3] = { "Off", "Pause", "Pause, then play when plugged back in" };
static int unplug_pick(void *p)
{
    int v = (int)(intptr_t)p;
    global_settings.unplug_mode = v;
    settings_save();
    splashf(HZ, "Headphones unplugged: %s", unplug_names[v]);
    return 0;
}
static int unplug_get(void) { return global_settings.unplug_mode; }
ASHER_CHOICE(unp0, "Pause", unplug_pick, 1, unplug_get, 1);
ASHER_CHOICE(unp1, "Pause, Resume When Plugged In", unplug_pick, 2, unplug_get, 2);
ASHER_CHOICE(unp2, "Keep Playing", unplug_pick, 0, unplug_get, 0);
MAKE_MENU(asher_unplug_menu, "Headphones Unplugged", NULL, Icon_NOICON, &unp0, &unp1, &unp2);
#endif

/* Start-Up: what the logo screen waits for, and the chime */
static const char *boot_names[3] = { "Off", "Scroll Wheel", "Center Button" };
static int boot_pick(void *p)
{
    asher_boot_mode = (int)(intptr_t)p;
    asher_prefs_save();
    splashf(HZ, "Start-Up: %s", boot_names[asher_boot_mode]);
    return 0;
}
static int chime_set(void *p)
{
    asher_boot_chime = (int)(intptr_t)p != 0;
    asher_prefs_save();
    splash(HZ, asher_boot_chime ? "Start-Up Chime: On" : "Start-Up Chime: Off");
    return 0;
}
static int boot_get(void) { return asher_boot_mode; }
static int chime_get(void) { return asher_boot_chime ? 1 : 0; }
ASHER_CHOICE(bt1, "Scroll Wheel", boot_pick, BOOT_WHEEL, boot_get, BOOT_WHEEL);
ASHER_CHOICE(bt2, "Center Button", boot_pick, BOOT_SELECT, boot_get, BOOT_SELECT);
ASHER_CHOICE(bt0, "Off (start right away)", boot_pick, BOOT_OFF, boot_get, BOOT_OFF);
ASHER_CHOICE(btc1, "On", chime_set, 1, chime_get, 1);
ASHER_CHOICE(btc0, "Off", chime_set, 0, chime_get, 0);
MAKE_MENU(btc, "Start-Up Chime", NULL, Icon_NOICON, &btc1, &btc0);
MAKE_MENU(asher_boot_menu, "Start-Up", NULL, Icon_NOICON, &bt1, &bt2, &bt0, &btc);

/* Screen Off Timer: 5..30 seconds or Never */
static int set_screen_off(void *p)
{
    int secs = (int)(intptr_t)p;            /* 0 = never turn off */
    global_settings.backlight_timeout = secs;
    backlight_set_timeout(secs);
#if CONFIG_CHARGING
    global_settings.backlight_timeout_plugged = secs;
    backlight_set_timeout_plugged(secs);
#endif
    settings_save();
    if (secs) splashf(HZ, "Screen turns off after %d seconds", secs);
    else      splash(HZ, "Screen stays on");
    return 0;
}
static int screen_off_get(void) { return global_settings.backlight_timeout; }
#define SOI(n, label, secs) \
    ASHER_CHOICE(soi##n, label, set_screen_off, secs, screen_off_get, secs)
SOI(0, "5 seconds", 5);
SOI(1, "10 seconds", 10);
SOI(2, "15 seconds", 15);
SOI(3, "20 seconds", 20);
SOI(4, "25 seconds", 25);
SOI(5, "30 seconds", 30);
SOI(6, "Never", 0);
MAKE_MENU(asher_screen_off_menu, "Screen Off Timer", NULL, Icon_NOICON,
          &soi0, &soi1, &soi2, &soi3, &soi4, &soi5, &soi6);

/* ------------------------------------------------------------------ */
/* Scroll Speed: exact steps per full turn of the wheel (5..50), set    */
/* separately for the main menu, Music and everything else, with a      */
/* pretend menu to try it on and a steps-per-second meter               */
/* ------------------------------------------------------------------ */
#define SS_LEFT  ACTION_WPS_SKIPPREV
#define SS_RIGHT ACTION_WPS_SKIPNEXT
#ifdef BUTTON_SCROLL_FWD
static const struct button_mapping ss_map[] = {
    { ACTION_STD_NEXT,          BUTTON_SCROLL_FWD,                BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT,    BUTTON_SCROLL_FWD|BUTTON_REPEAT,  BUTTON_NONE },
    { ACTION_STD_PREV,          BUTTON_SCROLL_BACK,               BUTTON_NONE },
    { ACTION_STD_PREVREPEAT,    BUTTON_SCROLL_BACK|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_OK,            BUTTON_SELECT|BUTTON_REL,         BUTTON_SELECT },
    { SS_RIGHT,                 BUTTON_RIGHT|BUTTON_REL,          BUTTON_RIGHT },
    { SS_LEFT,                  BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT },
    { ACTION_STD_MENU,          BUTTON_MENU|BUTTON_REL,           BUTTON_MENU },
    { ACTION_STD_QUICKSCREEN,   BUTTON_MENU|BUTTON_REPEAT,        BUTTON_MENU },
    LAST_ITEM_IN_LIST
};
static const struct button_mapping *ss_ctx(int c) { (void)c; return ss_map; }
static int ss_action(int tmo) { return get_custom_action(CONTEXT_PLUGIN | 4, tmo, ss_ctx); }
#else
static int ss_action(int tmo) { return get_action(CONTEXT_STD, tmo); }
#endif

#define SS_ITEMS 120
#define SS_AREAS 3
static const char *ss_words[12] = { "Blue", "Night", "Drive", "Summer", "Neon", "Ocean",
                                    "Golden", "Midnight", "City", "Rain", "Velvet", "Echo" };
static const char *ss_area[SS_AREAS] = { "Main Menu", "Song Lists", "Everything Else" };

static void ss_draw(const int *vals, int area, bool editing, int sel, int top,
                    int rate, int peak)
{
    const struct aui_theme *t = aui_theme();
    unsigned card1 = t->light ? 0xffffff : 0x22253f, card2 = t->light ? 0xf4f5f8 : 0x1a1c33;
    char buf[48];
    const int ly = 100, rh = 26, rows = 5, lx = 8, lw = 196;
    int steps = vals[area];

    aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();
    /* the setting */
    if (editing) aui_round(8, AUI_BAR + 4, AUI_W - 16, 44, 12, t->sel1, t->sel2);
    else         aui_round(8, AUI_BAR + 4, AUI_W - 16, 44, 12, card1, card2);
    /* which menu: three dots */
    for (int k = 0; k < SS_AREAS; k++)
    {
        unsigned c = k == area ? (editing ? 0xffffff : t->accent)
                               : (editing ? 0x9aa0c8 : (t->light ? 0xc8c8d0 : 0x4a4f78));
        aui_round(22 + k * 12, AUI_BAR + 36, 7, 7, 3, c, c);
    }
    /* the pretend menu */
    aui_round(lx, ly - 4, lw, rows * rh + 8, 12, card1, card2);
    for (int r = 0; r < rows; r++)
        if (top + r == sel)
            aui_round(lx + 4, ly + r * rh + 1, lw - 8, rh - 2, 9, t->sel1, t->sel2);
    /* speed meter */
    aui_round(212, ly - 4, AUI_W - 220, rows * rh + 8, 12, card1, card2);
    aui_progress(222, ly + 96, AUI_W - 240, 8, MIN(rate, 60), 60);
    if (peak) aui_fill(222 + MIN(60, peak) * (AUI_W - 240) / 60 - 1, ly + 92, 2, 16, t->accent);
    aui_present();

    unsigned tc = editing ? 0xffffff : t->text;
    snprintf(buf, sizeof(buf), "< %s >", ss_area[area]);
    aui_text(AF_MED, 22, AUI_BAR + 11, tc, buf, 200, 0);
    snprintf(buf, sizeof(buf), editing ? "< %d >" : "%d", steps);
    aui_text(AF_BIG, AUI_W - 22, AUI_BAR + 13, tc, buf, 90, 2);
    aui_text(AF_SMALLR, 70, AUI_BAR + 33, editing ? 0xdfe2ff : t->sub, "steps per spin", 120, 0);
    aui_text(AF_SMALLR, AUI_W / 2, AUI_BAR + 52, t->sub,
             editing ? "turn: speed  -  << >>: menu  -  centre: keep"
                     : "<< >>: pick menu  -  centre: change  -  try below", AUI_W - 16, 1);
    for (int r = 0; r < rows; r++)
    {
        int i = top + r;
        snprintf(buf, sizeof(buf), "%d. %s %s", i + 1, ss_words[i % 12], ss_words[(i * 7 + 3) % 12]);
        aui_text(AF_MED, lx + 14, ly + r * rh + 5, i == sel ? 0xffffff : t->text, buf, lw - 24, 0);
    }
    aui_text(AF_SMALL, 260, ly + 4, t->sub, "SPEED", 90, 1);
    snprintf(buf, sizeof(buf), "%d", rate);
    aui_text(AF_BIG, 260, ly + 22, t->text, buf, 90, 1);
    aui_text(AF_SMALLR, 260, ly + 44, t->sub, "steps / sec", 92, 1);
    snprintf(buf, sizeof(buf), "%d.%d turns / sec", rate * 10 / MAX(1, steps) / 10,
             rate * 10 / MAX(1, steps) % 10);
    aui_text(AF_SMALLR, 260, ly + 62, t->sub, buf, 96, 1);
    snprintf(buf, sizeof(buf), peak ? "fastest %d" : "spin it!", peak);
    aui_text(AF_SMALLR, 260, ly + 110, t->sub, buf, 92, 1);
    aui_topbar_text("Scroll Speed");
    aui_update();
}

static int scroll_speed_screen(void);
int asher_scroll_speed_screen(void) { return scroll_speed_screen(); }
static int scroll_speed_screen(void)
{
    int vals[SS_AREAS] = { asher_wheel_main, asher_wheel_music, asher_wheel };
    int area = 0, sel = 0, top = 0, rate = 0, peak = 0;
    bool editing = false, redraw = true;
    long hits[128]; int nh = 0;
    long last_move = 0; int streak = 0;

    aui_begin();
    asher_wheel_try(vals[area]);          /* the test menu uses the chosen menu's speed */
    while (1)
    {
        /* steps over the last second (exact, from each step's time) */
        while (nh && TIME_AFTER(current_tick, hits[0] + HZ))
        {
            memmove(hits, hits + 1, sizeof(long) * (nh - 1));
            nh--;
        }
        if (nh != rate) { rate = nh; redraw = true; }
        if (rate > peak) peak = rate;
        if (aui_woke()) redraw = true;
        if (redraw) { ss_draw(vals, area, editing, sel, top, rate, peak); redraw = false; }
        int a = ss_action(HZ / 10);
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT:
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT:
            {
                bool fwd = a == ACTION_STD_NEXT || a == ACTION_STD_NEXTREPEAT;
                if (nh < 128) hits[nh++] = current_tick;
                if (editing)
                {
                    vals[area] += fwd ? 1 : -1;
                    if (vals[area] < 5) vals[area] = 5;
                    if (vals[area] > 50) vals[area] = 50;
                }
                else
                {
                    /* moves like the real lists: speeds up on long spins */
                    if (TIME_BEFORE(current_tick, last_move + HZ / 8)) streak++;
                    else streak = 0;
                    last_move = current_tick;
                    int step = streak > 6 ? MIN(1 + (streak - 6) / 3, SS_ITEMS / 40) : 1;
                    sel += fwd ? step : -step;
                    if (sel < 0) sel = step == 1 ? SS_ITEMS - 1 : 0;
                    if (sel >= SS_ITEMS) sel = step == 1 ? 0 : SS_ITEMS - 1;
                    if (sel < top) top = sel;
                    if (sel >= top + 5) top = sel - 4;
                }
                redraw = true;
                break;
            }
            case SS_LEFT:
            case SS_RIGHT:
                area = (area + (a == SS_RIGHT ? 1 : SS_AREAS - 1)) % SS_AREAS;
                asher_wheel_try(vals[area]);
                peak = 0;
                redraw = true;
                break;
            case ACTION_STD_OK:
                if (editing)
                {
                    asher_wheel_main = vals[0];
                    asher_wheel_music = vals[1];
                    asher_wheel = vals[2];
                    asher_prefs_save();
                    asher_wheel_try(vals[area]);   /* try it out right away */
                    peak = 0;
                }
                editing = !editing;
                redraw = true;
                break;
            case ACTION_STD_QUICKSCREEN:
                asher_wheel_zone(WZ_OTHER);
                asher_music_mode();
                asher_wheel_try(vals[area]);
                redraw = true;
                break;
            case ACTION_STD_MENU:
            case ACTION_STD_CANCEL:
                if (editing)
                {
                    editing = false;
                    vals[0] = asher_wheel_main; vals[1] = asher_wheel_music; vals[2] = asher_wheel;
                    asher_wheel_try(vals[area]);
                    redraw = true;
                    break;
                }
                asher_wheel_zone(WZ_OTHER);
                aui_end();
                return 0;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED)
                    { asher_wheel_zone(WZ_OTHER); aui_end(); return 0; }
                redraw = true;
                break;
        }
    }
}
MENUITEM_FUNCTION(asher_scroll_item, 0, "Scroll Speed", scroll_speed_screen, NULL, Icon_NOICON);

/* ------------------------------------------------------------------ */
/* USB Check: what the USB connection is doing right now               */
/* ------------------------------------------------------------------ */
#include "usb.h"
#if !defined(SIMULATOR) && defined(HAVE_USBSTACK)
bool usb_core_host_active(void);
#define HOST_ACTIVE() usb_core_host_active()
#else
#define HOST_ACTIVE() false
#endif
#ifdef SIMULATOR
void usb_get_diag(struct usb_diag *d) { memset(d, 0, sizeof(*d)); }
#endif

static void uc_draw(void)
{
    const struct aui_theme *t = aui_theme();
    unsigned card1 = t->light ? 0xffffff : 0x22253f, card2 = t->light ? 0xf4f5f8 : 0x1a1c33;
    struct usb_diag d;
    char buf[96];
    usb_get_diag(&d);
    bool talk = HOST_ACTIVE();
    static const char *rows[4] = { "Cable plugged in", "Computer talking to iPod",
                                   "Drive asked for", "Drive handed to computer" };
    bool val[4] = { d.cable, talk, d.requested, d.handed_over };

    aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();
    aui_round(8, AUI_BAR + 6, AUI_W - 16, 4 * 26 + 10, 12, card1, card2);
    for (int r = 0; r < 4; r++)
    {
        unsigned c = val[r] ? 0x34c759 : 0xff453a;
        aui_round(20, AUI_BAR + 16 + r * 26, 12, 12, 6, c, c);
    }
    aui_round(8, AUI_BAR + 126, AUI_W - 16, AUI_H - AUI_BAR - 132, 12, card1, card2);
    aui_present();
    for (int r = 0; r < 4; r++)
    {
        aui_text(AF_MED, 42, AUI_BAR + 12 + r * 26, t->text, rows[r], 200, 0);
        aui_text(AF_MED, AUI_W - 22, AUI_BAR + 12 + r * 26, t->sub, val[r] ? "yes" : "no", 60, 2);
    }
    snprintf(buf, sizeof(buf), "Parts still to answer: %d", d.requested ? d.acks_left : 0);
    aui_text(AF_SMALL, 20, AUI_BAR + 134, t->text, buf, AUI_W - 40, 0);
    strlcpy(buf, "Answered: ", sizeof(buf));
    for (int i = 0; i < d.nacked; i++)
    {
        if (i) strlcat(buf, ", ", sizeof(buf));
        strlcat(buf, d.acked[i], sizeof(buf));
    }
    aui_text(AF_SMALLR, 20, AUI_BAR + 150, t->sub, d.nacked ? buf : "Answered last time: (nothing yet)", AUI_W - 40, 0);
    if (d.nacked)
    {
        snprintf(buf, sizeof(buf), "Didn't answer: %s", d.missing[0] ? d.missing : "none");
        aui_text(AF_SMALL, 20, AUI_BAR + 168, d.missing[0] ? 0xff453a : t->text, buf, AUI_W - 40, 0);
    }
    aui_topbar_text("USB Check");
    aui_update();
}

static int usb_check_screen(void)
{
    aui_begin();
    while (1)
    {
        uc_draw();
        int a = get_action(CONTEXT_STD, HZ / 3);
        if (a == ACTION_STD_CANCEL || a == ACTION_STD_MENU || a == ACTION_STD_OK) break;
        if (a == ACTION_STD_QUICKSCREEN) { asher_music_mode(); continue; }
        if (a != ACTION_NONE && default_event_handler(a) == SYS_USB_CONNECTED) break;
    }
    aui_end();
    return 0;
}
MENUITEM_FUNCTION(asher_usbcheck_item, 0, "USB Check", usb_check_screen, NULL, Icon_NOICON);

/* ------------------------------------------------------------------ */
/* Brightness: a slider, the screen changes as you turn the wheel      */
/* ------------------------------------------------------------------ */
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
/* the slider moves 1% per wheel step; the backlight gets the nearest level.
 * 6th/7th gen: levels above ~70% of the range look the same, so 100% is
 * the brightest level you can actually see */
#ifdef IPOD_6G
#define BR_TOP 44
#else
#define BR_TOP MAX_BRIGHTNESS_SETTING
#endif
static int br_level(int pct)
{
    return MIN_BRIGHTNESS_SETTING
         + ((pct - 1) * (BR_TOP - MIN_BRIGHTNESS_SETTING) + 49) / 99;
}
static int br_pct(int level)
{
    if (level >= BR_TOP) return 100;
    if (level <= MIN_BRIGHTNESS_SETTING) return 1;
    return 1 + ((level - MIN_BRIGHTNESS_SETTING) * 99 + (BR_TOP - MIN_BRIGHTNESS_SETTING) / 2)
               / (BR_TOP - MIN_BRIGHTNESS_SETTING);
}

static void br_draw(int pct)
{
    const struct aui_theme *t = aui_theme();
    unsigned card1 = t->light ? 0xffffff : 0x22253f, card2 = t->light ? 0xf4f5f8 : 0x1a1c33;
    char buf[16];

    aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();
    aui_round(10, 66, AUI_W - 20, 110, 16, card1, card2);
    aui_progress(30, 128, AUI_W - 60, 16, pct, 100);
    /* little sun icons at each end */
    aui_round(18, 130, 8, 8, 4, t->sub, t->sub);
    aui_round(AUI_W - 29, 127, 14, 14, 7, t->accent, t->accent);
    aui_present();
    aui_text(AF_SMALL, AUI_W / 2, 78, t->sub, "BRIGHTNESS", 200, 1);
    snprintf(buf, sizeof(buf), "%d%%", pct);
    aui_text(AF_BIG, AUI_W / 2, 96, t->text, buf, 200, 1);
    aui_text(AF_SMALLR, AUI_W / 2, 152, t->sub, "turn the wheel  -  centre or menu saves", AUI_W - 40, 1);
    aui_topbar_text("Brightness");
    aui_update();
}

static int brightness_screen(void)
{
    int old = global_settings.brightness;
    int pct = br_pct(old), lvl = old;
    bool redraw = true;
    aui_begin();
    while (1)
    {
        if (aui_woke()) redraw = true;
        if (redraw) { br_draw(pct); redraw = false; }
        int a = get_action(CONTEXT_STD, HZ);
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT:
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT:
            {
                bool up = a == ACTION_STD_NEXT || a == ACTION_STD_NEXTREPEAT;
                pct += up ? 1 : -1;            /* one number per step */
                if (pct < 1) pct = 1;
                if (pct > 100) pct = 100;
                int l = br_level(pct);
                if (l != lvl) { lvl = l; backlight_set_brightness(lvl); }
                redraw = true;
                break;
            }
            case ACTION_STD_QUICKSCREEN:
                asher_music_mode();
                redraw = true;
                break;
            case ACTION_STD_OK:
            case ACTION_STD_MENU:
            case ACTION_STD_CANCEL:
                global_settings.brightness = lvl;
                if (lvl != old) settings_save();
                aui_end();
                return 0;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED)
                    { global_settings.brightness = lvl; settings_save(); aui_end(); return 0; }
                redraw = true;
                break;
        }
    }
}
MENUITEM_FUNCTION(asher_brightness_item, 0, "Brightness", brightness_screen, NULL, Icon_NOICON);
#endif
