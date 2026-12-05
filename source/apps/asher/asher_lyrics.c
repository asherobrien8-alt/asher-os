/* Asher OS 2.9: lyrics, in the style of a phone's lyrics view.
 *
 * Lyrics are "<song>.lrc" next to the song (the PC's Get Lyrics script puts
 * them there). Timed lyrics ([mm:ss.xx] text) follow the song: lines already
 * sung are white, the line now is bright white, lines to come are dark, and
 * the view glides so the line now sits near the top. Plain lyrics (no times)
 * just scroll with the wheel.
 *
 * Buttons: wheel scrolls (timed lyrics snap back after a few seconds),
 * Select jumps back to the line now, Play/Pause and skip work as usual,
 * Menu or hold Select goes back to Now Playing. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "audio.h"
#include "file.h"
#include "font.h"
#include "misc.h"
#include "metadata.h"
#include "settings.h"
#include "root_menu.h"
#include "viewport.h"
#include "asher_ui.h"
#include "asher_mem.h"
#include "asher_media.h"
#include "asher_lyrics.h"
#include "strcasecmp.h"

#define LY_RAW   16384          /* biggest .lrc we read */
#define LY_MAX   480            /* lyric lines */
#define LY_ROWS  1200           /* lines on screen after wrapping */
#define TOP      (AUI_BAR + 2)  /* the lyrics area */
#define BOT      (AUI_H - 34)
#define LX       16
#define LW       (AUI_W - 2 * LX)
#define NOW_Y    34             /* the line now sits this far into the area */

static char raw[LY_RAW + 1];
static struct { long t; char *s; } ly[LY_MAX];
static int ly_n;
static bool ly_timed;
static bool ly_instr;           /* 2.9.1: "[instrumental]": a song with no words */
static bool ly_auto;            /* 2.9.1: "[re:auto]": written by listening */
static char ly_for[MAX_PATH];   /* the song these lyrics are for */

static struct { short e; short y; char *s; unsigned char len; } rw[LY_ROWS];
static int rw_n, total_h;
static int fid = -1;

/* ------------------------------------------------------------------ */
/* finding and reading                                                 */
/* ------------------------------------------------------------------ */
static bool lrc_path(const char *song, char *out, size_t n)
{
    if (!song || !song[0]) return false;
    strlcpy(out, song, n);
    char *dot = strrchr(out, '.'), *slash = strrchr(out, '/');
    if (!dot || (slash && dot < slash)) return false;
    if ((size_t)(dot - out) + 5 > n) return false;
    strcpy(dot, ".lrc");
    return true;
}

bool asher_lyrics_available(const char *song)
{
    static char last[MAX_PATH];
    static bool last_ok;
    char p[MAX_PATH];
    if (!song) return false;
    if (!strcmp(song, last)) return last_ok;      /* asked every second: remember */
    strlcpy(last, song, sizeof(last));
    last_ok = lrc_path(song, p, sizeof(p)) && file_exists(p);
    return last_ok;
}

/* curly quotes, dashes and "..." that the fonts don't have -> plain ones */
static void plain_punct(char *s)
{
    char *w = s;
    for (char *r = s; *r; )
    {
        unsigned char a = r[0], b = r[1], c = b ? r[2] : 0;
        if (a == 0xe2 && b == 0x80 && c)
        {
            const char *to = NULL;
            switch (c)
            {
                case 0x98: case 0x99: case 0x9b: to = "'"; break;
                case 0x9c: case 0x9d: case 0x9f: to = "\""; break;
                case 0x90: case 0x91: case 0x92: case 0x93: case 0x94: to = "-"; break;
                case 0xa6: to = "..."; break;
            }
            if (to) { while (*to) *w++ = *to++; r += 3; continue; }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

static int two(const char *p) { return (p[0] - '0') * 10 + (p[1] - '0'); }
static bool digits(const char *p, int n)
{
    for (int i = 0; i < n; i++) if (p[i] < '0' || p[i] > '9') return false;
    return true;
}

/* load the song's .lrc; false if there is none */
static bool lyrics_load(const char *song)
{
    char p[MAX_PATH];
    ly_n = 0; ly_timed = false; ly_instr = false; ly_auto = false; rw_n = 0; total_h = 0;
    strlcpy(ly_for, song ? song : "", sizeof(ly_for));
    if (!lrc_path(song, p, sizeof(p))) return false;
    int fd = open(p, O_RDONLY);
    if (fd < 0) return false;
    int got = read(fd, raw, LY_RAW);
    close(fd);
    if (got <= 0) return false;
    raw[got] = '\0';
    char *s = raw;
    if ((unsigned char)s[0] == 0xef && (unsigned char)s[1] == 0xbb && (unsigned char)s[2] == 0xbf)
        s += 3;                                   /* UTF-8 marker */

    long offset = 0;
    static long tm[8];
    for (char *line = s; line && *line; )
    {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        char *cr = strchr(line, '\r');
        if (cr) *cr = '\0';

        int nt = 0;
        bool meta = false;
        char *q = line;
        while (*q == '[')
        {
            char *end = strchr(q, ']');
            if (!end) break;
            /* [mm:ss], [mm:ss.x], [mm:ss.xx], [mm:ss.xxx] */
            if (digits(q + 1, 2) && q[3] == ':' && digits(q + 4, 2))
            {
                long t = (two(q + 1) * 60L + two(q + 4)) * 1000L;
                if (q[6] == '.' || q[6] == ':')
                {
                    long f = 0, sc = 100;
                    for (char *d = q + 7; d < end && *d >= '0' && *d <= '9' && sc; d++, sc /= 10)
                        f += (*d - '0') * sc;
                    t += f;
                }
                if (nt < 8) tm[nt++] = t;
            }
            else
            {
                if (!strncmp(q + 1, "offset:", 7)) offset = atoi(q + 8);
                else if (!strncasecmp(q + 1, "instrumental]", 13)) ly_instr = true;
                else if (!strncmp(q + 1, "re:auto]", 8)) ly_auto = true;
                meta = true;                       /* [ar:..], [ti:..] and so on */
            }
            q = end + 1;
        }
        while (*q == ' ' || *q == '\t') q++;
        plain_punct(q);

        if (nt > 0)
        {
            if (!ly_timed) ly_n = 0;              /* timed lines win over plain ones */
            ly_timed = true;
            for (int i = 0; i < nt && ly_n < LY_MAX; i++)
                { ly[ly_n].t = tm[i] - offset; ly[ly_n].s = q; ly_n++; }
        }
        else if (!ly_timed && !(meta && !*q) && ly_n < LY_MAX)
            { ly[ly_n].t = -1; ly[ly_n].s = q; ly_n++; }
        line = nl ? nl + 1 : NULL;
    }
    if (ly_timed)                                 /* in time order */
        for (int i = 1; i < ly_n; i++)
            for (int j = i; j > 0 && ly[j - 1].t > ly[j].t; j--)
                { long t = ly[j].t; char *x = ly[j].s; ly[j] = ly[j - 1]; ly[j - 1].t = t; ly[j - 1].s = x; }
    /* plain lyrics: drop blank lines at the start and end */
    while (!ly_timed && ly_n > 0 && !ly[ly_n - 1].s[0]) ly_n--;
    int skip = 0;
    while (!ly_timed && skip < ly_n && !ly[skip].s[0]) skip++;
    if (skip) { memmove(ly, ly + skip, (ly_n - skip) * sizeof(ly[0])); ly_n -= skip; }
    return ly_n > 0;
}

/* ------------------------------------------------------------------ */
/* wrapping into screen lines                                          */
/* ------------------------------------------------------------------ */
static int tw(const char *s, int len)
{
    char b[200];
    int w = 0, h = 0;
    if (len > (int)sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len); b[len] = '\0';
    font_getstringsize((unsigned char *)b, &w, &h, fid);
    return w;
}

static void wrap(void)
{
    int fh = font_get(fid)->height, lh = fh + 2, y = 0;
    rw_n = 0;
    for (int e = 0; e < ly_n && rw_n < LY_ROWS; e++)
    {
        char *s = ly[e].s;
        if (!*s)                                  /* a gap in the words */
        {
            if (ly_timed && rw_n < LY_ROWS)
                { rw[rw_n].e = e; rw[rw_n].y = y; rw[rw_n].s = "\xc2\xb7 \xc2\xb7 \xc2\xb7"; rw[rw_n].len = 0; rw_n++; y += lh + 8; }
            else y += lh / 2;
            continue;
        }
        while (*s && rw_n < LY_ROWS)
        {
            int len = strlen(s), fit = 0, last_sp = -1;
            if (len > 190) len = 190;
            /* longest piece that fits, broken at a space when it can be */
            for (int i = 1; i <= len; i++)
            {
                if ((s[i - 1] & 0xc0) == 0x80 && i < len) continue;
                if (tw(s, i) > LW) break;
                fit = i;
                if (s[i] == ' ' || s[i] == '\0') last_sp = i;
            }
            if (fit == 0) fit = 1;
            if (fit < len && last_sp > 0) fit = last_sp;
            rw[rw_n].e = e; rw[rw_n].y = y; rw[rw_n].s = s; rw[rw_n].len = fit; rw_n++;
            y += lh;
            s += fit;
            while (*s == ' ') s++;
        }
        y += 8;                                   /* space between lines */
    }
    total_h = y;
}

/* ------------------------------------------------------------------ */
/* colours                                                             */
/* ------------------------------------------------------------------ */
static unsigned bg_rgb = 0x4f4a66;

static unsigned mix(unsigned a, unsigned b, int a256)
{
    int r = (((a >> 16) & 255) * a256 + ((b >> 16) & 255) * (256 - a256)) >> 8;
    int g = (((a >> 8) & 255) * a256 + ((b >> 8) & 255) * (256 - a256)) >> 8;
    int bl = ((a & 255) * a256 + (b & 255) * (256 - a256)) >> 8;
    return (r << 16) | (g << 8) | bl;
}

/* the cover's strongest colour, toned down to a calm background (like a
 * phone's lyrics view); a soft grey-purple when there's no art */
static void pick_bg(void)
{
    const fb_data *a; int w, h;
    bg_rgb = 0x4f4a66;
    if (!aui_albumart_bitmap(&a, &w, &h)) return;
    long r = 0, g = 0, b = 0, n = 0;
    int step = MAX(1, MIN(w, h) / 24);
    for (int y = 0; y < h; y += step)
        for (int x = 0; x < w; x += step)
        {
            unsigned v = a[y * w + x];
            int pr = ((v >> 11) & 31) * 255 / 31, pg = ((v >> 5) & 63) * 255 / 63, pb = (v & 31) * 255 / 31;
            int mx = MAX(pr, MAX(pg, pb)), mn = MIN(pr, MIN(pg, pb));
            if (mx < 35 || mn > 225) continue;     /* near black / near white */
            int wt = (mx - mn) + 12;               /* colourful pixels count more */
            r += pr * wt; g += pg * wt; b += pb * wt; n += wt;
        }
    if (!n) { bg_rgb = 0x48474c; return; }
    r /= n; g /= n; b /= n;
    int mx = MAX(r, MAX(g, b));
    if (mx < 1) mx = 1;
    /* same colour, set to a medium-dark brightness so white words read */
    r = r * 118 / mx; g = g * 118 / mx; b = b * 118 / mx;
    bg_rgb = ((r & 255) << 16) | ((g & 255) << 8) | (b & 255);
}

/* ------------------------------------------------------------------ */
/* drawing                                                             */
/* ------------------------------------------------------------------ */
static int cur_line(long pos)
{
    int c = -1;
    for (int i = 0; i < ly_n; i++)
        if (ly[i].t >= 0 && ly[i].t <= pos + 150) c = i;   /* a hair early, like a phone */
    return c;
}

static int row_of(int e)
{
    for (int r = 0; r < rw_n; r++) if (rw[r].e >= e) return r;
    return rw_n ? rw_n - 1 : 0;
}

static void draw(int scroll, int cur, const struct amedia *m, const char *title)
{
    struct mp3entry *id3 = asher_track();
    long pos = 0, len = 1;
    if (id3 && (audio_status() & AUDIO_STATUS_PLAY))
    {
        pos = m->seeking ? m->seek_pos : (long)id3->elapsed;
        len = id3->length > 0 ? (long)id3->length : 1;
    }
    aui_fill(0, 0, AUI_W, AUI_H, bg_rgb);
    aui_bar_dark = true;
    aui_topbar();
    /* time line at the bottom */
    int sx = LX, sw = AUI_W - 2 * LX, sy = BOT + 10;
    int f = (int)((long long)sw * MIN(pos, len) / len);
    aui_round(sx, sy, sw, 3, 1, mix(0xffffff, bg_rgb, 90), mix(0xffffff, bg_rgb, 90));
    if (f > 0) aui_round(sx, sy, MAX(f, 3), 3, 1, 0xffffff, 0xffffff);
    aui_round(sx + f - 4, sy - 3, 9, 9, 4, 0xffffff, 0xffffff);
    aui_present();

    /* the words, clipped to the area, fading out at its edges */
    struct viewport vp = { 0 };   /* buffer NULL = the screen */
    viewport_set_fullscreen(&vp, SCREEN_MAIN);
    vp.y = TOP; vp.height = BOT - TOP; vp.font = fid;
    lcd_set_viewport(&vp);
    lcd_setfont(fid);
    lcd_set_drawmode(DRMODE_FG);
    int fh = font_get(fid)->height, ah = BOT - TOP;
    char b[200];
    for (int r = 0; r < rw_n; r++)
    {
        int y = rw[r].y - scroll;
        if (y + fh < 0) continue;
        if (y > ah) break;
        unsigned c;
        int e = rw[r].e;
        if (ly_timed && e == cur) c = 0xffffff;                /* the line now */
        else if (!ly_timed || e < cur) c = mix(0xffffff, bg_rgb, 190);  /* sung (or untimed) */
        else c = mix(0x000000, bg_rgb, 150);                   /* still to come */
        int edge = MIN(y + fh / 2, ah - y - fh / 2);   /* soft top and bottom edge */
        if (edge < 22) c = mix(c, bg_rgb, MAX(0, edge) * 256 / 22);
        int n = rw[r].len ? rw[r].len : (int)strlen(rw[r].s);
        if (n > (int)sizeof(b) - 1) n = sizeof(b) - 1;
        memcpy(b, rw[r].s, n); b[n] = '\0';
        lcd_set_foreground(LCD_RGBPACK((c >> 16) & 255, (c >> 8) & 255, c & 255));
        lcd_putsxy(LX, y, b);
    }
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_viewport(NULL);

    if (ly_instr)
    {
        aui_text(AF_BIG, AUI_W / 2, TOP + 60, 0xffffff, "This song has no words", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, TOP + 92, 0xe6e6ea, "It's all music. Enjoy it.", AUI_W - 20, 1);
    }
    else if (!ly_n)
    {
        aui_text(AF_BIG, AUI_W / 2, TOP + 60, 0xffffff, "No lyrics yet", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, TOP + 92, 0xe6e6ea, "On your PC, run Get Lyrics,", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, TOP + 108, 0xe6e6ea, "then Sync the iPod.", AUI_W - 20, 1);
    }
    char t1[16], t2[16];
    aui_fmt_time(t1, sizeof(t1), pos);
    aui_fmt_time(t2, sizeof(t2), MAX(0, len - pos));
    char t3[20];
    snprintf(t3, sizeof(t3), "-%s", t2);
    aui_text(AF_SMALLR, sx, sy + 7, 0xe6e6ea, t1, 80, 0);
    aui_text(AF_SMALLR, sx + sw, sy + 7, 0xe6e6ea, id3 ? t3 : "", 80, 2);
    if (ly_auto) aui_text(AF_SMALLR, AUI_W / 2, sy + 7, 0xe6e6ea, "auto lyrics", 120, 1);
    aui_topbar_text(title);
    aui_bar_dark = false;
    aui_update();
}

/* ------------------------------------------------------------------ */
int asher_lyrics_screen(void)
{
    struct amedia m = { 0 };
    int ret = 0, scroll = -NOW_Y, cur = -2;
    long manual_until = 0, next = 0;
    char title[96];

    asher_mem_lend();
    fid = font_load("/.rockbox/fonts/22-Inter-ExtraBold.fnt");
    if (aui_style() == STY_MOON)
    {
        int px = font_load("/.rockbox/fonts/22-PixelifyCrisp.fnt");
        if (px >= 0) { if (fid >= 0) font_unload(fid); fid = px; }
    }
    asher_mem_back();
    if (fid < 0) fid = aui_font(AF_BIG);
    bool own_font = fid != aui_font(AF_BIG);

    aui_begin();
    ly_for[0] = '\0';
    while (1)
    {
        struct mp3entry *id3 = asher_track();
        const char *path = id3 ? id3->path : "";
        if (strcmp(path, ly_for))                 /* new song: its lyrics */
        {
            lyrics_load(path);
            if (ly_n) wrap();
            pick_bg();
            strlcpy(title, id3 ? aui_song_title(id3) : "Lyrics", sizeof(title));
            scroll = ly_timed ? -NOW_Y : 0;
            cur = -2; manual_until = 0; next = 0;
        }
        long pos = (id3 && (audio_status() & AUDIO_STATUS_PLAY))
                   ? (m.seeking ? m.seek_pos : (long)id3->elapsed) : 0;
        int c = ly_timed ? cur_line(pos) : -1;
        int target = scroll;
        if (ly_timed && TIME_AFTER(current_tick, manual_until))
            target = (c >= 0 ? rw[row_of(c)].y : 0) - NOW_Y;
        int maxs = MAX(0, total_h - (BOT - TOP) + 40);
        if (!ly_timed) target = MAX(0, MIN(target, maxs));
        bool moving = target != scroll;
        if (moving)                               /* glide, not jump */
        {
            int d = (target - scroll) * 3 / 8;
            if (d == 0) d = target > scroll ? 1 : -1;
            scroll += d;
        }
        if (c != cur || moving || TIME_AFTER(current_tick, next) || aui_dirty)
        {
            cur = c;
            aui_dirty = false;
            if (aui_screen_on()) draw(scroll, cur, &m, title);
            next = current_tick + asher_ticks_to_next_second();
        }
        /* wake for the next line, the next second, or the next glide step */
        long wait = next - current_tick;
        if (ly_timed && c + 1 < ly_n && c + 1 >= 0)
            wait = MIN(wait, (ly[c + 1].t - 150 - pos) * HZ / 1000);
        if (moving) wait = HZ / 25;
        if (m.seeking) wait = HZ / 10;
        if (wait < 1) wait = 1;
        int a = get_action(CONTEXT_WPS, aui_screen_on() ? wait : 2 * HZ);

        if (a == ACTION_WPS_VOLUP || a == ACTION_WPS_VOLDOWN)   /* the wheel scrolls */
        {
            int step = (font_get(fid)->height + 2) * (a == ACTION_WPS_VOLUP ? 1 : -1);
            scroll = MAX(-NOW_Y, MIN(scroll + step, MAX(0, total_h - 40)));
            manual_until = current_tick + 3 * HZ;
            next = 0;
            continue;
        }
        if (asher_media(&m, a)) { next = 0; continue; }
        switch (a)
        {
            case ACTION_WPS_BROWSE:               /* back to the line now */
                manual_until = 0;
                next = 0;
                break;
            case ACTION_WPS_MENU:
            case ACTION_WPS_CONTEXT:
                action_wait_for_release();
                goto out;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED)
                    { ret = GO_TO_ROOT; goto out; }
                break;
        }
    }
out:
    aui_end();
    if (own_font) font_unload(fid);
    fid = -1;
    return ret;
}
