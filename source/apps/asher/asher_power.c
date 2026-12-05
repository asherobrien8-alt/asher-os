/* Asher OS power down: a white circle sinks below a line while the big
 * number counts 3, 2, 1, then the picture switches off like an old TV.
 * Pressing Menu during the countdown cancels it. The pictures are
 * apps/bitmaps/native/pdsky, pdsun and pddigits (drawn by make_assets.py).
 * At 1% battery there's a separate low-battery screen (below). */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "lcd.h"
#include "backlight.h"
#include "gui/viewport.h"
#include "asher_ui.h"
#include "asher_power.h"
#include "asher_prefs.h"
#include "asher_font3d.h"

#define SECS 5

#if defined(IPOD_6G) || defined(IPOD_VIDEO) || defined(IPOD_NANO3G)
#include "bitmaps/pdsky.h"
#include "bitmaps/pdsun.h"
#include "bitmaps/pddigits.h"

#define HZN    150                          /* horizon line */
#define SUN_S  BMPWIDTH_pdsun
#define SUN_R  (SUN_S / 2)
#define DIG_W  (BMPWIDTH_pddigits / SECS)
#define DIG_H  BMPHEIGHT_pddigits
#define DIG_Y  (92 - DIG_H / 2)

/* drop-in with a little bounce: offset in pixels for progress 0..32 */
static const signed char drop[33] = {
    -60, -56, -52, -47, -42, -37, -32, -27, -22, -18, -14, -10, -7, -4, -2, 0,
    -3, -5, -6, -6, -5, -3, 0, -1, -2, -2, -1, 0, 0, 0, 0, 0, 0 };

static void frame(long t)
{
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_bitmap((const fb_data *)bm_pdsky.data, 0, 0, LCD_WIDTH, LCD_HEIGHT);

    /* the sun sinks behind the horizon as time runs out */
    long total = SECS * HZ;
    if (t > total) t = total;
    int cy = 112 + (int)((HZN + SUN_R + 2 - 112) * t / total);
    int sy = cy - SUN_R, vis = HZN - sy;
    if (vis > SUN_S) vis = SUN_S;
    if (vis > 0)
        lcd_bitmap_transparent_part((const fb_data *)bm_pdsun.data, 0, 0, SUN_S,
                                    LCD_WIDTH / 2 - SUN_R, sy, SUN_S, vis);

    /* 3, 2, 1 drops in each second */
    int left = (int)((total - t + HZ - 1) / HZ);
    if (left >= 1 && left <= SECS)
    {
        long into = t - (long)(SECS - left) * HZ;
        int p = (int)(into * 32 * 10 / (HZ * 4));       /* 0.4s drop */
        if (p > 32) p = 32;
        lcd_bitmap_transparent_part((const fb_data *)bm_pddigits.data,
                                    (SECS - left) * DIG_W, 0, BMPWIDTH_pddigits,
                                    LCD_WIDTH / 2 - DIG_W / 2, DIG_Y + drop[p],
                                    DIG_W, DIG_H);
    }
    lcd_update();
}

/* old-TV switch off: the picture squashes into a line, then a dot */
static void tv_off(void)
{
    const fb_data *fb = FBADDR(0, 0);
    memcpy(aui_fb, fb, sizeof(fb_data) * LCD_WIDTH * LCD_HEIGHT);
    long t0 = current_tick, len = HZ * 3 / 10;
    while (TIME_BEFORE(current_tick, t0 + len))
    {
        long t = current_tick - t0;
        int h = (int)(LCD_HEIGHT - (LCD_HEIGHT - 2) * t * t / (len * len));
        int top = (LCD_HEIGHT - h) / 2;
        lcd_set_foreground(LCD_BLACK);
        lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
        for (int y = 0; y < h; y++)
            lcd_bitmap_part(aui_fb, 0, y * LCD_HEIGHT / h, LCD_WIDTH,
                            0, top + y, LCD_WIDTH, 1);
        lcd_update();
        sleep(1);
    }
    t0 = current_tick; len = HZ / 5;
    while (TIME_BEFORE(current_tick, t0 + len))
    {
        long t = current_tick - t0;
        int w = (int)(LCD_WIDTH - (LCD_WIDTH - 4) * t / len);
        lcd_set_foreground(LCD_BLACK);
        lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
        lcd_set_foreground(LCD_RGBPACK(255, 236, 214));
        lcd_fillrect((LCD_WIDTH - w) / 2, LCD_HEIGHT / 2 - 1, w, 2);
        lcd_update();
        sleep(1);
    }
    lcd_set_foreground(LCD_BLACK);
    lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
    lcd_update();
}

/* ---- 2.5.6: low battery. At 1% the iPod shuts itself down: a black
 * screen with a big empty battery, "LOW BATTERY / SHUTTING DOWN" and a
 * 5 second countdown that can't be cancelled. It ends by crumbling to
 * black (the normal power-down switches off like an old TV instead) ---- */

static void lb_rect(int x, int y, int w, int h, unsigned rgb)
{
    if (w <= 0 || h <= 0) return;
    lcd_set_foreground(LCD_RGBPACK((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
    lcd_fillrect(x, y, w, h);
}

/* chunky 7-segment digit: a b c d e f g */
static const unsigned char seg7[10] = {
    0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };

static void lb_digit(int d, int x, int y, int w, int h, int t, unsigned rgb)
{
    unsigned m = seg7[d % 10];
    int hh = h / 2, gy = y + hh - t / 2;
    /* blocky segments that meet at the corners, like pixel-font digits */
    if (m & 0x01) lb_rect(x, y, w, t, rgb);                            /* a */
    if (m & 0x02) lb_rect(x + w - t, y, t, gy - y + t, rgb);           /* b */
    if (m & 0x04) lb_rect(x + w - t, gy, t, y + h - gy, rgb);          /* c */
    if (m & 0x08) lb_rect(x, y + h - t, w, t, rgb);                    /* d */
    if (m & 0x10) lb_rect(x, gy, t, y + h - gy, rgb);                  /* e */
    if (m & 0x20) lb_rect(x, y, t, gy - y + t, rgb);                   /* f */
    if (m & 0x40) lb_rect(x, gy, w, t, rgb);                           /* g */
}

#define LB_CREAM 0xfff0dc
#define LB_RED   0xff3a2a     /* bright, so it still stands out for protan */

static void lb_frame(long t)
{
    const int W = LCD_WIDTH, H = LCD_HEIGHT;
    long total = SECS * HZ;
    if (t > total) t = total;
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lb_rect(0, 0, W, H, 0x000000);

    /* big battery, outline and nub */
    int bw = W * 58 / 100, bh = H * 40 / 100;
    int th = W >= 300 ? 5 : 3;
    int nw = th + 3, nh = bh * 40 / 100;
    int bx = (W - bw - nw) / 2, by = H * 8 / 100;
    lb_rect(bx, by, bw, th, LB_CREAM);
    lb_rect(bx, by + bh - th, bw, th, LB_CREAM);
    lb_rect(bx, by, th, bh, LB_CREAM);
    lb_rect(bx + bw - th, by, th, bh, LB_CREAM);
    lb_rect(bx + bw, by + (bh - nh) / 2, nw, nh, LB_CREAM);

    /* the last bit of charge: a red sliver that blinks */
    int gap = th + (th > 3 ? 3 : 2);
    int ix = bx + gap, iy = by + gap, ih = bh - 2 * gap;
    if ((t / (HZ / 2)) % 2 == 0)
        lb_rect(ix, iy, (bw - 2 * gap) / 9, ih, LB_RED);

    /* countdown in the battery */
    int left = (int)((total - t + HZ - 1) / HZ);
    if (left < 0) left = 0;
    int dh = ih * 76 / 100, dw = dh * 58 / 100, dt = dh / 5;
    if (dt < 2) dt = 2;
    lb_digit(left, bx + (bw - dw) / 2 + bw / 20, iy + (ih - dh) / 2, dw, dh, dt, LB_CREAM);

    /* the words */
    const char *l1 = "LOW BATTERY", *l2 = "SHUTTING DOWN";
    int y1 = by + bh + H * 7 / 100;
    if (f3d_ok(F3D_BIG))
    {
        f3d_draw(F3D_BIG, (W - f3d_text_w(F3D_BIG, l1)) / 2, y1, LB_RED, l1);
        y1 += f3d_h(F3D_BIG) + 2;
    }
    else
    {
        lcd_set_foreground(LCD_RGBPACK(255, 58, 42));
        lcd_set_background(LCD_BLACK);
        lcd_putsxy((W - 11 * 6) / 2, y1, l1);
        y1 += 14;
    }
    if (f3d_ok(F3D_SMALL))
        f3d_draw(F3D_SMALL, (W - f3d_text_w(F3D_SMALL, l2)) / 2, y1, LB_CREAM, l2);
    else
    {
        lcd_set_foreground(LCD_WHITE);
        lcd_putsxy((W - 13 * 6) / 2, y1, l2);
    }

    /* a thin bar running out underneath */
    int pw = W * 60 / 100, px = (W - pw) / 2, py = H - H * 8 / 100;
    lb_rect(px, py, pw, 3, 0x3a3a3a);
    lb_rect(px, py, (int)(pw * (total - t) / total), 3, LB_CREAM);
    lcd_update();
}

/* crumble to black: blocks blink out in a scattered order */
static void lb_crumble(void)
{
    const int B = LCD_WIDTH >= 300 ? 8 : 4;
    const int cols = (LCD_WIDTH + B - 1) / B, rows = (LCD_HEIGHT + B - 1) / B;
    const int n = cols * rows;
    /* a full-period walk through all blocks: i -> (i * step) mod n */
    int step = 7919 % n;
    while (step < 2) step++;
    for (;;)
    {
        int a = n, b = step;               /* make step coprime with n */
        while (b) { int r = a % b; a = b; b = r; }
        if (a == 1) break;
        step++;
    }
    lcd_set_foreground(LCD_BLACK);
    long t0 = current_tick, len = HZ * 7 / 10;
    int done = 0, k = 0;
    while (done < n)
    {
        long t = current_tick - t0;
        int want = t >= len ? n : (int)((long long)n * t * t / (len * len));
        if (want < done + 1) want = done + 1;
        for (; done < want; done++)
        {
            k = (k + step) % n;
            lcd_fillrect((k % cols) * B, (k / cols) * B, B, B);
        }
        lcd_update();
        sleep(1);
    }
    lcd_fillrect(0, 0, LCD_WIDTH, LCD_HEIGHT);
    lcd_update();
}
#endif /* IPOD_6G || IPOD_VIDEO */

bool asher_shutdown_countdown(bool low_batt)
{
#if defined(IPOD_6G) || defined(IPOD_VIDEO) || defined(IPOD_NANO3G)
    long start = current_tick, end = start + SECS * HZ;
    bool go = true;

    aui_init();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    backlight_on();
    button_clear_queue();
    if (low_batt)
    {
        /* nothing cancels this one; buttons only keep the light on */
        asher_prefs_save();
        while (TIME_BEFORE(current_tick, end))
        {
            lb_frame(current_tick - start);
            long btn = button_get_w_tmo(HZ / 10);
            if (btn != BUTTON_NONE && !(btn & SYS_EVENT))
                backlight_on();
        }
        lb_frame(SECS * HZ);
        sleep(HZ / 4);
        lb_crumble();
        return true;
    }
    while (TIME_BEFORE(current_tick, end))
    {
        frame(current_tick - start);
        long btn = button_get_w_tmo(HZ / 25);
        if (btn != BUTTON_NONE && !(btn & SYS_EVENT))
        {
            backlight_on();
            if ((btn & BUTTON_MENU) && !(btn & (BUTTON_REL | BUTTON_REPEAT)))
            {
                go = false;
                break;
            }
        }
    }
    if (go)
    {
        asher_prefs_save();              /* keeps the battery % for next time */
        frame(SECS * HZ);
        tv_off();                        /* stays black while things are saved */
        return true;                     /* the bar stays off (see below) */
    }
    viewportmanager_theme_undo(SCREEN_MAIN, true);
    aui_dirty = true;
    return false;
#else
    (void)low_batt;
    return true;
#endif
}

/* shutting down was stopped after the countdown (e.g. database busy) */
void asher_shutdown_aborted(void)
{
#if defined(IPOD_6G) || defined(IPOD_VIDEO) || defined(IPOD_NANO3G)
    viewportmanager_theme_undo(SCREEN_MAIN, true);
    aui_dirty = true;
#endif
}
