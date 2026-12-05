/* Asher OS shared drawing layer.
 * Screens are composed into an off-screen buffer (aui_fb): wallpaper,
 * glass panels and alpha-blended sprites. The buffer is then copied to the
 * LCD and text is drawn on top with transparent background. */
#ifndef ASHER_UI_H
#define ASHER_UI_H
#include <stdbool.h>
#include <stddef.h>
#include "config.h"
#include "lcd.h"

#define AUI_W   LCD_WIDTH
#define AUI_H   LCD_HEIGHT
#define AUI_BAR 30               /* height of the top bar on every screen */

extern fb_data aui_fb[LCD_WIDTH * LCD_HEIGHT];

struct aui_theme {
    bool light;                  /* Classic (white) look */
    bool wallpaper;              /* show the live wallpaper behind screens */
    unsigned bg_top, bg_bot;     /* background gradient */
    unsigned text, sub, accent;  /* text colours */
    unsigned sel1, sel2;         /* selection bar gradient */
    unsigned seltext;
    unsigned panel;              /* solid panel colour (light theme) */
    unsigned track;              /* progress bar track */
    bool modern;                 /* Modern (phone-style) look */
};
const struct aui_theme *aui_theme(void);

/* sprites */
enum {
    SPR_MUSIC, SPR_SETTINGS, SPR_STATS, SPR_PLAY,           /* bubbles */
    SPR_MUSIC_S, SPR_SETTINGS_S, SPR_STATS_S, SPR_PLAY_S,   /* selected */
    SPR_LBL_MUSIC, SPR_LBL_SETTINGS, SPR_LBL_STATS, SPR_LBL_PLAY,
    SPR_BAR_DARK, SPR_BAR_LIGHT, SPR_NOTE, SPR_STATS_BG,
    SPR_MOON0, SPR_MOON1, SPR_MOON2, SPR_MOON3,
    SPR_MOON4, SPR_MOON5, SPR_MOON6, SPR_MOON7,
    SPR_M_MUSIC, SPR_M_SETTINGS, SPR_M_STATS, SPR_M_PLAY,   /* Modern app icons */
    SPR_BAR_MODERN,
    SPR_M_MUSIC_S, SPR_M_SETTINGS_S, SPR_M_STATS_S, SPR_M_PLAY_S,   /* Modern, selected */
    SPR_M_NP_REW, SPR_M_NP_PREV, SPR_M_NP_PAUSE, SPR_M_NP_PLAY, SPR_M_NP_NEXT, SPR_M_NP_FF,
    SPR_M_NPBG,                                             /* Modern Now Playing backdrop */
    SPR_P_MUSIC, SPR_P_SETTINGS, SPR_P_STATS, SPR_P_PLAY,   /* MoonPod moons */
    SPR_P_MUSIC_S, SPR_P_SETTINGS_S, SPR_P_STATS_S, SPR_P_PLAY_S,
    SPR_MD_MUSIC, SPR_MD_SETTINGS, SPR_MD_STATS, SPR_MD_PLAY,  /* Modern dock (2.7) */
    SPR_MD_MUSIC_S, SPR_MD_SETTINGS_S, SPR_MD_STATS_S, SPR_MD_PLAY_S,
    SPR_MP_LOGO, SPR_MP_MASCOT,                             /* MoonPod header + moon */
    SPR_COUNT
};

/* MoonPod's two-colour palette: night ink and moonlight */
#define MP_BG  0x231d3d
#define MP_FG  0xece4cf
#define MP_MID 0x8a82a6
#define MP_DIM 0x463d6b
void aui_sparkle(int x, int y, int r, unsigned rgb);
struct mp3entry;
const char *aui_skip_tracknum(const char *s);          /* "01 - Song" -> "Song" */
const char *aui_song_title(const struct mp3entry *id3); /* clean title for showing */
#define MP_FOOT_Y 216                  /* where the moon sits */
void aui_mp_footer(int line_y, int mascot_x);  /* MoonPod: the line, the moon, sparkles */
void aui_mp_footer_text(void);                 /* ... and what's playing under the line */

/* the five looks (Settings > Theme), in theme order */
enum { STY_RETRO, STY_ORIG, STY_DARK, STY_MODERN, STY_MOON, STY_COUNT };
int  aui_style(void);
void aui_style_changed(void);        /* the theme changed: fonts and so on */

/* fonts (each look has its own set; AF_TITLE is the big heading face) */
enum { AF_BIG, AF_MED, AF_SMALL, AF_SMALLR, AF_RETRO, AF_RETRO_S, AF_TITLE, AF_COUNT };
#define AF_RETRO_T (AF_COUNT + 1)   /* compact 3D lettering (Stats widgets) */

/* loading animations */
enum { LDR_MUSIC, LDR_STATS, LDR_NP, LDR_MODERN, LDR_MOON, LDR_COUNT };

void aui_init(void);                 /* load fonts + sprites (once) */
void aui_begin(void);                /* take over the whole screen */
void aui_end(void);                  /* hand the screen back */
int  aui_font(int which);
int  aui_font_h(int which);
int  aui_text_w(int which, const char *s);

/* ---- compose into aui_fb ---- */
void aui_fill(int x, int y, int w, int h, unsigned rgb);
void aui_vgrad(int x, int y, int w, int h, unsigned top, unsigned bot);
void aui_round(int x, int y, int w, int h, int r, unsigned top, unsigned bot);
void aui_shade(int x, int y, int w, int h, int r, int keep256, unsigned tint);
void aui_blit(const fb_data *src, int sw, int sh, int x, int y);
void aui_background(bool allow_wallpaper);
const fb_data *aui_modern_wallpaper(void);    /* soft colour blend, made once */
bool aui_sprite(int id, int x, int y);          /* top-left placement */
bool aui_sprite_fill(int id);                   /* full-screen opaque picture */
bool aui_sprite_c(int id, int cx, int cy);      /* centred placement */
bool aui_sprite_ca(int id, int cx, int cy, int opacity); /* 0..256 */
int  aui_sprite_w(int id);
int  aui_sprite_h(int id);
bool aui_albumart(int x, int y, int box);       /* false if no art */
bool aui_albumart_bitmap(const fb_data **data, int *w, int *h);
bool aui_albumart_scaled(int x, int y, int size);
void aui_progress(int x, int y, int w, int h, long pos, long len);
/* battery colour: green 66-100%, orange 31-65%, red 30% and under */
unsigned aui_batt_rgb(int pct);
unsigned aui_batt_rgb_ipod(int pct);     /* Original / Dark */
unsigned aui_batt_shine(unsigned c);
/* the charging bolt (7x8 plus a 1 pixel edge) at x, y, drawn with rect() */
void aui_bolt(void (*rect)(int x, int y, int w, int h, unsigned rgb), int x, int y);
void aui_pix(const char *const *rows, int n, int x, int y, unsigned rgb);
void aui_moon_disc(int x, int y, int d, unsigned lit, unsigned dark);
void aui_night_sky(int y0, int y1);              /* MoonPod backdrop */
void aui_px_box(int x, int y, int w, int h, unsigned fill, unsigned edge);
/* smooth shapes (anti-aliased) */
void aui_aa_px(int x, int y, int cov, unsigned rgb);
void aui_aa_arc(int cx, int cy, int ro, int ri, int upto, unsigned rgb);
void aui_aa_line16(int x0, int y0, int x1, int y1, int w16, unsigned rgb);
void aui_aa_tri(int x0, int y0, int x1, int y1, int x2, int y2, unsigned rgb);
void aui_reflect(int x, int y, int w, int h, int rh, int strength);
void aui_corners(int x, int y, int w, int h, int r, const fb_data *under, unsigned rgb);
extern bool aui_bar_dark;                       /* Modern bar over a dark picture */
void aui_topbar(void);                          /* compose part of the bar */

/* ---- output ---- */
void aui_present(void);                         /* aui_fb -> LCD buffer */
void aui_topbar_text(const char *title);        /* clock, title, battery */
void aui_text(int font, int x, int y, unsigned rgb, const char *s,
              int maxw, int align);             /* align 0=L 1=C 2=R */
void aui_update(void);
/* left-aligned text that slides along when it's too long (like a phone) */
void aui_marquee(int font, int x, int y, unsigned rgb, const char *s, int maxw);
void aui_update_rect(int x, int y, int w, int h);

/* loading screens: 'once' plays the animation from start_tick to the end */
void aui_loading(int which, const char *text, const char *sub, long start_tick, bool once);
void aui_intro(int which);              /* short skippable intro animation */
int  aui_loading_ticks(int which);      /* ticks between frames */
int  asher_splash_font(void);           /* retro pop-up font, or -1 */
bool asher_splash_modern(void);         /* Modern theme pop-ups */

/* misc helpers */
void aui_time_str(char *buf, size_t n);
void aui_fmt_time(char *buf, size_t n, long ms);
int  aui_volume_pct(void);
bool aui_screen_on(void);
bool aui_woke(void);                    /* screen just turned back on? */
extern bool aui_dirty;                  /* set to make the screen redraw */
extern long aui_quiet_until;
#define ASHER_OS_VERSION "2.9.1"
#define ASHER_ASSETS_VERSION "2.7"
extern bool aui_assets_old;      /* the .rockbox picture files are older than the firmware */            /* skip loading screens until this tick */
#endif
