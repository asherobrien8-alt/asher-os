/* One profile per artist: "A, B & C" songs show up under A, under B and
 * under C, and there's no separate "A, B & C" in the Artists list. */
#include "ext.h"
#include "ext_int.h"

#define MAXA   1600
#define MAXP   9000
#define NAMES  (32 * 1024)
#define NHASH  2048
#define P(i)   pool_[(i) / 4]
#define POOLP  ((char *)pool_[0])
#define L      ((struct song *)pool_[1])
#define ART    P(0x124)
#define NART   P(0x130)
#define NUNIQ  P(0x134)
#define NSONG  P(0x138)

static struct { unsigned key; int name, count, start; short next, solo; } a[MAXA];
static struct { short who, next; int song; } p[MAXP];
static short head[NHASH], rank[MAXA], first[MAXA], last_[MAXA];
static int order[MAXP], na, np, nn;
static char names[NAMES];
static struct art_row rows[MAXA];
static int merged_from;                   /* the library this was made from */

static int low(int c)
{
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c == '$' ? 's' : c;            /* $lim Gucci = Slim Gucci */
}
static unsigned key_of(const char *s, int n)
{
    unsigned h = 2166136261u;
    while (n--) { h ^= (unsigned char)low((unsigned char)*s++); h *= 16777619u; }
    return h;
}
static bool same(const char *s, int n, const char *t)
{
    while (n--) if (!*t || low((unsigned char)*s++) != low((unsigned char)*t++)) return false;
    return !*t;
}
static bool has(const char *s, const char *w)
{
    while (*w) if (low((unsigned char)*s++) != *w++) return false;
    return true;
}
/* where the next name starts and this one ends; names that have a comma or
 * an & of their own stay whole */
static const char *next_name(const char *s, const char **end)
{
    static const char *const whole[] = { "tyler, the creator", "mr. belt & wezol", "earth, wind & fire",
        "simon & garfunkel", "hall & oates", "kool & the gang", "blood, sweat & tears" };
    const char *q = s;
    for (unsigned i = 0; i < sizeof(whole) / sizeof(whole[0]); i++)
        if (has(s, whole[i])) q = s + strlen(whole[i]);
    for (; *q; q++)
    {
        int skip = 0;
        if (q[0] == ',' && q[1] == ' ') skip = 2;
        else if (q[0] == ' ' && q[1] == '&' && q[2] == ' ') skip = 3;
        if (skip) { *end = q; return q + skip; }
    }
    *end = q;
    return NULL;
}
static int intern(const char *s, int n, bool solo)
{
    unsigned k = key_of(s, n);
    for (int i = head[k % NHASH]; i >= 0; i = a[i].next)
        if (a[i].key == k && same(s, n, names + a[i].name))
        {
            if (solo && !a[i].solo)       /* write it like on their own songs */
            {
                a[i].solo = 1;
                memcpy(names + a[i].name, s, n);
            }
            return i;
        }
    if (na >= MAXA || nn + n + 1 > NAMES) return -1;
    int i = na++;
    a[i].key = k; a[i].name = nn; a[i].count = 0; a[i].solo = solo;
    a[i].next = head[k % NHASH]; head[k % NHASH] = i;
    memcpy(names + nn, s, n); names[nn + n] = 0; nn += n + 1;
    first[i] = last_[i] = -1;
    return i;
}
static const char *sort_name(int i)
{
    const char *s = names + a[i].name;
    return has(s, "the ") && s[4] ? s + 4 : s;
}
static int cmp(const void *x, const void *y)
{                                         /* like the list always was: $ counts as S, numbers last */
    const unsigned char *s = (const unsigned char *)sort_name(*(const short *)x),
                        *t = (const unsigned char *)sort_name(*(const short *)y);
    for (;; s++, t++)
    {
        int c = low(*s), d = low(*t);
        if (c >= '0' && c <= '9') c += 256;
        if (d >= '0' && d <= '9') d += 256;
        if (c != d || !c) return c - d;
    }
}

static int saved_count(int set)
{
    static int n = -1;
    int fd;
    if (n < 0)
    {
        n = 0;
        if ((fd = open("/.rockbox/asher/artists.dat", O_RDONLY)) >= 0) { if (read(fd, &n, 4) != 4) n = 0; close(fd); }
    }
    if (set && (fd = open("/.rockbox/asher/artists.dat", O_WRONLY | O_CREAT | O_TRUNC, 0666)) >= 0) { n = set; write(fd, &n, 4); close(fd); }
    return n;
}
static void merge(void)
{
    if (ART == (int)rows && merged_from == P(0)) return;
    merged_from = 0;
    na = np = nn = 0;
    memset(head, 0xff, sizeof(head));
    for (int u = 0; u < NUNIQ; u++)       /* in title order, so every list is too */
    {
        int song = by_title_p[u];
        if (song < 0 || song >= NSONG) return;
        const char *all = POOLP + L[song].artist, *s = all, *e;
        while (s)
        {
            const char *nx = next_name(s, &e);
            while (*s == ' ') s++;
            while (e > s && e[-1] == ' ') e--;
            if (e > s)
            {
                int who = intern(s, e - s, s == all && !nx);
                if (who < 0 || np >= MAXP) return;                 /* too many: leave it as it was */
                if (last_[who] < 0 || p[last_[who]].song != song)
                {
                    p[np].who = who; p[np].song = song; p[np].next = -1;
                    if (last_[who] < 0) first[who] = np; else p[last_[who]].next = np;
                    last_[who] = np++;
                    a[who].count++;
                }
            }
            s = nx;
        }
    }
    if (na == 0) return;
    for (int i = 0; i < na; i++) rank[i] = i;
    qsort(rank, na, sizeof(rank[0]), cmp);
    int at = 0;
    for (int r = 0; r < na; r++)
    {
        int i = rank[r];
        rows[r].name = (names + a[i].name) - POOLP;
        rows[r].start = (order + at) - by_artist_p;
        rows[r].count = a[i].count;
        for (int q = first[i]; q >= 0; q = p[q].next) order[at++] = p[q].song;
    }
    ART = (int)rows;
    NART = na;
    merged_from = P(0);
    int n = saved_count(0);                /* kept for the Stats screen */
    if (n != na) saved_count(na);
}

int x_lib_ready(void)
{
    lib_fresh();
    int r = lib_ready_orig();
    if (r) merge();
    return r;
}

/* for the home and stats screens; the saved library's header until it's loaded */
int lib_songs(int *artists, int *albums)
{
    static int h[10];
    if (NSONG > 0) { *artists = NART; *albums = P(300); return NUNIQ; }
    if (!h[0])
    {
        int fd = open("/.rockbox/asher/library.idx", O_RDONLY);
        h[0] = -1;
        if (fd >= 0) { if (read(fd, h, sizeof(h)) != (int)sizeof(h)) h[1] = 0; close(fd); }
    }
    *artists = saved_count(0); *albums = h[4];
    return h[1] > 0 ? h[2] : 0;
}

/* ---- an artist's page: SHUFFLE SONGS and PLAY IN ORDER on top ---- */
static struct { int *order, count; bool one; int cont; } sp;   /* as songs_list_ex keeps it */

static void ap_get(struct lst *l, int i, char *b, size_t n, char *sub, size_t subn)
{
    if (i >= 2) { songs_get(l, i - 2, b, n, sub, subn); return; }
    strlcpy(b, i ? "PLAY IN ORDER" : "SHUFFLE SONGS", n);
    if (sub) *sub = 0;
}
static int ap_style(struct lst *l, int i) { return i < 2 ? 1 : songs_style(l, i - 2); }
static int ap_hold(struct lst *l, int i) { return i < 2 ? 0 : songs_hold(l, i - 2); }
static int ap_art(struct lst *l, int i, char *b, size_t n) { return i < 2 ? -1 : songs_art(l, i - 2, b, n); }
static int ap_select(struct lst *l, int i)
{
    if (i >= 2) return songs_select(l, i - 2);
    if (i == 1)
    {
        if (global_settings.playlist_shuffle) { global_settings.playlist_shuffle = false; settings_save(); }
        if (asher_shufmode) { asher_shufmode = 0; asher_prefs_save(); }
    }
    return play_entries(sp.order, sp.count, 0, i == 0, 0);
}
int x_artist_page(const char *title, int *ord, int count, int letters, int cont)
{
    struct lst l;
    memset(&l, 0, sizeof(l));
    sp.order = ord; sp.count = count; sp.one = true; sp.cont = cont;
    l.title = title; l.count = count + 2;
    l.two_line = true; l.letter_jump = letters;
    l.get = ap_get; l.select = ap_select; l.data = &sp;
    l.style = ap_style; l.hold = ap_hold; l.art = ap_art;
    return list_run(&l);
}
