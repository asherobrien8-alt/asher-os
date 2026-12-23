/* Asher OS 2.5: the 3D retro lettering and the pop-up messages.
 *
 * Letters (from Oswald, SIL Open Font License) come pre-drawn in
 * /.rockbox/asher/ui/f3d_big.atf and f3d_small.atf as three 8-bit planes:
 * a black outline, a grey 3D side and the face, which is drawn in the text
 * colour. They're drawn straight onto the screen, like the other text.
 *
 * Pop-ups ("Added to Queue" and every other message) are a small box in the
 * middle of the screen. On Asher OS screens they don't hold anything up:
 * the box stays on top while you keep scrolling, and goes away by itself
 * after a moment. On Rockbox's own lists (inside Settings) it shows for at
 * most 3/4 of a second, since those can't draw it again themselves. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "lcd.h"
#include "asher_ui.h"
#include "asher_font3d.h"
#include "button.h"

#define UI_DIR "/.rockbox/asher/ui/"

struct atf {
    int h, first, count, aw;
    unsigned short ox[96];
    unsigned char w[96], adv[96];
    const unsigned char *pl[3];
    bool ok;
};
static struct atf f3[3];
static unsigned char f3_big[32 * 1300 * 3];
static unsigned char f3_small[20 * 900 * 3];
static unsigned char f3_tiny[16 * 760 * 3];

static bool load_atf(struct atf *f, const char *name, unsigned char *buf, size_t cap)
{
    char path[64];
    unsigned char hd[8];
    snprintf(path, sizeof(path), UI_DIR "%s", name);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    bool ok = false;
    if (read(fd, hd, 8) == 8 && !memcmp(hd, "ATF1", 4) && hd[6] <= 96)
    {
        f->h = hd[4]; f->first = hd[5]; f->count = hd[6];
        unsigned char m[4];
        ok = true;
        for (int i = 0; i < f->count && ok; i++)
        {
            if (read(fd, m, 4) != 4) { ok = false; break; }
            f->ox[i] = m[0] | m[1] << 8; f->w[i] = m[2]; f->adv[i] = m[3];
        }
        unsigned char aw[2];
        if (ok && read(fd, aw, 2) == 2)
        {
            f->aw = aw[0] | aw[1] << 8;
            size_t plane = (size_t)f->aw * f->h;
            if (plane * 3 <= cap && read(fd, buf, plane * 3) == (ssize_t)(plane * 3))
            {
                for (int i = 0; i < 3; i++) f->pl[i] = buf + plane * i;
            }
            else ok = false;
        }
        else ok = false;
    }
    close(fd);
    f->ok = ok;
    return ok;
}

void f3d_init(void)
{
    if (!f3[0].ok) load_atf(&f3[0], "f3d_big.atf", f3_big, sizeof(f3_big));
    if (!f3[1].ok) load_atf(&f3[1], "f3d_small.atf", f3_small, sizeof(f3_small));
    if (!f3[2].ok) load_atf(&f3[2], "f3d_tiny.atf", f3_tiny, sizeof(f3_tiny));
}

bool f3d_ok(int which) { return which >= 0 && which < 3 && f3[which].ok; }
int f3d_h(int which) { return f3d_ok(which) ? f3[which].h : 0; }

static int glyph(const struct atf *f, unsigned char c)
{
    int i = (int)c - f->first;
    if (i < 0 || i >= f->count) i = '?' - f->first;
    return i;
}

int f3d_text_w(int which, const char *s)
{
    if (!f3d_ok(which) || !s) return 0;
    const struct atf *f = &f3[which];
    int w = 0, last_extra = 0;
    for (; *s; s++)
    {
        unsigned char c = *s;
        if ((c & 0xc0) == 0x80) continue;     /* UTF-8 continuation */
        int g = glyph(f, c >= 0x80 ? '?' : c);
        w += f->adv[g];
        last_extra = f->w[g] - f->adv[g];
    }
    return w + (last_extra > 0 ? last_extra : 0);
}

static inline fb_data mix(fb_data d, unsigned r, unsigned g, unsigned b, unsigned a)
{
    /* a: 0..255 */
    unsigned dr = RGB_UNPACK_RED(d), dg = RGB_UNPACK_GREEN(d), db = RGB_UNPACK_BLUE(d);
    dr = (dr * (255 - a) + r * a) / 255;
    dg = (dg * (255 - a) + g * a) / 255;
    db = (db * (255 - a) + b * a) / 255;
    return FB_RGBPACK(dr, dg, db);
}

void f3d_draw(int which, int x, int y, unsigned rgb, const char *s)
{
    if (!f3d_ok(which) || !s) return;
    const struct atf *f = &f3[which];
    /* F3D_PLAIN in the colour: just the letters (on a coloured tag) */
    bool plain = (rgb & F3D_PLAIN) != 0;
    unsigned fr = (rgb >> 16) & 255, fg = (rgb >> 8) & 255, fb = rgb & 255;
    /* dark letters get a light outline, light ones a black one */
    bool dark = fr * 3 + fg * 6 + fb < 1100;
    const unsigned col[3][3] = {
        { dark ? 255 : 0, dark ? 250 : 0, dark ? 240 : 0 },    /* outline */
        { 26, 166, 160 },                                /* teal 3D side */
        { (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255 },   /* face */
    };
    for (; *s; s++)
    {
        unsigned char c = *s;
        if ((c & 0xc0) == 0x80) continue;
        int g = glyph(f, c >= 0x80 ? '?' : c);
        int gw = f->w[g];
        for (int p = plain ? 2 : 0; p < 3; p++)
        {
            const unsigned char *pl = f->pl[p] + f->ox[g];
            for (int j = 0; j < f->h; j++)
            {
                int yy = y + j;
                if (yy < 0 || yy >= LCD_HEIGHT) continue;
                const unsigned char *a = pl + (size_t)j * f->aw;
                fb_data *d = FBADDR(0, yy);
                for (int i = 0; i < gw; i++)
                {
                    int xx = x + i;
                    if (!a[i] || xx < 0 || xx >= LCD_WIDTH) continue;
                    d[xx] = a[i] >= 250 ? FB_RGBPACK(col[p][0], col[p][1], col[p][2])
                                        : mix(d[xx], col[p][0], col[p][1], col[p][2], a[i]);
                }
            }
        }
        x += f->adv[g];
    }
}

/* ------------------------------------------------------------------ */
/* pop-ups                                                             */
/* ------------------------------------------------------------------ */
#define TMAXL 4
static char t_text[200];
static char t_line[TMAXL][64];
static int t_lines, t_x, t_y, t_w, t_h;
static long t_until;
static bool t_up;
int aui_depth;                         /* > 0 while an Asher OS screen runs */

static void t_layout(void)
{
    const int maxw = LCD_WIDTH - 60;
    t_lines = 0;
    const char *p = t_text;
    while (*p && t_lines < TMAXL)
    {
        /* one source line (up to \n), word-wrapped */
        char src[200];
        size_t n = strcspn(p, "\n");
        if (n >= sizeof(src)) n = sizeof(src) - 1;
        memcpy(src, p, n); src[n] = 0;
        p += n; if (*p == '\n') p++;
        char *w = src;
        while (*w == ' ') w++;
        if (!*w) continue;
        char cur[64] = "";
        while (*w && t_lines < TMAXL)
        {
            char word[64];
            size_t wl = strcspn(w, " ");
            if (wl >= sizeof(word)) wl = sizeof(word) - 1;
            memcpy(word, w, wl); word[wl] = 0;
            w += wl; while (*w == ' ') w++;
            char test[130];
            snprintf(test, sizeof(test), cur[0] ? "%s %s" : "%s%s", cur, word);
            if (cur[0] && f3d_text_w(F3D_BIG, test) > maxw)
            {
                strlcpy(t_line[t_lines++], cur, sizeof(t_line[0]));
                strlcpy(cur, word, sizeof(cur));
            }
            else
                strlcpy(cur, test, sizeof(cur));
        }
        if (cur[0] && t_lines < TMAXL) strlcpy(t_line[t_lines++], cur, sizeof(t_line[0]));
    }
    int lh = f3d_h(F3D_BIG) - 4, wmax = 0;
    for (int i = 0; i < t_lines; i++)
    {
        int lw = f3d_text_w(F3D_BIG, t_line[i]);
        if (lw > wmax) wmax = lw;
    }
    t_w = MIN(LCD_WIDTH - 24, wmax + 28);
    t_h = t_lines * lh + 18;
    t_x = (LCD_WIDTH - t_w) / 2;
    t_y = (LCD_HEIGHT - t_h) / 2;
}

static void t_draw(void)
{
    struct viewport *old = lcd_set_viewport(NULL);
    unsigned old_fg = lcd_get_foreground();
    int x = t_x, y = t_y, w = t_w, h = t_h, r = 9;
    /* rounded box: dark plum with a cream edge */
    lcd_set_drawmode(DRMODE_SOLID);
    for (int j = 0; j < h; j++)
    {
        int inset = 0;
        if (j < r || j >= h - r)
        {
            int dy = j < r ? r - j : j - (h - r - 1);
            int dx = 0;
            while (dx * dx + dy * dy <= r * r) dx++;
            inset = r - dx + 1;
            if (inset < 0) inset = 0;
        }
        bool edge = j == 0 || j == h - 1 || j == 1 || j == h - 2;
        lcd_set_foreground(edge ? LCD_RGBPACK(243, 238, 220) : LCD_RGBPACK(34, 26, 54));
        lcd_hline(x + inset, x + w - 1 - inset, y + j);
        if (!edge)
        {
            lcd_set_foreground(LCD_RGBPACK(243, 238, 220));
            lcd_hline(x + inset, x + inset + 1, y + j);
            lcd_hline(x + w - 2 - inset, x + w - 1 - inset, y + j);
        }
    }
    int lh = f3d_h(F3D_BIG) - 4;
    int ty = y + 9 - 2;
    for (int i = 0; i < t_lines; i++, ty += lh)
    {
        int lw = f3d_text_w(F3D_BIG, t_line[i]);
        f3d_draw(F3D_BIG, x + (w - lw) / 2, ty, 0xf3eedc, t_line[i]);
    }
    lcd_set_foreground(old_fg);
    lcd_set_viewport(old);
}

bool asher_toast(const char *text, int ticks, bool rockbox_screen)
{
    if (!f3d_ok(F3D_BIG) || !text || !text[0]) return false;
    strlcpy(t_text, text, sizeof(t_text));
    t_layout();
    if (t_lines == 0) return true;
    /* short: about a second, a little longer for long messages */
    int len = strlen(t_text);
    long dur = HZ * 7 / 10 + (long)len * HZ / 40;
    if (dur > HZ * 5 / 2) dur = HZ * 5 / 2;
    if (ticks > 0 && ticks < dur) dur = MAX(ticks, HZ * 7 / 10);
    t_until = current_tick + dur;
    t_draw();
    lcd_update_rect(t_x, t_y, t_w, t_h);
    if (!rockbox_screen && aui_depth > 0)
    {
        t_up = true;              /* stays on top of the screen's redraws */
        return true;
    }
    /* a Rockbox screen: show it for a moment */
    t_up = false;
    if (ticks > 0) sleep(MIN(dur, HZ * 3 / 4));
    return true;
}

/* an important pop-up that stays up for the full time given.
   Over an Asher screen it floats on top; over a Rockbox screen (a
   settings menu) it waits there until the time is up or a button. */
static char held_text[64];
static long held_until;

bool asher_toast_hold(const char *text, int ticks, bool may_wait)
{
    if (!f3d_ok(F3D_BIG) || !text || !text[0]) return false;
    strlcpy(t_text, text, sizeof(t_text));
    t_layout();
    if (t_lines == 0) return true;
    t_until = current_tick + ticks;
    t_draw();
    lcd_update_rect(t_x, t_y, t_w, t_h);
    if (aui_depth > 0)
    {
        t_up = true;
        return true;
    }
    t_up = false;
    if (!may_wait)
    {
        /* a settings screen is up and we can't hold it there: show it
           again for the rest of its time once an Asher screen is back */
        strlcpy(held_text, text, sizeof(held_text));
        held_until = t_until;
        return true;
    }
    button_clear_queue();
    while (TIME_BEFORE(current_tick, t_until))
    {
        int b = button_get_w_tmo(HZ / 10);
        if (b != BUTTON_NONE && !(b & BUTTON_REL) && !(b & SYS_EVENT))
            break;
    }
    button_clear_queue();
    return true;
}

/* aui_begin(): bring back a held pop-up that a settings screen hid */
void asher_toast_resume(void)
{
    if (!held_text[0]) return;
    long left = held_until - current_tick;
    if (left > HZ / 2) asher_toast_hold(held_text, (int)left, false);
    held_text[0] = 0;
}

/* called by aui_update(): keep the pop-up on top while it lasts */
void asher_toast_overlay(void)
{
    if (!t_up) return;
    if (TIME_BEFORE(current_tick, t_until)) t_draw();
    else t_up = false;
}

/* true once, when a pop-up has run out and the screen should redraw */
bool asher_toast_expired(void)
{
    static bool was_up;
    if (t_up && !TIME_BEFORE(current_tick, t_until)) t_up = false;
    bool r = was_up && !t_up;
    was_up = t_up;
    return r;
}

/* how long a screen may wait for a button before the pop-up needs clearing */
int asher_toast_tmo(int tmo)
{
    if (!t_up) return tmo;
    long left = t_until - current_tick + 1;
    if (left < 1) left = 1;
    return left < tmo ? (int)left : tmo;
}
