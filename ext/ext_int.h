#ifndef EXT_INT_H
#define EXT_INT_H
/* themes on top of the five: 0 none, 1 Retro V2, 2 Nocturne */
enum { XT_NONE, XT_V2, XT_NOC };
extern int xt_sel;
#define XT (asher_layout == 0 ? xt_sel : 0)
extern unsigned t_theme[], t_text[], t_textw[], t_fonth[], t_round[], t_vgrad[], t_bar[], t_bartext[],
                t_loading[], t_ticks[], t_usbdraw[], t_usbej[], t_usbon[], t_homedraw[], t_spritec[], t_present[], t_maxcur[];
#define ORIG(type, t) ((type)(void *)(t))

const struct aui_theme *x_theme(void);
void x_text(int font, int x, int y, unsigned rgb, const char *s, int maxw, int align);
int  x_text_w(int font, const char *s);
int  x_font_h(int font);
void x_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot);
void x_vgrad(int x, int y, int w, int h, unsigned top, unsigned bot);
bool x_sprite_c(int id, int cx, int cy);
void x_topbar(void);
void x_topbar_text(const char *title);
void x_loading_draw(int which, const char *text, const char *sub, long start, bool once);
int  x_loading_ticks(int which);
void x_intro(int which);
void x_present(void);
bool x_usbs_on(void);
void x_usbs_draw(bool full);
void x_usbs_eject(bool full, int pct);
bool x_home_woke(void);
void x_home_open(void);
int  x_home_draw(int sel);
void x_stats(void *media);
void x_np_bg(fb_data *dst, const fb_data *src, size_t n);
int  x_lib_ready(void);
int  x_artist_page(const char *title, int *order, int count, int letters, int cont);
void themes_start(void);
void x_maxcurrent(int ma);
unsigned int x_power_inputs(void);
bool charge_held(void);
void charge_words(char *b, size_t n);
void charge_save(void);
void charge_start(void);

/* drawing (into aui_fb) */
extern const short *const sin_tab;
static inline int isin(int a) { return sin_tab[a & 255]; }
static inline int icos(int a) { return sin_tab[(a + 64) & 255]; }
void mask_draw(const unsigned char *m, int w, int h, int x, int y, unsigned rgb, int op, int zoom);
void cut_box(int x, int y, int w, int h, int c, unsigned top, unsigned bot);
void cut_line(int x, int y, int w, int h, int c, unsigned rgb);
void cut_shade(int x, int y, int w, int h, int c, int keep, unsigned tint);
unsigned mix(unsigned a, unsigned b, int t256);
int  lib_songs(int *artists, int *albums);
#endif
