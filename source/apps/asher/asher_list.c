/* Asher OS list screen: thick rounded selection bar, top bar with the
 * clock, and accelerated scrolling with a first-letter bubble. */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "misc.h"
#include "timefuncs.h"
#include "lcd.h"
#include "asher_ui.h"
#include "asher_font3d.h"
#include "asher_list.h"
#include "asher_quick.h"
#include "asher_media.h"
#include "asher_prefs.h"
#include "audio.h"
#include "metadata.h"
#include "string-extra.h"

/* lists: wheel moves, centre picks, Menu goes back (hold: shuffle/repeat),
 * and in Music the play / skip / seek keys control the music */
#ifdef BUTTON_SCROLL_FWD
static const struct button_mapping list_map[] = {
    { ACTION_STD_NEXT,       BUTTON_SCROLL_FWD,                BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT, BUTTON_SCROLL_FWD|BUTTON_REPEAT,  BUTTON_NONE },
    { ACTION_STD_PREV,       BUTTON_SCROLL_BACK,               BUTTON_NONE },
    { ACTION_STD_PREVREPEAT, BUTTON_SCROLL_BACK|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_OK,         BUTTON_SELECT|BUTTON_REL,         BUTTON_SELECT },
    { ACTION_STD_MENU,       BUTTON_MENU|BUTTON_REL,           BUTTON_MENU },
    { ACTION_STD_QUICKSCREEN, BUTTON_MENU|BUTTON_REPEAT,       BUTTON_MENU },
    { ACTION_WPS_PLAY,       BUTTON_PLAY|BUTTON_REL,           BUTTON_PLAY },
    { ACTION_STD_HOTKEY,     BUTTON_PLAY|BUTTON_REPEAT,        BUTTON_NONE },
    { ACTION_WPS_SKIPPREV,   BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT },
    { ACTION_WPS_SEEKBACK,   BUTTON_LEFT|BUTTON_REPEAT,        BUTTON_NONE },
    { ACTION_WPS_STOPSEEK,   BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT|BUTTON_REPEAT },
    { ACTION_WPS_SKIPNEXT,   BUTTON_RIGHT|BUTTON_REL,          BUTTON_RIGHT },
    { ACTION_WPS_SEEKFWD,    BUTTON_RIGHT|BUTTON_REPEAT,       BUTTON_NONE },
    { ACTION_WPS_STOPSEEK,   BUTTON_RIGHT|BUTTON_REL,          BUTTON_RIGHT|BUTTON_REPEAT },
    LAST_ITEM_IN_LIST
};
static const struct button_mapping *list_ctx(int c) { (void)c; return list_map; }
static int list_action(bool music, int tmo)
{
    if (!music) return get_action(CONTEXT_STD, tmo);
    return get_custom_action(CONTEXT_PLUGIN | 6, tmo, list_ctx);
}
#else
static int list_action(bool music, int tmo) { (void)music; return get_action(CONTEXT_STD, tmo); }
#endif

/* ---- per-look geometry (2.7: every theme lays its lists out its own way) */
static bool big_title;     /* Modern: the large title is showing (list at the top) */
#define MOD_TITLE_H 34

static int row_h(const struct aui_list *l)
{
    switch (aui_style())
    {
        case STY_ORIG: case STY_DARK: return l->two_line ? 40 : 30;
        case STY_MODERN:              return l->two_line ? 42 : 35;
        case STY_MOON:                return l->two_line ? 40 : 30;
        default:                      return l->two_line ? 42 : 35;
    }
}
static int list_y0(void)
{
    int sty = aui_style();
    if (sty == STY_MODERN) return AUI_BAR + 4 + (big_title ? MOD_TITLE_H : 0);
    if (sty == STY_ORIG || sty == STY_DARK) return AUI_BAR;
    if (sty == STY_MOON) return AUI_BAR + 4;
    return AUI_BAR + 2;
}
static int visible_at(const struct aui_list *l, int y0)
{
    int bottom = aui_style() == STY_MOON ? MP_FOOT_Y - 2 : AUI_H;
    return (bottom - y0) / row_h(l);
}
static int visible(const struct aui_list *l) { return visible_at(l, list_y0()); }

static void clamp_top(struct aui_list *l)
{
    if (aui_style() == STY_MODERN)
    {
        /* like a phone: the big title shows while you're at the top, and
         * folds away once you scroll past the rows under it */
        big_title = true;
        int vt = visible(l);
        if (l->sel < vt && l->top == 0) return;
        big_title = false;
    }
    else big_title = false;
    int vis = visible(l);
    if (l->sel < l->top) l->top = l->sel;
    if (l->sel >= l->top + vis) l->top = l->sel - vis + 1;
    if (l->top > l->count - vis) l->top = l->count - vis;
    if (l->top < 0) l->top = 0;
}

static void chevron(int x, int cy, unsigned c)
{
    for (int i = 0; i < 5; i++)
    {
        aui_fill(x + i, cy - 5 + i, 2, 1, c);
        aui_fill(x + i, cy + 5 - i, 2, 1, c);
    }
}
/* MoonPod's backdrop: flat night ink */
void aui_night_sky(int y0, int y1)
{
    aui_fill(0, y0, AUI_W, y1 - y0, MP_BG);
}

/* a pixel frame: square corners with the corner pixel cut, like a game menu */
void aui_px_box(int x, int y, int w, int h, unsigned fill, unsigned edge)
{
    aui_fill(x + 2, y + 2, w - 4, h - 4, fill);
    aui_fill(x + 2, y, w - 4, 2, edge);
    aui_fill(x + 2, y + h - 2, w - 4, 2, edge);
    aui_fill(x, y + 2, 2, h - 4, edge);
    aui_fill(x + w - 2, y + 2, 2, h - 4, edge);
}

void aui_list_draw(struct aui_list *l, int letter)
{
    const struct aui_theme *t = aui_theme();
    int sty = aui_style();
    bool ipod = sty == STY_ORIG || sty == STY_DARK;
    bool dk = sty == STY_DARK;
    char buf[128], sub[128];

    clamp_top(l);
    int rh = row_h(l), y0 = list_y0(), vis = visible(l);
    bool sb = l->count > vis;
    int right = AUI_W - (sb ? 12 : 6);
    int tx = 18;                       /* where row text starts */
    unsigned c_txt = t->text, c_sel = t->seltext, c_sub = t->sub, c_ssub = 0xe6ecff;
    unsigned c_chev = t->light ? 0x9aa0ab : 0x6c7290;

    /* ---- background ---- */
    if (ipod)
    {
        aui_fill(0, 0, AUI_W, AUI_H, dk ? 0x000000 : 0xffffff);
        right = AUI_W - (sb ? 10 : 0);
        tx = 10;
        c_txt = dk ? 0xf2f2f2 : 0x000000; c_sel = 0xffffff;
        c_sub = dk ? 0x9a9ca3 : 0x6b6f78; c_ssub = 0xdfeaff;
        c_chev = dk ? 0x8a8d94 : 0x6f737b;
    }
    else if (sty == STY_MODERN)
    {
        aui_fill(0, 0, AUI_W, AUI_H, 0xf2f2f7);
        right = AUI_W - 12;
        tx = 26;
        c_txt = 0x000000; c_sel = 0x0060df; c_sub = 0x8a8a8e; c_ssub = 0x3a7fe0;
        c_chev = 0xc4c4c9;
    }
    else if (sty == STY_MOON)
    {
        aui_night_sky(0, AUI_H);
        tx = 14;
        c_txt = MP_FG; c_sel = MP_BG; c_sub = MP_MID; c_ssub = 0x5a5080;
        c_chev = MP_MID;
    }
    else
        aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();

    /* Modern: grouped rows on one white card */
    if (sty == STY_MODERN)
    {
        int rows = MIN(vis, l->count - l->top);
        aui_round(10, y0, right - 10, rows * rh, 14, 0xffffff, 0xffffff);
    }

    /* ---- rows ---- */
    for (int r = 0; r < vis; r++)
    {
        int i = l->top + r;
        if (i >= l->count) break;
        int y = y0 + r * rh;
        bool s = i == l->sel;
        bool last = r == vis - 1 || i == l->count - 1;
        if (ipod)
        {
            if (s)
            {
                aui_vgrad(0, y, right, rh, dk ? 0x4f9cf0 : 0x6fb3f7, dk ? 0x1450b4 : 0x1b67d4);
                aui_fill(0, y, right, 1, dk ? 0x7ab8f7 : 0xa8d2fb);
                aui_fill(0, y + rh - 1, right, 1, dk ? 0x0d3d8c : 0x134fae);
            }
        }
        else if (sty == STY_MODERN)
        {
            if (s)
            {
                int top_r = (r == 0) ? 14 : 8, h = rh;
                (void)top_r;
                aui_round(10, y, right - 10, h, (r == 0 || last) ? 14 : 0, 0xdcebff, 0xdcebff);
                /* keep the square corners on the inside edge of the card */
                if (r == 0 && !last) aui_fill(10, y + h - 14, right - 10, 14, 0xdcebff);
                if (last && r != 0) aui_fill(10, y, right - 10, 14, 0xdcebff);
            }
            else if (!last && i + 1 != l->sel)
                aui_fill(tx, y + rh - 1, right - tx, 1, 0xe5e5ea);
        }
        else if (sty == STY_MOON)
        {
            if (s) aui_fill(6, y + 1, right - 6, rh - 2, MP_FG);
        }
        else
        {
            if (s)
                aui_round(6, y + 2, right - 6, rh - 4, 9, t->sel1, t->sel2);
            else if (t->light)
                aui_fill(12, y + rh - 1, right - 18, 1, 0xe3e5ea);
        }
        if (l->style && (l->style(l, i) & AUI_ROW_DOT))
        {
            int dx = right - (l->chevrons ? 34 : 18);
            unsigned dc = (s && sty != STY_MODERN) ? 0xffffff : 0xff3b30;
            if (sty == STY_MOON) aui_sparkle(dx + 4, y + rh / 2, 3, s ? MP_BG : MP_FG);
            else if (ipod)
            {
                /* the iPod's little speaker for "now playing" */
                aui_fill(dx, y + rh / 2 - 2, 3, 5, s ? 0xffffff : 0x2f6fd8);
                for (int k = 0; k < 4; k++)
                    aui_fill(dx + 3 + k, y + rh / 2 - 2 - k, 1, 5 + 2 * k, s ? 0xffffff : 0x2f6fd8);
            }
            else aui_round(dx, y + rh / 2 - 4, 9, 9, 4, dc, dc);
        }
        if (l->chevrons)
        {
            unsigned cc = s ? (sty == STY_MODERN ? 0x0060df : 0xffffff) : c_chev;
            if (sty != STY_MOON) chevron(right - 16, y + rh / 2, cc);
        }
    }

    /* ---- scroll position ---- */
    if (sb)
    {
        int ty = y0 + 2, th = AUI_H - ty - 4;
        int kh = MAX(16, th * vis / l->count);
        int ky = ty + (th - kh) * l->top / MAX(1, l->count - vis);
        if (ipod)
        {
            /* the iPod's: a framed track with a glossy blue thumb */
            int x = AUI_W - 9;
            aui_fill(x, y0, 9, AUI_H - y0, dk ? 0x3a3c42 : 0x9aa0aa);
            aui_vgrad(x + 1, y0, 8, AUI_H - y0, dk ? 0x16171a : 0xffffff, dk ? 0x0c0c0e : 0xe9ebef);
            ty = y0; th = AUI_H - y0;
            kh = MAX(14, th * vis / l->count);
            ky = ty + (th - kh) * l->top / MAX(1, l->count - vis);
            aui_fill(x + 1, ky, 8, kh, dk ? 0x0d3d8c : 0x134fae);
            aui_vgrad(x + 2, ky + 1, 6, kh - 2, dk ? 0x5aa2f2 : 0x7dbaf8, dk ? 0x1a5bc4 : 0x2470da);
        }
        else if (sty == STY_MODERN)
            aui_round(AUI_W - 7, ky, 3, kh, 1, 0xb4b4ba, 0xb4b4ba);
        else if (sty == STY_MOON)
        {
            int x = AUI_W - 7;
            th = MP_FOOT_Y - 46 - ty;      /* stops above the moon */
            kh = MAX(10, th * vis / l->count);
            ky = ty + (th - kh) * l->top / MAX(1, l->count - vis);
            aui_fill(x + 1, ty, 1, th, MP_DIM);
            aui_fill(x, ky, 3, kh, MP_FG);
        }
        else
        {
            int x = AUI_W - 7;
            ty = AUI_BAR + 4; th = AUI_H - AUI_BAR - 8;
            kh = MAX(16, th * vis / l->count);
            ky = ty + (th - kh) * l->top / MAX(1, l->count - vis);
            aui_round(x, ty, 4, th, 2, t->track, t->track);
            aui_round(x, ky, 4, kh, 2, t->sel1, t->sel2);
        }
    }
    if (letter)
    {
        int cx = AUI_W / 2, cy = 30 + (AUI_H - 30) / 2;
        if (sty == STY_MOON) aui_px_box(cx - 32, cy - 32, 64, 64, MP_BG, MP_FG);
        else if (sty == STY_MODERN) aui_shade(cx - 34, cy - 34, 68, 68, 18, 90, 0x3a3a3c);
        else if (ipod) aui_shade(cx - 34, cy - 34, 68, 68, 10, 60, 0x000000);
        else aui_shade(cx - 34, cy - 34, 68, 68, 16, 70, 0x000000);
    }
    if (sty == STY_MOON) aui_mp_footer(MP_FOOT_Y, AUI_W - 52);
    aui_present();

    /* ---- text ---- */
    if (big_title && l->title)
        aui_text(AF_TITLE, 16, AUI_BAR + 2, 0x000000, l->title, AUI_W - 32, 0);
    int big = AF_BIG;
    for (int r = 0; r < vis; r++)
    {
        int i = l->top + r;
        if (i >= l->count) break;
        int y = y0 + r * rh;
        bool s = (i == l->sel);
        int maxw = right - tx - (l->chevrons ? 26 : 6);
        buf[0] = sub[0] = '\0';
        l->get(l, i, buf, sizeof(buf), l->two_line ? sub : NULL, sizeof(sub));
        int st = l->style ? l->style(l, i) : 0;
        if (sty == STY_MOON && y + rh > MP_FOOT_Y - 40) maxw -= 44;   /* the moon sits there */
        if (st & AUI_ROW_DOT) maxw -= 16;          /* room for the dot */
        if (st & AUI_ROW_CHECK) maxw -= 26;        /* room for the tick */
        if (st & AUI_ROW_ACTION)
        {
            int fh = aui_font_h(AF_MED);
            unsigned ac = s ? c_sel : (sty == STY_MODERN ? 0x007aff : sty == STY_MOON ? MP_FG
                                       : ipod ? (dk ? 0x6ab4ff : 0x1a62c8) : t->accent);
            aui_text(AF_MED, (tx + right) / 2 - (sty == STY_MODERN ? 8 : 0), y + (rh - fh) / 2, ac,
                     buf, right - 30, 1);
        }
        else if (l->two_line)
        {
            int h1 = aui_font_h(AF_MED), h2 = aui_font_h(AF_SMALLR);
            int gap = (rh - h1 - h2) / 3;
            aui_text(AF_MED, tx, y + gap, s ? c_sel : c_txt, buf, maxw, 0);
            aui_text(AF_SMALLR, tx, y + 2 * gap + h1, s ? c_ssub : c_sub, sub, maxw, 0);
        }
        else
        {
            int fh = aui_font_h(big);
            aui_text(big, tx, y + (rh - fh) / 2, s ? c_sel : c_txt, buf, maxw, 0);
        }
        if (st & AUI_ROW_CHECK)
        {
            /* a bold tick at the end of the row */
            unsigned cc = s ? c_sel : (sty == STY_MODERN ? 0x007aff : sty == STY_MOON ? MP_FG
                                       : ipod ? (dk ? 0x6ab4ff : 0x1a62c8) : t->accent);
            int cw = 16, ch = 12;
            int cx = right - (l->chevrons ? 38 : 22) - cw / 2, cy = y + (rh - ch) / 2;
            int mx = cx + 6, my = cy + ch;
            lcd_set_viewport(NULL);
            lcd_set_drawmode(DRMODE_SOLID);
            lcd_set_foreground(LCD_RGBPACK((cc >> 16) & 255, (cc >> 8) & 255, cc & 255));
            for (int k = 0; k < 3; k++)
            {
                lcd_drawline(cx, cy + ch / 2 + k - 1, mx, my + k - 1);
                lcd_drawline(mx, my + k - 1, cx + cw, cy + k - 1);
            }
        }
    }
    if (letter)
    {
        char lb[2] = { (char)letter, 0 };
        int f = sty == STY_MODERN ? AF_TITLE : AF_BIG;
        int fh = aui_font_h(f);
        aui_text(f, AUI_W / 2, 30 + (AUI_H - 30) / 2 - fh / 2, 0xffffff, lb, 0, 1);
    }
    if (sty == STY_MOON) aui_mp_footer_text();
    aui_topbar_text(big_title ? "" : l->title);
    aui_update();
}

static int first_letter(struct aui_list *l)
{
    char buf[128];
    if (l->style && (l->style(l, l->sel) & AUI_ROW_ACTION)) return 0;
    buf[0] = '\0';
    l->get(l, l->sel, buf, sizeof(buf), NULL, 0);
    const char *p = buf;
    while (*p && strchr(" .-_([{'\"#*+~!", *p)) p++;
    if (!strncasecmp(p, "the ", 4)) p += 4;
    int c = *p == '$' ? 'S' : toupper((unsigned char)*p);
    if (c >= 'A' && c <= 'Z') return c;
    return 0;            /* numbers and symbols: no bubble (no "#") */
}

int aui_list_run(struct aui_list *l)
{
    long last_move = 0, letter_until = 0;
    int streak = 0, minute = -1;
    struct amedia media = { 0 };
    bool redraw = true;

    if (l->count <= 0) return 0;
    if (l->sel >= l->count) l->sel = 0;
    aui_begin();
    while (1)
    {
        /* the letter bubble only makes sense when the list is A to Z */
        bool show_letter = l->letter_jump && asher_organize == ORG_ALPHA
                           && TIME_BEFORE(current_tick, letter_until);
        if (aui_woke()) redraw = true;
        /* 2.5.7 battery: with the screen off nothing is drawn (it's redrawn
         * the moment the screen wakes) and the list only checks in every
         * 2 seconds instead of every second, like Now Playing and Home */
        bool on = aui_screen_on();
        if (redraw && on)
        {
            aui_list_draw(l, show_letter ? first_letter(l) : 0);
            redraw = false;
        }
        /* every list here is part of Music, so the music keys always work */
        int action = list_action(true, !on ? 2 * HZ
                                 : asher_toast_tmo(media.seeking ? HZ / 10
                                                   : (show_letter ? HZ / 5 : HZ)));
        if (asher_media(&media, action))
        {
            if (media.seeking || l->style) redraw = true;   /* the dot may move */
            continue;
        }
        switch (action)
        {
            case ACTION_STD_NEXT:
            case ACTION_STD_NEXTREPEAT:
            case ACTION_STD_PREV:
            case ACTION_STD_PREVREPEAT:
            {
                int dir = (action == ACTION_STD_NEXT || action == ACTION_STD_NEXTREPEAT) ? 1 : -1;
                if (TIME_BEFORE(current_tick, last_move + HZ / 8)) streak++;
                else streak = 0;
                last_move = current_tick;
                int step = 1;
                if (l->count > 40 && streak > 6)
                    step = MIN(1 + (streak - 6) / 3, MAX(1, l->count / 40));
                l->sel += dir * step;
                if (step == 1 && l->sel < 0) l->sel = l->count - 1;
                else if (step == 1 && l->sel >= l->count) l->sel = 0;
                if (l->sel < 0) l->sel = 0;
                if (l->sel >= l->count) l->sel = l->count - 1;
                if (step > 1) letter_until = current_tick + HZ * 2 / 3;
                redraw = true;
                break;
            }
            case ACTION_STD_OK:
            {
                int r = l->select ? l->select(l, l->sel) : 0;
                if (r == AUI_BACK) { aui_end(); return 0; }
                if (r > 0) { aui_end(); return r; }
                redraw = true;
                break;
            }
            case ACTION_STD_CANCEL:
            case ACTION_STD_MENU:
                aui_end();
                return 0;
            case ACTION_STD_QUICKSCREEN:      /* hold Menu: music controls (2.5.8) */
                action_wait_for_release();
                asher_music_mode();
                redraw = true;
                break;
            case ACTION_STD_HOTKEY:           /* hold Play: the song menu */
            {
                action_wait_for_release();
                if (!l->hold) break;
                int r = l->hold(l, l->sel);
                if (r == AUI_BACK) { aui_end(); return 0; }
                if (r > 0) { aui_end(); return r; }
                redraw = true;
                break;
            }
            case ACTION_NONE:
            {
                /* a new song started: move the "playing" dot */
                if (l->style)
                {
                    static char last[MAX_PATH];
                    struct mp3entry *id3 = audio_current_track();
                    const char *p = id3 ? id3->path : "";
                    if (strcmp(p, last)) { strlcpy(last, p, sizeof(last)); redraw = true; }
                }
                if (media.vol_until && !asher_media_show_vol(&media)) media.vol_until = 0;
                /* redraw for the clock, or to hide the letter bubble */
                int m = get_time()->tm_min;
                if (m != minute || (l->letter_jump && !show_letter && letter_until)) redraw = true;
                if (!show_letter) letter_until = 0;
                minute = m;
                break;
            }
            default:
                if (default_event_handler(action) == SYS_USB_CONNECTED)
                    { aui_end(); return 0; }
                redraw = true;
                break;
        }
    }
}
