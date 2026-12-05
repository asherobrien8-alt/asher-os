/* Asher OS 2.7: the "connected to a computer" screens, one per theme.
 * Everything here is drawn by code (nothing is read from the drive, which
 * belongs to the computer while this is up) and always has something
 * moving, so it's easy to tell the iPod hasn't frozen. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "powermgmt.h"
#include "power.h"
#include "asher_ui.h"
#include "asher_usb.h"

static int sty_now = -1;

bool asher_usbs_on(void)
{
    int s = aui_style();
    return s == STY_ORIG || s == STY_DARK || s == STY_MODERN || s == STY_MOON;
}

#if defined(IPOD_VIDEO) && !defined(SIMULATOR)
extern void lcd_wait_frame_done(int max_ticks);
#endif
static void put_rect(int x, int y, int w, int h)
{
    lcd_set_viewport(NULL);
    lcd_bitmap_part(aui_fb, x, y, AUI_W, x, y, w, h);
#if defined(IPOD_VIDEO) && !defined(SIMULATOR)
    lcd_wait_frame_done(3);               /* 2.7.4: no tearing */
#endif
    lcd_update_rect(x, y, w, h);
}

static unsigned mix(unsigned a, unsigned b, int t, int n)
{
    unsigned r = 0;
    for (int sh = 0; sh <= 16; sh += 8)
    {
        int ca = (a >> sh) & 255, cb = (b >> sh) & 255;
        r |= (unsigned)(ca + (cb - ca) * t / n) << sh;
    }
    return r;
}
/* the iPod screens' background, so a repaint blends right in */
#define IP_TOP(d) ((d) ? 0x17181cu : 0xffffffu)
#define IP_BOT(d) ((d) ? 0x000000u : 0xe9ebefu)
static void ip_bg(bool dark, int x, int y, int w, int h)
{
    aui_vgrad(x, y, w, h, mix(IP_TOP(dark), IP_BOT(dark), y, AUI_H - 1),
              mix(IP_TOP(dark), IP_BOT(dark), y + h - 1, AUI_H - 1));
}

static int tick_frame(int ms) { return (int)((long)current_tick * (1000 / HZ) / ms); }

static void batt_line(unsigned rgb, int font, int y)
{
    char buf[32];
    int b = battery_level();
    if (b < 0) return;
#if CONFIG_CHARGING
    if (charger_inserted())
        snprintf(buf, sizeof(buf), b >= 100 ? "Charged  %d%%" : "Charging  %d%%", b);
    else
#endif
        snprintf(buf, sizeof(buf), "Battery  %d%%", b);
    aui_text(font, AUI_W / 2, y, rgb, buf, AUI_W - 20, 1);
}

/* ------------------------------------------------------------------ */
/* Original / Dark: the iPod's own "Do not disconnect" screen          */
/* ------------------------------------------------------------------ */
#define SP_X (AUI_W / 2)
#define SP_Y 214
static void spinner(bool dark)
{
    /* the classic twelve-spoke spinner */
    static const short sn[12] = { 0, 500, 866, 1000, 866, 500, 0, -500, -866, -1000, -866, -500 };
    static const short cs[12] = { 1000, 866, 500, 0, -500, -866, -1000, -866, -500, 0, 500, 866 };
    int ph = tick_frame(80) % 12;
    ip_bg(dark, SP_X - 13, SP_Y - 13, 26, 26);
    for (int i = 0; i < 12; i++)
    {
        int age = (ph - i + 12) % 12;                   /* 0 = the bright one */
        int k = 255 - age * 17;
        unsigned c = dark ? (unsigned)((k << 16) | (k << 8) | k)
                          : (unsigned)(((255 - k * 3 / 4) << 16) | ((255 - k * 3 / 4) << 8) | (255 - k * 3 / 4));
        int x0 = SP_X * 16 + sn[i] * 5 * 16 / 1000, y0 = SP_Y * 16 - cs[i] * 5 * 16 / 1000;
        int x1 = SP_X * 16 + sn[i] * 10 * 16 / 1000, y1 = SP_Y * 16 - cs[i] * 10 * 16 / 1000;
        aui_aa_line16(x0, y0, x1, y1, 40, c);
    }
}

static void ipod_icon(bool dark, bool ok)
{
    int cx = AUI_W / 2, cy = 84;
    if (ok)
    {
        /* a blue disc with a white tick: safe to unplug */
        aui_aa_arc(cx, cy, 46, 0, 3600, dark ? 0x3d8ef0 : 0x2f6fd8);
        aui_aa_arc(cx, cy - 8, 38, 0, 3600, dark ? 0x5aa3f5 : 0x4c8ae6);
        aui_aa_arc(cx, cy, 46, 41, 3600, dark ? 0x2a6fd0 : 0x2058b8);
        aui_aa_line16((cx - 20) * 16, (cy + 1) * 16, (cx - 6) * 16, (cy + 15) * 16, 110, 0xffffff);
        aui_aa_line16((cx - 6) * 16, (cy + 15) * 16, (cx + 22) * 16, (cy - 15) * 16, 110, 0xffffff);
        return;
    }
    /* the circle with a slash, in brushed grey */
    unsigned top = dark ? 0xd9dce2 : 0x8f949c, bot = dark ? 0x7b808a : 0x41454c;
    aui_aa_arc(cx, cy, 50, 39, 3600, bot);
    aui_aa_arc(cx, cy - 1, 49, 40, 3600, top);
    aui_aa_line16((cx - 28) * 16, (cy - 28) * 16, (cx + 28) * 16, (cy + 28) * 16, 160, bot);
    aui_aa_line16((cx - 28) * 16, (cy - 29) * 16, (cx + 28) * 16, (cy + 27) * 16, 140, top);
}

static void draw_ipod(bool full, bool dark, bool eject, int pct)
{
    if (full)
    {
        ip_bg(dark, 0, 0, AUI_W, AUI_H);
        ipod_icon(dark, eject);
        if (!eject) spinner(dark);
        aui_present();
        unsigned c = dark ? 0xffffff : 0x000000, c2 = dark ? 0xa2a6ae : 0x5d6372;
        aui_text(AF_TITLE, AUI_W / 2, 146, c, eject ? "OK to disconnect." : "Do not disconnect.", AUI_W - 16, 1);
        aui_text(AF_SMALLR, AUI_W / 2, 174, c2, eject ? "Finishing up..." : "Eject before disconnecting.", AUI_W - 16, 1);
        if (eject) batt_line(c2, AF_SMALLR, 220);
        lcd_update();
        return;
    }
    if (eject)
    {
        /* the iPod's glossy progress bar */
        int x = 50, y = 198, w = AUI_W - 100, h = 12;
        ip_bg(dark, x - 2, y - 2, w + 4, h + 4);
        aui_round(x, y, w, h, 3, dark ? 0x5c6068 : 0x8a9099, dark ? 0x5c6068 : 0x8a9099);
        aui_round(x + 1, y + 1, w - 2, h - 2, 2, dark ? 0x202226 : 0xffffff, dark ? 0x2c2e33 : 0xe2e5ea);
        int f = (w - 2) * pct / 1000;
        if (f > 2)
        {
            aui_round(x + 1, y + 1, f, h - 2, 2, 0x82c0fa, 0x1b67d4);
            aui_shade(x + 1, y + 1, f, 4, 0, 160, 0xffffff);
        }
        put_rect(x - 2, y - 2, w + 4, h + 4);
        return;
    }
    static int last_ph = -1;
    int ph = tick_frame(80) % 12;
    if (ph == last_ph) return;            /* same spoke lit: nothing to draw */
    last_ph = ph;
    spinner(dark);
    put_rect(SP_X - 13, SP_Y - 13, 26, 26);
}

/* ------------------------------------------------------------------ */
/* Modern: iPod and laptop with the data flowing between them          */
/* ------------------------------------------------------------------ */
#define MD_Y 78
static void md_devices(void)
{
    /* the iPod */
    int ix = 58, iy = MD_Y - 30;
    aui_round(ix, iy, 38, 60, 8, 0x2c2c2e, 0x1c1c1e);
    aui_round(ix + 4, iy + 4, 30, 22, 3, 0x64d2ff, 0x0a84ff);
    aui_aa_arc(ix + 19, iy + 43, 11, 0, 3600, 0x48484a);
    aui_aa_arc(ix + 19, iy + 43, 4, 0, 3600, 0x2c2c2e);
    /* the laptop */
    int lx = 194, ly = MD_Y - 26;
    aui_round(lx, ly, 72, 46, 5, 0x2c2c2e, 0x1c1c1e);
    aui_round(lx + 4, ly + 4, 64, 38, 2, 0x64d2ff, 0x5e5ce6);
    aui_round(lx - 8, ly + 46, 88, 6, 3, 0xd1d1d6, 0xaeaeb2);
    aui_fill(lx + 28, ly + 46, 16, 2, 0x8e8e93);
}
static void md_flow(bool done)
{
    int x0 = 108, x1 = 182, n = 7;
    aui_fill(x0 - 4, MD_Y - 8, x1 - x0 + 8, 16, 0xf7f7f9);
    if (done)
    {
        aui_aa_arc((x0 + x1) / 2, MD_Y, 8, 0, 3600, 0x30d158);
        aui_aa_line16(((x0 + x1) / 2 - 4) * 16, MD_Y * 16, ((x0 + x1) / 2 - 1) * 16, (MD_Y + 3) * 16, 28, 0xffffff);
        aui_aa_line16(((x0 + x1) / 2 - 1) * 16, (MD_Y + 3) * 16, ((x0 + x1) / 2 + 4) * 16, (MD_Y - 3) * 16, 28, 0xffffff);
        return;
    }
    int ph = tick_frame(110) % (n + 3);
    for (int i = 0; i < n; i++)
    {
        int cx = x0 + i * (x1 - x0) / (n - 1);
        int d = ph - i;
        unsigned c = d == 0 ? 0x0a84ff : d == 1 ? 0x63a9ff : d == 2 ? 0xa9cdff : 0xd1d1d6;
        aui_aa_arc(cx, MD_Y, d == 0 ? 4 : 3, 0, 3600, c);
    }
}
static void draw_modern(bool full, bool eject, int pct)
{
    if (full)
    {
        aui_fill(0, 0, AUI_W, AUI_H, 0xf7f7f9);
        md_devices();
        md_flow(eject);
        aui_round(AUI_W / 2 - 70, 204, 140, 24, 12, 0xe9e9ee, 0xe9e9ee);
        aui_present();
        aui_text(AF_TITLE, AUI_W / 2, 122, 0x000000, eject ? "Ready to Unplug" : "Connected", AUI_W - 16, 1);
        aui_text(AF_SMALLR, AUI_W / 2, 156, 0x6e6e73,
                 eject ? "Finishing up. This only takes a moment." : "Eject from your computer before unplugging.", AUI_W - 16, 1);
        batt_line(0x3a3a3c, AF_SMALL, 204 + (24 - aui_font_h(AF_SMALL)) / 2);
        lcd_update();
        return;
    }
    if (eject)
    {
        int x = 70, y = 184, w = AUI_W - 140;
        aui_fill(x - 2, y - 2, w + 4, 10, 0xf7f7f9);
        aui_round(x, y, w, 6, 3, 0xe5e5ea, 0xe5e5ea);
        int f = w * pct / 1000;
        if (f >= 6) aui_round(x, y, f, 6, 3, 0x0a84ff, 0x0a84ff);
        put_rect(x - 2, y - 2, w + 4, 10);
        return;
    }
    static int last_ph = -1;
    int ph = tick_frame(110) % 10;
    if (ph == last_ph) return;
    last_ph = ph;
    md_flow(false);
    put_rect(104, MD_Y - 8, 82, 16);
}

/* ------------------------------------------------------------------ */
/* MoonPod USB screen, with the sleepy moon                               */
/* ------------------------------------------------------------------ */
#define MN_LX 6
#define MN_LW (AUI_W - 66)
static void mn_live(void)
{
    /* a little blip runs along the line, and two stars twinkle */
    int f = tick_frame(60);
    aui_fill(MN_LX, MP_FOOT_Y - 2, MN_LW, 5, MP_BG);
    aui_fill(MN_LX, MP_FOOT_Y, MN_LW, 1, MP_FG);
    /* 2.7.4: glides at an even 50 px a second instead of hopping */
    long ms = (long)current_tick * (1000 / HZ);
    int x = MN_LX + 2 + (int)(ms * 50 / 1000 % (MN_LW - 4));
    aui_fill(x - 2, MP_FOOT_Y - 2, 5, 5, MP_FG);
    aui_fill(x - 1, MP_FOOT_Y - 1, 3, 3, MP_BG);
    static const short st[3][2] = { { 40, 160 }, { 120, 178 }, { 220, 150 } };
    for (int i = 0; i < 3; i++)
    {
        aui_fill(st[i][0] - 3, st[i][1] - 3, 7, 7, MP_BG);
        int r = ((f / 6 + i * 2) % 5) < 2 ? 3 : 1;
        aui_sparkle(st[i][0], st[i][1], r, MP_FG);
    }
}
static void mn_put_live(void)
{
    put_rect(MN_LX, MP_FOOT_Y - 2, MN_LW, 5);
    static const short st[3][2] = { { 40, 160 }, { 120, 178 }, { 220, 150 } };
    for (int i = 0; i < 3; i++) put_rect(st[i][0] - 3, st[i][1] - 3, 7, 7);
}
static void draw_moon(bool full, bool eject, int pct)
{
    if (full)
    {
        aui_night_sky(0, AUI_H);
        aui_topbar();
        aui_mp_footer(MP_FOOT_Y, AUI_W - 52);
        aui_fill(36, 92, AUI_W - 72, 24, MP_FG);
        if (!eject) mn_live();
        aui_present();
        aui_text(AF_MED, AUI_W / 2, 92 + (24 - aui_font_h(AF_MED)) / 2, MP_BG,
                 eject ? "SAFE TO UNPLUG" : "USB CONNECTED", AUI_W - 80, 1);
        aui_text(AF_SMALLR, AUI_W / 2, 126, MP_MID,
                 eject ? "tucking the moon in..." : "! EJECT BEFORE DISCONNECTING !", AUI_W - 20, 1);
        aui_topbar_text("");
        lcd_update();
        return;
    }
    if (eject)
    {
        int f = MN_LW * pct / 1000;
        aui_fill(MN_LX, MP_FOOT_Y - 2, MN_LW, 5, MP_BG);
        aui_fill(MN_LX, MP_FOOT_Y, MN_LW, 1, MP_DIM);
        if (f > 0) aui_fill(MN_LX, MP_FOOT_Y - 1, f, 3, MP_FG);
        put_rect(MN_LX, MP_FOOT_Y - 2, MN_LW, 5);
        return;
    }
    mn_live();
    mn_put_live();
}

/* ------------------------------------------------------------------ */
void asher_usbs_draw(bool full)
{
    int s = aui_style();
    if (s != sty_now) { full = true; sty_now = s; }
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    if (s == STY_MODERN) draw_modern(full, false, 0);
    else if (s == STY_MOON) draw_moon(full, false, 0);
    else draw_ipod(full, s == STY_DARK, false, 0);
}

void asher_usbs_eject(bool full, int pct)
{
    int s = aui_style();
    sty_now = -1;                         /* back to "connected" draws in full */
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    if (s == STY_MODERN) { if (full) draw_modern(true, true, 0); draw_modern(false, true, pct); }
    else if (s == STY_MOON) { if (full) draw_moon(true, true, 0); draw_moon(false, true, pct); }
    else { if (full) draw_ipod(true, s == STY_DARK, true, 0); draw_ipod(false, s == STY_DARK, true, pct); }
}
