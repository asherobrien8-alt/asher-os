/* System pop-ups ("Added to playlist", "Charging paused"...): each theme has
 * its own lettering and box. The firmware keeps deciding when they show. */
#include "ext.h"
#include "ext_int.h"

#define PF aui_fonts[AF_RETRO]             /* the slot the 3D letters' stand-in had */
struct pop { const char *font; unsigned bg, edge, text; int r; };
static const struct pop looks[8] = {       /* by style, then Mirage and Nocturne */
    { "19-Righteous", 0x1c1638, 0x7b5cff, 0xf6f0ff, 14 },
    { "17-Lexend-SemiBold", 0xffffff, 0x1b67d4, 0x14161c, 10 },
    { "16-Sora-SemiBold", 0x1b1d23, 0x4a4e58, 0xffffff, 10 },
    { "19-Outfit-SemiBold", 0xffffff, 0xd9dae0, 0x1c1c1e, 17 },
    { "20-Jersey20", 0x231d3d, 0xece4cf, 0xece4cf, 0 },
    { "15-Unbounded-Medium", 0x262935, 0x8a91a6, 0xffffff, 17 },
    { "15-ArchivoBlack", 0x2a1810, 0x7a4326, 0xfff2e6, 15 },
    { "27-Jersey15", 0xffc6e6, 0xc5006a, 0x5c0a35, 5 } };      /* Hello Kitty: drawn in kitty.c */
static const struct pop *look(void)
{ return XT ? &looks[4 + XT] : &looks[MIN((unsigned)aui_style(), 4)]; }

void pop_fonts(void)                       /* the theme's lettering goes in the slot */
{
    for (int i = 0; i < 5; i++) font_names[i * 7 + AF_RETRO] = looks[i].font;
    if (xt_sel) font_names[AF_RETRO] = looks[4 + xt_sel].font;
}

static int font(void) { return PF >= 0 ? PF : aui_font(AF_BIG); }
static int wide(int f, const char *s) { if (KIT && kit_bubble(AF_BIG, s)) return kit_bub_w(s); int w, h; font_getstringsize((const unsigned char *)s, &w, &h, f); return w; }
#define ITAL (XT == XT_NOC)
static char *last_word(char *s) { char *p = strrchr(s, ' '); return p && p > s && p[1] ? p : NULL; }
/* Nocturne: the last word is the fancy one */
static bool fancy(int i) { return ITAL && i && i == pop_n - 1 && !strchr(pop_line[i], ' '); }     /* all of it */
static int line_w(int i)
{
    if (fancy(i)) return wide(aui_font(AF_SMALLR), pop_line[i]);
    char *p = ITAL && i == pop_n - 1 ? last_word(pop_line[i]) : NULL;
    if (!p) return wide(font(), pop_line[i]);
    *p = 0;
    int w = wide(font(), pop_line[i]) + 6 + wide(aui_font(AF_SMALLR), p + 1);
    *p = ' ';
    return w;
}
void x_pop_layout(void)
{
    const bool err = KIT && kit_error(pop_text);
    const int maxw = err ? 190 : LCD_WIDTH - 64;
    const char *p = pop_text;
    pop_n = 0;
    while (*p && pop_n < 4)
    {
        char cur[64] = "";
        while (*p == ' ' || *p == '\n') p++;
        while (*p && *p != '\n')
        {
            char t[130], w[64];
            size_t n = strcspn(p, " \n");
            strlcpy(w, p, MIN(n + 1, sizeof(w)));
            p += n; while (*p == ' ') p++;
            snprintf(t, sizeof(t), cur[0] ? "%s %s" : "%s%s", cur, w);
            if (cur[0] && (strlen(t) > 63 || wide(font(), t) > maxw))
            {
                if (pop_n == 4) break;
                strlcpy(pop_line[pop_n++], cur, 64);
                strlcpy(cur, w, sizeof(cur));
            }
            else strlcpy(cur, t, sizeof(cur));
        }
        if (cur[0] && pop_n < 4) strlcpy(pop_line[pop_n++], cur, 64);
    }
    int w = 0;
    for (int i = 0; i < pop_n; i++) w = MAX(w, line_w(i));
    pop_w = MIN(LCD_WIDTH - 20, w + 40);
    pop_h = pop_n * (font_get(font())->height + 3) + 23;
    if (KIT)
    {
        pop_h = pop_n * ((kit_bub_h() ? kit_bub_h() : 16) + 3) + 19;
        if (err) { pop_w = MIN(LCD_WIDTH - 10, w + 116); pop_h = MAX(pop_h + 22, 90); }
    }
    pop_x = (LCD_WIDTH - pop_w) / 2;
    pop_y = (LCD_HEIGHT - pop_h) / 2;
}
void x_pop_draw(void)
{
    const struct pop *k = look();
    struct viewport *old = lcd_set_viewport(NULL);
    unsigned fg = lcd_get_foreground();
    if (KIT)
    {
        kit_pop(kit_error(pop_text));
        lcd_setfont(FONT_UI);
        lcd_set_foreground(fg);
        lcd_set_viewport(old);
        return;
    }
    round_on(lcd_fb, pop_x, pop_y, pop_w, pop_h, MIN(k->r, pop_h / 2), k->bg, k->edge);
    int f = font(), h = font_get(f)->height, y = pop_y + 13;
    lcd_set_drawmode(DRMODE_FG);
    for (int i = 0; i < pop_n; i++, y += h + 3)
    {
        int x = pop_x + (pop_w - line_w(i)) / 2;
        char *p = ITAL && i == pop_n - 1 ? last_word(pop_line[i]) : NULL;
        if (p) *p = 0;
        bool all = fancy(i);
        unsigned c = all ? 0xff9e5c : k->text;
        lcd_setfont(all ? aui_font(AF_SMALLR) : f);
        lcd_set_foreground(LCD_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255));
        lcd_putsxy(x, y, (const unsigned char *)pop_line[i]);
        if (!p) continue;
        x += wide(f, pop_line[i]) + 6;
        *p = ' ';
        lcd_setfont(aui_font(AF_SMALLR));
        lcd_set_foreground(LCD_RGBPACK(0xff, 0x9e, 0x5c));
        lcd_putsxy(x, y - 2, (const unsigned char *)p + 1);
    }
    lcd_setfont(FONT_UI);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(fg);
    lcd_set_viewport(old);
}
