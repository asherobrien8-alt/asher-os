/* Asher OS Music section: Search, Artists, Albums, Playlists, Shuffle, All Songs.
 * A compact index of the music database (title, artist) is built once and
 * kept in RAM, so browsing and searching are instant. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "config.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "button.h"
#include "audio.h"
#include "misc.h"
#include "menu.h"
#include "splash.h"
#include "settings.h"
#include "playlist.h"
#include "tagcache.h"
#include "dir.h"
#include "file.h"
#include "core_alloc.h"
#include "asher_mem.h"
#include "strnatcmp.h"
#include "crc32.h"
#include "asher_prefs.h"
#include "asher_check.h"
#include "asher_quick.h"
#include "asher_media.h"
#include "gui/wps.h"
#include "playback.h"
#include "metadata.h"
#ifdef HAVE_DIRCACHE
#include "dircache.h"
#endif
#include "timefuncs.h"
#include "root_menu.h"
#include "asher_ui.h"
#include "asher_list.h"
#include "asher_music.h"
#include "asher_font3d.h"

/* ------------------------------------------------------------------ */
/* library index                                                       */
/* ------------------------------------------------------------------ */
struct lent   { int32_t idx; uint32_t title, artist, crc, album, aart; uint16_t trk; uint8_t dup; };
struct artist { uint32_t name; int start, count; };
#define VARIOUS 0xffffffffu      /* an album's songs are by different artists */
struct album  { uint32_t name, artist; int start, count; };

static int lib_handle = -1;
static int lib_n, lib_cap, lib_nart, lib_nalb, lib_res;
static int lib_u;               /* songs without duplicates (by_title / by_artist length) */
static size_t lib_size;
static long lib_dbcount = -1;
static struct lent *L;          /* entries */
static int *by_title, *by_artist, *results, *by_crc, *by_album;
static struct artist *A;
static struct album *AL;
static char *pool;
static size_t pool_used, pool_cap;
static bool rebuild_requested;

static void lib_free(void)
{
    if (lib_handle > 0) { core_unpin(lib_handle); asher_free(lib_handle); }
    lib_handle = -1;
    lib_n = lib_u = lib_nart = lib_nalb = lib_res = 0;
    lib_dbcount = -1;
}

static uint32_t pool_add(const char *s)
{
    size_t len = strlen(s) + 1;
    if (pool_used + len > pool_cap) return 0;   /* offset 0 is "" */
    uint32_t off = pool_used;
    memcpy(pool + off, s, len);
    pool_used += len;
    return off;
}

static const char *T(int e) { return pool + L[e].title; }
static const char *AR(int e) { return pool + L[e].artist; }
static const char *AB(int e) { return pool + L[e].album; }

static const char *skip_the(const char *s)
{
    return strncasecmp(s, "the ", 4) ? s : s + 4;
}
/* 2.7: what a title sorts by: no leading dots, dashes or brackets, no
 * "The", and "$" counts as an S ("$uicideboy$" files under S) */
static const char *sort_key(const char *s, char *buf, size_t n)
{
    while (*s && strchr(" .-_([{'\"#*+~!", *s)) s++;
    s = skip_the(s);
    size_t i = 0;
    for (; *s && i + 1 < n; s++) buf[i++] = *s == '$' ? 's' : *s;
    buf[i] = '\0';
    return buf;
}
static int cmp_title(const void *a, const void *b)
{
    char x[128], y[128];
    int r = strnatcasecmp(sort_key(T(*(const int *)a), x, sizeof(x)),
                          sort_key(T(*(const int *)b), y, sizeof(y)));
    return r ? r : strnatcasecmp(AR(*(const int *)a), AR(*(const int *)b));
}
static int cmp_artist(const void *a, const void *b)
{
    int r = strnatcasecmp(skip_the(AR(*(const int *)a)), skip_the(AR(*(const int *)b)));
    return r ? r : strnatcasecmp(T(*(const int *)a), T(*(const int *)b));
}
/* 2.8: albums A to Z (songs with no album last), each album's songs in
 * disc / track order */
static int cmp_album(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    bool nx = !AB(x)[0], ny = !AB(y)[0];
    if (nx != ny) return nx - ny;
    char kx[128], ky[128];
    int r = strnatcasecmp(sort_key(AB(x), kx, sizeof(kx)), sort_key(AB(y), ky, sizeof(ky)));
    if (!r) r = strcasecmp(AB(x), AB(y));
    if (!r) r = strcasecmp(pool + L[x].aart, pool + L[y].aart);
    if (!r) r = (int)L[x].trk - (int)L[y].trk;
    return r ? r : cmp_title(a, b);
}

/* ---- duplicate finding: the same song stored more than once -------- */
/* a title/artist cut down to what makes it that song: lower case letters
 * and digits only, no track number in front, no "The", and none of the
 * tags copies pick up ("(Remastered 2011)", "[Explicit]", "(1)", "copy",
 * "feat. ..."). Live / remix / acoustic versions stay different songs. */
static bool tag_is_junk(const char *s, int n)
{
    static const char *const junk[] = { "remaster", "explicit", "clean", "feat", "ft.",
        "with ", "official", "audio", "video", "lyric", "hq", "hd", "bonus", "deluxe",
        "album version", "single version", "radio edit", "mono", "stereo", "copy", "version" };
    static const char *const keep[] = { "live", "remix", "mix", "acoustic", "instrumental",
        "demo", "cover", "karaoke", "slowed", "sped", "reverb", "nightcore", "edit)" };
    char t[64]; int m = 0;
    for (int i = 0; i < n && m < 63; i++) t[m++] = tolower((unsigned char)s[i]);
    t[m] = '\0';
    bool digits = m > 0;
    for (int i = 0; i < m; i++) if (!isdigit((unsigned char)t[i]) && t[i] != ' ') digits = false;
    if (digits) return true;                       /* "(1)", "(2)", "(2011)" */
    for (unsigned i = 0; i < sizeof(keep) / sizeof(*keep); i++)
        if (strstr(t, keep[i]) && !strstr(t, "remaster")) return false;
    for (unsigned i = 0; i < sizeof(junk) / sizeof(*junk); i++)
        if (strstr(t, junk[i])) return true;
    return false;
}
static void dup_key(const char *s, char *out, int n, bool artist)
{
    int o = 0;
    while (*s == ' ') s++;
    if (!artist)
    {
        /* "01 Song", "01. Song", "1-03 Song", "01 - Song" */
        const char *q = s; int d = 0;
        while (isdigit((unsigned char)*q) && d < 3) { q++; d++; }
        if (d && *q == '-' && isdigit((unsigned char)q[1]))
            { q++; while (isdigit((unsigned char)*q)) q++; }
        if (d && (*q == ' ' || *q == '.' || *q == '_' || *q == '-'))
        {
            while (*q == ' ' || *q == '.' || *q == '_' || *q == '-') q++;
            if (*q) s = q;
        }
    }
    if (!strncasecmp(s, "the ", 4)) s += 4;
    for (const char *p = s; *p && o < n - 1; p++)
    {
        unsigned char c = *p;
        if (c == '(' || c == '[' || c == '{')
        {
            char close = c == '(' ? ')' : c == '[' ? ']' : '}';
            const char *e = strchr(p + 1, close);
            if (e && tag_is_junk(p + 1, e - p - 1)) { p = e; continue; }
            if (!e && tag_is_junk(p + 1, strlen(p + 1))) break;
            continue;
        }
        if (c == ' ' || c == '-' || c == ',' || c == '&' || c == ';' || c == '/')
        {
            const char *w = p; while (*w == ' ' || *w == '-' || *w == ',') w++;
            if (artist)
            {
                /* only the main artist: "A feat. B", "A, B", "A & B", "A x B" */
                if (c == ',' || c == '&' || c == ';' || c == '/') break;
                if (!strncasecmp(w, "feat", 4) || !strncasecmp(w, "ft.", 3)
                    || !strncasecmp(w, "ft ", 3) || !strncasecmp(w, "x ", 2)
                    || !strncasecmp(w, "with ", 5)) break;
            }
            else
            {
                if (!strncasecmp(w, "feat", 4) || !strncasecmp(w, "ft.", 3)
                    || !strncasecmp(w, "ft ", 3)) break;
                /* " - Remastered 2011", " copy" at the very end */
                if (c == '-' && tag_is_junk(w, strlen(w))) break;
                if (!strcasecmp(w, "copy")) break;
            }
            continue;
        }
        if (isalnum(c)) out[o++] = tolower(c);
        else if (c >= 0x80) out[o++] = c;          /* accents / other scripts as is */
    }
    out[o] = '\0';
    if (!o && n > 1) { strlcpy(out, s, n); }       /* nothing left: use it whole */
}
static bool unknown_artist(int e) { return !strcmp(AR(e), "Unknown Artist"); }
static int cmp_dup(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    char ka[96], kb[96];
    dup_key(T(x), ka, sizeof(ka), false);
    dup_key(T(y), kb, sizeof(kb), false);
    int r = strcmp(ka, kb);
    if (r) return r;
    bool ux = unknown_artist(x), uy = unknown_artist(y);
    if (ux != uy) return ux - uy;                  /* tagged copies first */
    dup_key(AR(x), ka, sizeof(ka), true);
    dup_key(AR(y), kb, sizeof(kb), true);
    r = strcmp(ka, kb);
    return r ? r : x - y;                          /* the first one found stays */
}

static int cmp_crc(const void *a, const void *b)
{
    uint32_t x = L[*(const int *)a].crc, y = L[*(const int *)b].crc;
    return x < y ? -1 : x > y;
}

/* 2.8: who made a song that isn't in the library (yet): read its tags */
static bool file_artist(const char *path, char *buf, size_t n)
{
    static struct mp3entry id3;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    bool ok = get_metadata(&id3, fd, path);
    close(fd);
    const char *a = !ok ? NULL : (id3.artist && id3.artist[0]) ? id3.artist
                  : (id3.albumartist && id3.albumartist[0]) ? id3.albumartist : NULL;
    if (a) strlcpy(buf, a, n);
    return a != NULL;
}

/* the library entry for a file, so folders can show real song names */
static int lib_find(const char *path)
{
    if (lib_handle <= 0 || !lib_n) return -1;
    uint32_t c = crc_32(path, strlen(path), 0xffffffff);
    int lo = 0, hi = lib_n - 1;
    while (lo <= hi)
    {
        int mid = (lo + hi) / 2;
        uint32_t v = L[by_crc[mid]].crc;
        if (v == c) return by_crc[mid];
        if (v < c) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

/* the spinning record player: call as often as you like while working,
 * it only redraws when the animation moves on a frame. Always just one
 * calm line of text ("LOADING"), so nothing jumps around. */
static long load_start, load_last;
static int load_frame = -1;
static void loading_screen(const char *line1, const char *line2)
{
    if (!load_start || TIME_AFTER(current_tick, load_last + HZ))
        { load_start = current_tick; load_frame = -1; }
    load_last = current_tick;
    load_frame = (current_tick - load_start) / aui_loading_ticks(LDR_MUSIC);
    /* only the "build the library" screen keeps its own words */
    bool building = line1 && !strncmp(line1, "BUILDING", 8);
    aui_loading(LDR_MUSIC, building ? line1 : "LOADING",
                building ? line2 : NULL, load_start, false);
}
static void loading_tick(const char *line1, const char *line2)
{
    long f = (current_tick - load_start) / aui_loading_ticks(LDR_MUSIC);
    if (TIME_AFTER(current_tick, load_last + HZ) || f != load_frame)
        loading_screen(line1, line2);
    else
        load_last = current_tick;
}

bool asher_np_skip_intro;

/* playback was started: keep the record player going until the song is
 * actually loaded (at least a moment, so it never just flashes) */
static int playback_started(void)
{
    long t0 = current_tick;
    while (TIME_BEFORE(current_tick, t0 + HZ * 4)
           && !audio_current_track())    /* 2.7.6: straight in once it's ready */
    {
        loading_tick("LOADING", NULL);
        sleep(1);
    }
    aui_end();
    asher_np_skip_intro = true;
    /* Now Playing opens on top of this list, so Menu comes back here */
    asher_nowplaying();
    return 0;
}

/* ---- the play queue survives starting something else ---------------
 * Queued songs are kept aside when a new playlist is made and put back in
 * front of it once it starts, so songs queued from different playlists
 * stay in one queue */
#define QKEEP 60
static char qk_path[QKEEP][MAX_PATH];
static int qk_n;
static bool qk_front;      /* put them first, before the new list's first song */
static void queue_keep(void)
{
    struct playlist_info *pl = playlist_get_current();
    struct playlist_track_info info;
    if (qk_front) return;              /* already set aside (queue_start) */
    qk_n = 0;
    if (!pl->started || pl->amount <= 0 || pl->index < 0) return;
    for (int ahead = 1; pl->index + ahead < pl->amount && qk_n < QKEEP; ahead++)
        if (playlist_is_queued_ahead(ahead)
            && playlist_get_track_info(NULL, pl->index + ahead, &info) >= 0)
            strlcpy(qk_path[qk_n++], info.filename, MAX_PATH);
}
static void queue_restore(void)
{
    for (int k = 0; k < qk_n; k++)
        playlist_insert_track(NULL, qk_path[k], PLAYLIST_INSERT, true, k == qk_n - 1);
    qk_n = 0;
}
/* a queued song that will play first anyway (left out of the shuffle) */
static bool queued_first(const char *path)
{
    if (!qk_front) return false;
    for (int k = 0; k < qk_n; k++)
        if (!strcmp(qk_path[k], path)) return true;
    return false;
}
/* a new playlist, keeping what's queued */
static int new_playlist(void)
{
    queue_keep();
    return playlist_create(NULL, NULL);
}
/* songs added while nothing was loaded: the list waits for Play */
bool asher_queue_unstarted;
static int shuffle_all(void);
/* Play on that waiting queue: play the queued songs, then keep going with
 * a shuffle of every song (it used to stop after the last one) */
void asher_queue_start(void)
{
    struct playlist_track_info info;
    int n = playlist_amount();
    asher_queue_unstarted = false;
    qk_n = 0;
    for (int i = 0; i < n && qk_n < QKEEP; i++)
        if (playlist_get_track_info(NULL, i, &info) >= 0)
            strlcpy(qk_path[qk_n++], info.filename, MAX_PATH);
    if (qk_n == 0) return;
    qk_front = true;
    if (shuffle_all() <= 0 && qk_front)
    {
        /* couldn't make the shuffle: just play what was queued */
        qk_front = false;
        qk_n = 0;
        playlist_start(0, 0, 0);
    }
}

/* start the current playlist at 'start'; honours the Shuffle setting.
 * force_shuffle: shuffle everything (the Shuffle item) */
static bool keep_order;     /* the list is already in play order: don't reshuffle */
static int begin_play(int start, bool force_shuffle)
{
    if (force_shuffle && !global_settings.playlist_shuffle)
    {
        global_settings.playlist_shuffle = true;
        settings_save();
    }
    if (force_shuffle && asher_shufmode == SHUF_OFF)
    {
        asher_shufmode = SHUF_SONGS;
        asher_prefs_save();
    }
    if (global_settings.playlist_shuffle && !keep_order)
    {
        int r = playlist_shuffle(current_tick, force_shuffle ? -1 : start);
        start = force_shuffle ? 0 : r;
    }
    keep_order = false;
    asher_queue_unstarted = false;
    if (qk_front)
    {
        /* the queue comes first, then the (shuffled) list carries on */
        qk_front = false;
        for (int k = 0; k < qk_n; k++)
            playlist_insert_track(NULL, qk_path[k], k, true, k == qk_n - 1);
        qk_n = 0;
        playlist_start(0, 0, 0);
        return playback_started();
    }
    playlist_start(start, 0, 0);
    queue_restore();
    return playback_started();
}

/* turn shuffle on/off, also for what is playing right now */
void asher_shuffle_set(bool on)
{
    struct playlist_info *pl = playlist_get_current();
    global_settings.playlist_shuffle = on;
    if (pl->started && (audio_status() & AUDIO_STATUS_PLAY))
    {
        if (on) playlist_randomise(pl, current_tick, true);
        else    playlist_sort(pl, true);
    }
    settings_save();
    if (on != (asher_shufmode != SHUF_OFF))
    {
        asher_shufmode = on ? SHUF_SONGS : SHUF_OFF;
        asher_prefs_save();
    }
}

static int shuffle_set_item(void *p)
{
    asher_shuffle_set((int)(intptr_t)p != 0);
    splash(HZ, global_settings.playlist_shuffle ? "Shuffle: On" : "Shuffle: Off");
    return 0;
}
static int shuffle_get(void) { return global_settings.playlist_shuffle ? 1 : 0; }
ASHER_CHOICE(shf1, "On", shuffle_set_item, 1, shuffle_get, 1);
ASHER_CHOICE(shf0, "Off", shuffle_set_item, 0, shuffle_get, 0);
MAKE_MENU(asher_shuffle_item, "Shuffle", NULL, Icon_NOICON, &shf1, &shf0);

/* where everything lives inside the one memory block */
static void lib_layout(int n)
{
    char *base = core_get_data_pinned(lib_handle);   /* stays pinned */
    L = (struct lent *)base;
    by_title = (int *)(L + n);
    by_artist = by_title + n;
    results = by_artist + n;
    by_crc = results + n;
    by_album = by_crc + n;
    A = (struct artist *)(by_album + n);
    AL = (struct album *)(A + n);
    pool = (char *)(AL + n);
}

/* The finished index is saved to the drive, so the next time the iPod
 * starts, opening All Songs / Artists / Search takes a moment instead of
 * reading the whole music database again (very slow on older iPods). */
#define LIB_CACHE "/.rockbox/asher/library.idx"
#define DB_IDX    "/.rockbox/database_idx.tcd"
struct lib_hdr { char magic[4]; int32_t n, u, nart, nalb, dbcount; uint32_t pool_used, pool_cap, size, dbsize; };

static uint32_t db_size(void)
{
    int fd = open(DB_IDX, O_RDONLY);
    if (fd < 0) return 0;
    uint32_t sz = (uint32_t)lseek(fd, 0, SEEK_END);
    close(fd);
    return sz;
}

static void lib_cache_save(void)
{
    struct lib_hdr h = { { 'A', 'L', 'B', '6' }, lib_n, lib_u, lib_nart, lib_nalb, lib_dbcount,
                         pool_used, pool_cap, lib_size, db_size() };
    int fd = open(LIB_CACHE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;
    bool ok = write(fd, &h, sizeof(h)) == sizeof(h)
              && write(fd, core_get_data(lib_handle), lib_size) == (ssize_t)lib_size;
    close(fd);
    if (!ok) remove(LIB_CACHE);
}

static bool lib_cache_load(long dbcount)
{
    struct lib_hdr h;
    int fd = open(LIB_CACHE, O_RDONLY);
    if (fd < 0) return false;
    if (read(fd, &h, sizeof(h)) != sizeof(h) || memcmp(h.magic, "ALB6", 4)
        || h.dbcount != dbcount || h.dbsize != db_size() || h.n <= 0)
        { close(fd); return false; }
    lib_free();
    lib_handle = asher_alloc(h.size);
    if (lib_handle <= 0) { lib_handle = -1; close(fd); return false; }
    lib_layout(h.n);
    bool ok = read(fd, (void *)L, h.size) == (ssize_t)h.size;
    close(fd);
    if (!ok) { lib_free(); return false; }
    lib_size = h.size; lib_n = h.n; lib_u = h.u; lib_nart = h.nart; lib_nalb = h.nalb;
    lib_cap = h.n; pool_used = h.pool_used; pool_cap = h.pool_cap;
    lib_dbcount = h.dbcount;
    return true;
}

static bool lib_build(void)
{
    struct tagcache_search tcs;
    static char fname[MAX_PATH];
    char tb[128], ab[128], al[128], aa[128], msg[48];
    int n, i = 0;

    if (!tagcache_search(&tcs, tag_filename)) return false;
    n = tcs.entry_count;
    if (n <= 0) { tagcache_search_finish(&tcs); return false; }

    lib_free();
    pool_cap = (size_t)n * 96 + 4096;              /* 2.8: + album names */
    if (pool_cap > 4 * 1024 * 1024) pool_cap = 4 * 1024 * 1024;
    size_t sz = (size_t)n * (sizeof(struct lent) + 5 * sizeof(int) + sizeof(struct artist)
                             + sizeof(struct album))
                + pool_cap + 64;
    lib_handle = asher_alloc(sz);
    if (lib_handle <= 0) { tagcache_search_finish(&tcs); lib_handle = -1; return false; }
    lib_size = sz;
    lib_layout(n);
    pool[0] = '\0';
    pool_used = 1;
    lib_cap = n;

    while (i < n && tagcache_get_next(&tcs, fname, sizeof(fname)))
    {
        int32_t idx = tcs.idx_id;
        if (!tagcache_retrieve(&tcs, idx, tag_title, tb, sizeof(tb)) || !tb[0]
            || !strcmp(tb, UNTAGGED))
        {
            const char *b = strrchr(fname, '/');
            strlcpy(tb, b ? b + 1 : fname, sizeof(tb));
            char *dot = strrchr(tb, '.');
            if (dot && dot != tb) *dot = '\0';
        }
        {
            /* 2.7: no track numbers in front of names, so A to Z works */
            const char *c = aui_skip_tracknum(tb);
            if (c != tb) memmove(tb, c, strlen(c) + 1);
        }
        if (!tagcache_retrieve(&tcs, idx, tag_artist, ab, sizeof(ab)) || !ab[0]
            || !strcmp(ab, UNTAGGED))
            strlcpy(ab, "Unknown Artist", sizeof(ab));
        if (!tagcache_retrieve(&tcs, idx, tag_album, al, sizeof(al)) || !strcmp(al, UNTAGGED))
            al[0] = '\0';
        if (!tagcache_retrieve(&tcs, idx, tag_albumartist, aa, sizeof(aa)) || !strcmp(aa, UNTAGGED))
            aa[0] = '\0';
        {
            long tn = tagcache_get_numeric(&tcs, tag_tracknumber);
            long dn = tagcache_get_numeric(&tcs, tag_discnumber);
            if (tn < 0 || tn > 999) tn = 999;       /* no number: after the numbered ones */
            if (dn < 1 || dn > 60) dn = 1;
            L[i].trk = (uint16_t)((dn - 1) * 1000 + tn);
        }
        L[i].album = al[0] ? pool_add(al) : 0;
        L[i].aart = aa[0] ? pool_add(aa) : 0;
        L[i].idx = idx;
        L[i].dup = 0;
        L[i].crc = crc_32(fname, strlen(fname), 0xffffffff);
        L[i].title = pool_add(tb);
        L[i].artist = pool_add(ab);
        by_title[i] = by_artist[i] = i;
        i++;
        if ((i & 63) == 0)
        {
            snprintf(msg, sizeof(msg), "%d of %d songs", i, n);
            loading_screen("LOADING LIBRARY", msg);
            yield();
        }
        else if ((i & 7) == 0)
            loading_tick("LOADING LIBRARY", NULL);
    }
    tagcache_search_finish(&tcs);
    lib_n = i;
    lib_dbcount = n;

    for (int k = 0; k < lib_n; k++) by_crc[k] = k;
    qsort(by_crc, lib_n, sizeof(int), cmp_crc);
    /* the same song more than once (same cleaned-up name and main artist,
     * or a copy with no artist next to a tagged one): keep only one */
    loading_screen("LOADING LIBRARY", "finding duplicates");
    qsort(by_artist, lib_n, sizeof(int), cmp_dup);
    {
        char kt[96], ka[96], pt[96] = "", pa[96] = "";
        bool group_kept = false;
        for (int k = 0; k < lib_n; k++)
        {
            int e = by_artist[k];
            dup_key(T(e), kt, sizeof(kt), false);
            bool same_title = !strcmp(kt, pt);
            if (!same_title) { strcpy(pt, kt); pa[0] = '\0'; group_kept = false; }
            if (unknown_artist(e))
            {
                if (group_kept) L[e].dup = 1;
                else group_kept = true;
                continue;
            }
            dup_key(AR(e), ka, sizeof(ka), true);
            if (group_kept && !strcmp(ka, pa)) L[e].dup = 1;
            else { strcpy(pa, ka); group_kept = true; }
            if ((k & 255) == 0) yield();
        }
    }
    for (int k = 0; k < lib_n; k++) by_artist[k] = k;
    qsort(by_title, lib_n, sizeof(int), cmp_title);
    qsort(by_artist, lib_n, sizeof(int), cmp_artist);
    lib_u = 0;
    for (int k = 0; k < lib_n; k++)
        if (!L[by_title[k]].dup) by_title[lib_u++] = by_title[k];
    int u2 = 0;
    for (int k = 0; k < lib_n; k++)
        if (!L[by_artist[k]].dup) by_artist[u2++] = by_artist[k];
    lib_nart = 0;
    for (int k = 0; k < lib_u; k++)
    {
        int e = by_artist[k];
        if (lib_nart && !strcasecmp(pool + A[lib_nart - 1].name, AR(e)))
            A[lib_nart - 1].count++;
        else
        {
            A[lib_nart].name = L[e].artist;
            A[lib_nart].start = k;
            A[lib_nart].count = 1;
            lib_nart++;
        }
    }
    /* 2.8: albums (same album name + album artist; without an album artist
     * tag, songs with the same album name go together) */
    for (int k = 0; k < lib_u; k++) by_album[k] = by_title[k];
    qsort(by_album, lib_u, sizeof(int), cmp_album);
    lib_nalb = 0;
    for (int k = 0; k < lib_u; k++)
    {
        int e = by_album[k];
        struct album *g = lib_nalb ? &AL[lib_nalb - 1] : NULL;
        if (g && !strcasecmp(pool + g->name, AB(e))
            && !strcasecmp(pool + L[by_album[g->start]].aart, pool + L[e].aart))
        {
            g->count++;
            if (g->artist != VARIOUS && !L[e].aart && strcasecmp(pool + g->artist, AR(e)))
                g->artist = VARIOUS;
        }
        else
        {
            g = &AL[lib_nalb++];
            g->name = L[e].album;
            g->artist = L[e].aart ? L[e].aart : L[e].artist;
            g->start = k;
            g->count = 1;
        }
    }
    lib_cache_save();
    return lib_n > 0;
}

/* make sure the database is ready and our index is current */
static bool library_ready(void)
{
    struct tagcache_search tcs;
    if (!tagcache_is_usable())
    {
        struct tagcache_stat *st = tagcache_get_stat();
        aui_begin();
        while (!tagcache_is_usable())
        {
            char msg[64];
            st = tagcache_get_stat();
            /* 2.5.5: right after start-up the database is still being
             * opened (a hard drive takes a few seconds to spin up). That
             * used to look like "no database" and wiped and rebuilt the
             * whole library every time, and saving the rebuilt library
             * then stopped the music. Now it waits for the check, and only
             * builds a library when there really isn't one */
            bool checked = st->initialized && (st->ready || st->readyvalid);
            if (checked && !st->ready && st->commit_step == 0
                && !st->commit_delayed && !rebuild_requested)
            {
                rebuild_requested = true;
                tagcache_rebuild();
            }
            if (!checked)
                snprintf(msg, sizeof(msg), "Opening your library...");
            else if (st->commit_delayed && audio_status() != 0)
                snprintf(msg, sizeof(msg), "Finishes when the music stops");
            else if (st->commit_delayed)
                snprintf(msg, sizeof(msg), "Restart your iPod to finish");
            else if (st->commit_step > 0)
                snprintf(msg, sizeof(msg), "Finishing up... step %d", st->commit_step);
            else
                snprintf(msg, sizeof(msg), "Found %d files so far", st->processed_entries);
            loading_screen("BUILDING LIBRARY", msg);
            int a = get_action(CONTEXT_STD, aui_loading_ticks(LDR_MUSIC));
            if (a == ACTION_STD_QUICKSCREEN) { asher_music_mode(); continue; }  /* 2.6.2 */
            if (a == ACTION_STD_CANCEL || a == ACTION_STD_MENU) { aui_end(); return false; }
            if (a != ACTION_NONE) default_event_handler(a);
        }
        aui_end();
    }
    if (lib_handle > 0)
    {
        if (!tagcache_search(&tcs, tag_filename)) return lib_n > 0;
        long cnt = tcs.entry_count;
        tagcache_search_finish(&tcs);
        if (cnt == lib_dbcount) return lib_n > 0;
    }
    aui_begin();
    loading_screen("LOADING LIBRARY", NULL);
    bool ok = false;
    if (tagcache_search(&tcs, tag_filename))
    {
        long cnt = tcs.entry_count;
        tagcache_search_finish(&tcs);
        ok = lib_cache_load(cnt);
    }
    if (!ok) ok = lib_build();
    aui_end();
    if (!ok) splash(2 * HZ, "No songs found");
    return ok;
}

/* ------------------------------------------------------------------ */
/* playing                                                             */
/* ------------------------------------------------------------------ */
/* how many songs the play queue can take */
static int queue_cap(void)
{
    int cap = MAX(1, global_settings.max_files_in_playlist - 1);
#if CONFIG_CPU == PP5022 || CONFIG_CPU == PP5020
    if (cap > 3000) cap = 3000;      /* the 5th gen fills its queue slowly */
#endif
    return cap;
}

/* 2.8.1: what plays after the song you pick */
enum { CONT_NONE,      /* the list as before (Shuffle, or the list goes round) */
       CONT_LIST,      /* the rest of this list (an album, an artist), then everything shuffled */
       CONT_ONE };     /* just this song (All Songs, Search), then everything shuffled */
#define CONT_TAIL 250  /* how many shuffled songs follow (~15 hours; keeps loading quick) */

static int play_entries_ex(const int *order, int count, int start, bool shuffle, int cont);
static int play_entries(const int *order, int count, int start, bool shuffle)
{
    return play_entries_ex(order, count, start, shuffle, CONT_NONE);
}
static int play_entries_ex(const int *order, int count, int start, bool shuffle, int cont)
{
    /* shuffle = the Shuffle item: everything, in random order */
    struct tagcache_search tcs;
    struct playlist_insert_context ctx;
    static char path[MAX_PATH];
    int added = 0, newstart = 0;

    if (count <= 0) return 0;
    const char *msg = shuffle ? "SHUFFLING" : "LOADING MUSIC";
    aui_begin();
    loading_screen(msg, NULL);
    if (new_playlist() < 0 || !tagcache_search(&tcs, tag_filename))
        { aui_end(); return 0; }
    if (playlist_insert_context_create(NULL, &ctx, PLAYLIST_INSERT_LAST, false, false) < 0)
        { tagcache_search_finish(&tcs); aui_end(); return 0; }
    /* skip songs that were deleted since the library was built (they make
     * playback stop); only when the folder cache makes checking instant */
    bool check = false;
#ifdef HAVE_DIRCACHE
    struct dircache_info dci;
    dircache_get_info(&dci);
    check = dci.status == DIRCACHE_READY;
#endif
    /* the play queue has a size limit (smaller and slower to fill on the
     * 5th gen): play up to that many, starting at the chosen song, or for
     * Shuffle a spread from across the whole library */
    int cap = queue_cap();
    if (cont != CONT_NONE)
    {
        /* from the chosen song to the end of the list (or only that song),
         * then a random pick from the whole library */
        order += start;
        count = cont == CONT_ONE ? 1 : count - start;
        start = 0;
        if (count > cap - CONT_TAIL) count = MAX(1, cap - CONT_TAIL);
    }
    int take = MIN(count, cap);
    int stride = 1, first = start;
    if (shuffle && count > cap)
    {
        stride = count / cap;
        first = (int)(current_tick % (unsigned)stride);
    }
    else if (!shuffle && count > cap)
        first = start;
    else
        first = 0;
    for (int j = 0; j < take; j++)
    {
        int k = (shuffle && count > cap) ? first + j * stride
              : (count > cap ? (first + j) % count : j);
        if (k >= count) break;
        if (tagcache_retrieve(&tcs, L[order[k]].idx, tag_filename, path, sizeof(path))
            && path[0] && (!check || file_exists(path)) && !queued_first(path))
        {
            if (playlist_insert_context_add(&ctx, path) < 0)
                break;                      /* queue full: play what fits */
            if (k == start) newstart = added;
            added++;
        }
        if ((j & 15) == 0) loading_tick(msg, NULL);
    }
    if (cont != CONT_NONE && added > 0 && lib_u > count)
    {
        /* the shuffled rest: random library songs, none twice and none from the list */
        static int picked[CONT_TAIL];
        int want = MIN(CONT_TAIL, lib_u - count), got = 0;
        srand(current_tick);
        for (int tries = 0; got < want && tries < want * 20; tries++)
        {
            int e = by_title[rand() % lib_u];
            bool dup = false;
            for (int k = 0; k < count && !dup; k++) dup = order[k] == e;
            for (int k = 0; k < got && !dup; k++) dup = picked[k] == e;
            if (dup) continue;
            picked[got++] = e;
            if (tagcache_retrieve(&tcs, L[e].idx, tag_filename, path, sizeof(path))
                && path[0] && (!check || file_exists(path)))
            {
                if (playlist_insert_context_add(&ctx, path) < 0) break;
                added++;
            }
            if ((got & 15) == 0) loading_tick(msg, NULL);
        }
        keep_order = true;          /* the list in its order, the rest already shuffled */
    }
    playlist_insert_context_release(&ctx);
    tagcache_search_finish(&tcs);
    if (added == 0) { aui_end(); splash(2 * HZ, "Couldn't load those songs"); return 0; }
    loading_screen(msg, NULL);
    return begin_play(newstart, shuffle);
}

static int shuffle_all(void)
{
    if (tagcache_is_usable() && library_ready())
        return play_entries(by_title, lib_u, 0, true);
    /* no database yet: shuffle every song on the disk */
    aui_begin();
    loading_screen("SHUFFLING", NULL);
    new_playlist();
    playlist_insert_directory(NULL, "/", PLAYLIST_INSERT_LAST, false, true, NULL);
    if (playlist_amount() > 0)
        return begin_play(0, true);
    aui_end();
    splash(2 * HZ, "No songs found");
    return 0;
}

/* ------------------------------------------------------------------ */
/* songs list (All Songs, an artist's songs)                           */
/* ------------------------------------------------------------------ */
static const char *now_path(void)
{
    struct mp3entry *id3 = audio_current_track();
    return ((audio_status() & AUDIO_STATUS_PLAY) && id3) ? id3->path : "";
}

/* 2.5.7: is this file the song that's playing right now? */
static bool is_now_playing(const char *path)
{
    const char *p = now_path();
    return p[0] && path && path[0] && !strcasecmp(p, path);
}

/* picking the song that's already playing opens Now Playing instead of
 * starting it over */
static int open_now_playing(void)
{
    asher_np_skip_intro = true;
    asher_nowplaying();
    return 0;
}

/* ------------------------------------------------------------------ */
/* the song menu (hold Play on a song) and the play queue              */
/* ------------------------------------------------------------------ */
/* the file of a library song */
static bool lib_path(int e, char *buf, size_t n)
{
    struct tagcache_search tcs;
    bool ok = false;
    if (e < 0 || !tagcache_search(&tcs, tag_filename)) return false;
    ok = tagcache_retrieve(&tcs, L[e].idx, tag_filename, buf, n) && buf[0];
    tagcache_search_finish(&tcs);
    return ok;
}

/* add a song to the queue: it plays after the current song (and after
 * anything queued before it), then the playlist carries on as before */
static void queue_add(const char *path)
{
    struct playlist_info *pl = playlist_get_current();
    loading_screen("LOADING", NULL);            /* the record player */
    if (!(audio_status() & AUDIO_STATUS_PLAY) && (!pl->started || playlist_amount() <= 0
                                                  || asher_queue_unstarted))
    {
        /* nothing loaded at all: start a list that waits for Play, so
         * adding a song never starts it by itself */
        if ((asher_queue_unstarted || playlist_create(NULL, NULL) >= 0)
            && playlist_insert_track(NULL, path, PLAYLIST_INSERT_LAST, false, true) >= 0)
        {
            asher_queue_unstarted = true;
            int n = playlist_amount();
            if (n <= 1) splash(HZ * 3 / 2, "Queued - press Play");
            else splashf(HZ * 3 / 2, "Queued (%d) - press Play", n);
        }
        else
            splash(HZ * 3 / 2, "Couldn't add that song");
        return;
    }
    /* something is playing (or paused): it plays after the current song,
     * or right away if you skip */
    if (playlist_insert_track(NULL, path, PLAYLIST_INSERT, true, true) < 0)
    {
        splash(HZ * 3 / 2, "Couldn't add that song");
        return;
    }
    int n = playlist_queued_ahead();
    if (n <= 1) splash(HZ, "Added to Queue");
    else splashf(HZ, "Added to Queue (%d)", n);
}

static void queue_cancel(void)
{
    loading_screen("LOADING", NULL);
    int k = playlist_cancel_queue();
    if (k == 1) splash(HZ, "Queue cleared");
    else splashf(HZ, "Queue cleared (%d)", k);
}

static void add_to_playlist(const char *path, const char *name);   /* below */
static void remove_from_playlist(const char *path, const char *name);

/* the menu itself; name is shown under the title. no_queue: the song is
 * the one playing (it can go in a playlist, not in the queue) */
static int song_menu_ex(const char *path, const char *name, bool no_queue)
{
    const char *items[4];
    int act[4], n = 0;
    if (path && !no_queue) { items[n] = "Add to Queue"; act[n++] = 1; }
    if (path) { items[n] = "Add to Playlist"; act[n++] = 3; }
    if (path) { items[n] = "Remove from Playlist"; act[n++] = 4; }
    if (playlist_queued_ahead() > 0) { items[n] = "Cancel Queue"; act[n++] = 2; }
    if (n == 0) return 0;
    int r = asher_popup("SONG", name ? name : "", items, n);
    if (r < 0) return 0;
    if (act[r] == 1) queue_add(path);
    else if (act[r] == 3) add_to_playlist(path, name);
    else if (act[r] == 4) remove_from_playlist(path, name);
    else queue_cancel();
    return 0;
}
static int song_menu(const char *path, const char *name)
{
    return song_menu_ex(path, name, false);
}
static int song_menu_lib(int e)
{
    static char path[MAX_PATH];
    if (!lib_path(e, path, sizeof(path)))
    {
        splash(HZ * 3 / 2, "Couldn't find that song");
        return 0;
    }
    return song_menu(path, T(e));
}

struct songs { const int *order; int count; bool show_artist; int cont; };

static void songs_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    struct songs *s = l->data;
    int e = s->order[i];
    strlcpy(buf, T(e), n);
    if (sub) strlcpy(sub, AR(e), subn);
}
static int songs_select(struct aui_list *l, int i)
{
    struct songs *s = l->data;
    /* 2.5.7: the song that's playing just opens Now Playing */
    const char *p = now_path();
    if (p[0] && lib_find(p) == s->order[i])
        return open_now_playing();
    return play_entries_ex(s->order, s->count, i, false, s->cont);
}
static int songs_style(struct aui_list *l, int i)
{
    static char last[MAX_PATH];
    static int e_playing = -1;
    struct songs *s = l->data;
    const char *p = now_path();
    if (strcmp(p, last))
    {
        strlcpy(last, p, sizeof(last));
        e_playing = p[0] ? lib_find(p) : -1;
    }
    return (e_playing >= 0 && s->order[i] == e_playing) ? AUI_ROW_DOT : 0;
}
static int songs_hold(struct aui_list *l, int i)
{
    struct songs *s = l->data;
    return song_menu_lib(s->order[i]);
}
/* 2.5.9: the "Song Lists" scroll speed is only for lists of your music
 * (songs, artists, a playlist's songs, the queue); the Music menu itself
 * and the lists of playlists use "Everything Else" */
static int music_list_run(struct aui_list *l, int zone)
{
    int z = asher_wheel_zone_get();
    asher_wheel_zone(zone);
    int r = aui_list_run(l);
    asher_wheel_zone(z);
    return r;
}
/* letters: the list is A to Z by song name, so the wheel can jump by letter */
static int songs_list_ex(const char *title, const int *order, int count, bool letters, int cont)
{
    struct songs s = { order, count, true, cont };
    struct aui_list l = { 0 };
    l.title = title; l.count = count; l.two_line = true;
    l.letter_jump = letters;
    l.get = songs_get; l.select = songs_select; l.data = &s; l.style = songs_style;
    l.hold = songs_hold;
    return music_list_run(&l, WZ_MUSIC);
}
static int songs_list(const char *title, const int *order, int count, int cont)
{
    return songs_list_ex(title, order, count, asher_organize == ORG_ALPHA, cont);
}

/* ------------------------------------------------------------------ */
/* artists                                                             */
/* ------------------------------------------------------------------ */
static void artist_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    strlcpy(buf, pool + A[i].name, n);
    if (sub) snprintf(sub, subn, A[i].count == 1 ? "%d song" : "%d songs", A[i].count);
}
static int artist_select(struct aui_list *l, int i)
{
    (void)l;
    int r = songs_list(pool + A[i].name, by_artist + A[i].start, A[i].count, CONT_LIST);
    return r > 0 ? r : 0;
}
static int artists(void)
{
    struct aui_list l = { 0 };
    l.title = "Artists"; l.count = lib_nart; l.two_line = true; l.chevrons = true;
    l.letter_jump = true; l.get = artist_get; l.select = artist_select;
    return music_list_run(&l, WZ_MUSIC);
}

/* ------------------------------------------------------------------ */
/* albums (2.8)                                                        */
/* ------------------------------------------------------------------ */
static const char *album_name(int i) { return pool[AL[i].name] ? pool + AL[i].name : "Unknown Album"; }
static void album_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    strlcpy(buf, album_name(i), n);
    if (sub)
        snprintf(sub, subn, AL[i].count == 1 ? "%s  -  %d song" : "%s  -  %d songs",
                 AL[i].artist == VARIOUS ? "Various Artists" : pool + AL[i].artist, AL[i].count);
}
static int album_select(struct aui_list *l, int i)
{
    (void)l;
    /* in track order, with who made each song under its name */
    int r = songs_list_ex(album_name(i), by_album + AL[i].start, AL[i].count, false, CONT_LIST);
    return r > 0 ? r : 0;
}
static int albums(void)
{
    struct aui_list l = { 0 };
    l.title = "Albums"; l.count = lib_nalb; l.two_line = true; l.chevrons = true;
    l.letter_jump = true; l.get = album_get; l.select = album_select;
    return music_list_run(&l, WZ_MUSIC);
}

/* ------------------------------------------------------------------ */
/* search                                                              */
/* ------------------------------------------------------------------ */
#define NCH 39
static const char *strip_label(int i)
{
    static char one[2];
    static const char *chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    if (i < 36) { one[0] = chars[i]; one[1] = 0; return one; }
    return i == 36 ? "Space" : i == 37 ? "Delete" : "Results";
}

static bool contains_ci(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    if (!nl) return true;
    for (; *hay; hay++)
    {
        size_t k = 0;
        while (k < nl && hay[k] && tolower((unsigned char)hay[k]) == tolower((unsigned char)needle[k]))
            k++;
        if (k == nl) return true;
    }
    return false;
}

static void run_search(const char *q)
{
    lib_res = 0;
    if (!q[0]) return;
    for (int k = 0; k < lib_u; k++)
    {
        int e = by_title[k];
        if (contains_ci(T(e), q) || contains_ci(AR(e), q))
            results[lib_res++] = e;
    }
}

/* simple search: wheel picks a letter, centre adds it, << deletes, Play
 * jumps to the results; hold Play for the full keyboard, hold Menu for
 * the music controls */
#define ACT_RESULTS   ACTION_STD_CONTEXT
#define ACT_DELETE    ACTION_STD_CANCEL
#define ACT_KEYBOARD  ACTION_STD_HOTKEY
#define ACT_CONTROLS  ACTION_STD_QUICKSCREEN
#ifdef BUTTON_SCROLL_FWD
static const struct button_mapping search_map[] = {
    { ACTION_STD_NEXT,       BUTTON_SCROLL_FWD,                BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT, BUTTON_SCROLL_FWD|BUTTON_REPEAT,  BUTTON_NONE },
    { ACTION_STD_PREV,       BUTTON_SCROLL_BACK,               BUTTON_NONE },
    { ACTION_STD_PREVREPEAT, BUTTON_SCROLL_BACK|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_OK,         BUTTON_SELECT|BUTTON_REL,         BUTTON_SELECT },
    { ACT_RESULTS,           BUTTON_PLAY|BUTTON_REL,           BUTTON_PLAY },
    { ACT_KEYBOARD,          BUTTON_PLAY|BUTTON_REPEAT,        BUTTON_PLAY },
    { ACT_DELETE,            BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT },
    { ACTION_STD_MENU,       BUTTON_MENU|BUTTON_REL,           BUTTON_MENU },
    { ACT_CONTROLS,          BUTTON_MENU|BUTTON_REPEAT,        BUTTON_MENU },
    LAST_ITEM_IN_LIST
};
static const struct button_mapping *search_ctx(int c) { (void)c; return search_map; }
static int search_action(int timeout) { return get_custom_action(CONTEXT_PLUGIN | 1, timeout, search_ctx); }

/* the keyboard: Menu = up, Play = down, << >> = left / right, centre =
 * press the key (the wheel does nothing), hold Play = close it,
 * hold Menu = music controls */
#define KB_LEFT  ACTION_STD_CANCEL
#define KB_RIGHT ACTION_STD_CONTEXT
#define KB_UP    ACTION_STD_MENU
#define KB_DOWN  ACTION_STD_REC
/* 2.5.8: hold << for about a second deletes one letter (one per hold) */
#define KB_DELHOLD ACTION_TREE_PGLEFT
#define KB_DELREL  ACTION_TREE_PGRIGHT
static const struct button_mapping kb_map[] = {
    /* the wheel does nothing while the keyboard is open */
    { ACTION_NONE,           BUTTON_SCROLL_FWD,                BUTTON_NONE },
    { ACTION_NONE,           BUTTON_SCROLL_FWD|BUTTON_REPEAT,  BUTTON_NONE },
    { ACTION_NONE,           BUTTON_SCROLL_BACK,               BUTTON_NONE },
    { ACTION_NONE,           BUTTON_SCROLL_BACK|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_OK,         BUTTON_SELECT|BUTTON_REL,         BUTTON_SELECT },
    { KB_UP,                 BUTTON_MENU|BUTTON_REL,           BUTTON_MENU },
    { ACT_CONTROLS,          BUTTON_MENU|BUTTON_REPEAT,        BUTTON_MENU },
    { KB_DOWN,               BUTTON_PLAY|BUTTON_REL,           BUTTON_PLAY },
    { ACT_KEYBOARD,          BUTTON_PLAY|BUTTON_REPEAT,        BUTTON_PLAY },
    { KB_LEFT,               BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT },
    { KB_DELHOLD,            BUTTON_LEFT|BUTTON_REPEAT,        BUTTON_NONE },
    { KB_DELREL,             BUTTON_LEFT|BUTTON_REL,           BUTTON_LEFT|BUTTON_REPEAT },
    { KB_RIGHT,              BUTTON_RIGHT|BUTTON_REL,          BUTTON_RIGHT },
    { KB_RIGHT,              BUTTON_RIGHT|BUTTON_REPEAT,       BUTTON_NONE },
    LAST_ITEM_IN_LIST
};
static const struct button_mapping *kb_ctx(int c) { (void)c; return kb_map; }
static int kb_action(int timeout) { return get_custom_action(CONTEXT_PLUGIN | 7, timeout, kb_ctx); }
#else
static int search_action(int timeout) { return get_action(CONTEXT_STD, timeout); }
static int kb_action(int timeout) { return get_action(CONTEXT_STD, timeout); }
#define KB_LEFT  ACTION_STD_CANCEL
#define KB_RIGHT ACTION_STD_CONTEXT
#define KB_UP    ACTION_STD_MENU
#define KB_DOWN  ACTION_STD_REC
#define KB_DELHOLD ACTION_TREE_PGLEFT
#define KB_DELREL  ACTION_TREE_PGRIGHT
#endif

/* the keyboard is also used to name a new playlist (2.5.8): then it shows
 * this prompt instead of search results, and types Capitalised Words */
static const char *kb_naming;

static void draw_search(const char *q, int letter, bool in_results, int rsel, int rtop)
{
    const struct aui_theme *t = aui_theme();
    char buf[32];
    int rh = 40, ry = 76, rvis = 3;

    aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();
    /* query field */
    aui_round(10, AUI_BAR + 6, AUI_W - 20, 34, 10, t->light ? 0xeef0f4 : 0x23264a,
              t->light ? 0xe4e7ed : 0x1a1c38);
    /* results */
    for (int r = 0; r < rvis && rtop + r < lib_res; r++)
        if (in_results && rtop + r == rsel)
            aui_round(6, ry + r * rh + 1, AUI_W - 12, rh - 2, 9, t->sel1, t->sel2);
    /* letter strip */
    aui_shade(0, 198, AUI_W, AUI_H - 198, 0, t->light ? 230 : 140, t->light ? 0xc9ced8 : 0x000000);
    int lw = aui_text_w(AF_BIG, strip_label(letter)) + 22;
    if (lw < 34) lw = 34;
    if (!in_results)
        aui_round(AUI_W / 2 - lw / 2, 203, lw, 32, 12, t->sel1, t->sel2);
    else
        aui_round(AUI_W / 2 - lw / 2, 203, lw, 32, 12, t->track, t->track);
    aui_present();

    /* field text */
    int fh = aui_font_h(AF_BIG);
    if (q[0])
    {
        snprintf(buf, sizeof(buf), "%s_", q);
        aui_text(AF_BIG, 20, AUI_BAR + 6 + (34 - fh) / 2, t->text, buf, AUI_W - 100, 0);
        snprintf(buf, sizeof(buf), lib_res == 1 ? "%d song" : "%d songs", lib_res);
        aui_text(AF_SMALLR, AUI_W - 20, AUI_BAR + 16, t->sub, buf, 80, 2);
    }
    else
        aui_text(AF_BIG, 20, AUI_BAR + 6 + (34 - fh) / 2, t->sub, "Search songs & artists", AUI_W - 40, 0);

    /* results or hints */
    if (!q[0])
    {
        aui_text(AF_SMALLR, AUI_W / 2, ry + 4, t->sub, "Turn the wheel to pick a letter", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, ry + 22, t->sub, "Center adds it   |   << deletes", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, ry + 40, t->sub, "Play jumps to the results", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, ry + 58, t->accent, "Hold Play for the full keyboard", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, ry + 76, t->sub, "Hold Menu for music controls", AUI_W - 20, 1);
    }
    else if (lib_res == 0)
        aui_text(AF_MED, AUI_W / 2, ry + 40, t->sub, "No matches", AUI_W - 20, 1);
    for (int r = 0; r < rvis && rtop + r < lib_res; r++)
    {
        int e = results[rtop + r], y = ry + r * rh;
        bool s = in_results && rtop + r == rsel;
        aui_text(AF_MED, 18, y + 4, s ? 0xffffff : t->text, T(e), AUI_W - 36, 0);
        aui_text(AF_SMALLR, 18, y + 22, s ? 0xe6ecff : t->sub, AR(e), AUI_W - 36, 0);
    }

    /* strip labels: centre one big, neighbours fading outwards */
    aui_text(AF_BIG, AUI_W / 2, 203 + (32 - fh) / 2, in_results ? t->sub : 0xffffff,
             strip_label(letter), 0, 1);
    for (int side = -1; side <= 1; side += 2)
    {
        int x = AUI_W / 2 + side * (lw / 2 + 8);
        for (int k = 1; k <= 8; k++)
        {
            int i = (letter + side * k + NCH * 4) % NCH;
            const char *s = strip_label(i);
            int w = aui_text_w(AF_MED, s);
            int cx = x + side * (w / 2);
            if (cx < -20 || cx > AUI_W + 20) break;
            unsigned c = k <= 2 ? t->text : t->sub;
            aui_text(AF_MED, cx, 203 + (32 - aui_font_h(AF_MED)) / 2, c, s, 0, 1);
            x += side * (w + 14);
        }
    }
    aui_topbar_text("Search");
    aui_update();
}

/* ---- the full keyboard, laid out like a phone's ---- */
#define KB_ROWS 5
static const char *kb_row[KB_ROWS] = { "123456789", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM\b", " \n" };
#define KB_Y   106
#define KB_RH  26

static int kb_len(int r) { return (int)strlen(kb_row[r]); }

/* where key c of row r sits */
static void kb_key(int r, int c, int *x, int *w)
{
    if (r == 4)                       /* space bar and Enter */
    {
        if (c == 0) { *x = 4; *w = 206; } else { *x = 214; *w = 102; }
        return;
    }
    if (r == 3)                       /* letters, then a wide delete key */
    {
        int kw = 30;
        if (c < 7) { *x = 4 + 12 + c * (kw + 2); *w = kw; }
        else { *x = 4 + 12 + 7 * (kw + 2) + 4; *w = 316 - (4 + 12 + 7 * (kw + 2) + 4); }
        return;
    }
    int n = kb_len(r), kw = 30, total = n * kw + (n - 1) * 2;
    *x = (AUI_W - total) / 2 + c * (kw + 2);
    *w = kw;
}

static void kb_draw(const char *q, int kr, int kc)
{
    const struct aui_theme *t = aui_theme();
    char buf[48];
    unsigned kbg = t->light ? 0xffffff : 0x2c2f52, kbase = t->light ? 0xd1d4db : 0x14162e;
    aui_vgrad(0, 0, AUI_W, AUI_H, t->bg_top, t->bg_bot);
    aui_topbar();
    aui_round(8, AUI_BAR + 3, AUI_W - 16, 28, 9, t->light ? 0xeef0f4 : 0x23264a,
              t->light ? 0xe4e7ed : 0x1a1c38);
    aui_fill(0, KB_Y - 4, AUI_W, AUI_H - KB_Y + 4, kbase);
    for (int r = 0; r < KB_ROWS; r++)
        for (int c = 0; c < kb_len(r); c++)
        {
            int x, w;
            kb_key(r, c, &x, &w);
            bool sel = r == kr && c == kc;
            if (sel) aui_round(x, KB_Y + r * KB_RH, w, KB_RH - 3, 6, t->sel1, t->sel2);
            else     aui_round(x, KB_Y + r * KB_RH, w, KB_RH - 3, 6, kbg, kbg);
        }
    aui_present();
    snprintf(buf, sizeof(buf), "%s_", q);
    if (kb_naming)
    {
        aui_text(AF_MED, 18, AUI_BAR + 9, q[0] ? t->text : t->sub, q[0] ? buf : kb_naming, AUI_W - 36, 0);
        aui_text(AF_SMALLR, AUI_W / 2, AUI_BAR + 38, t->sub, "Enter saves it  -  hold Play cancels", AUI_W - 20, 1);
        aui_text(AF_SMALLR, AUI_W / 2, AUI_BAR + 54, t->sub, "Hold << to delete, keep holding for words", AUI_W - 20, 1);
    }
    else
    aui_text(AF_MED, 18, AUI_BAR + 9, q[0] ? t->text : t->sub, q[0] ? buf : "Type to search", AUI_W - 110, 0);
    if (q[0] && !kb_naming)
    {
        snprintf(buf, sizeof(buf), lib_res == 1 ? "%d song" : "%d songs", lib_res);
        aui_text(AF_SMALLR, AUI_W - 18, AUI_BAR + 11, t->sub, buf, 90, 2);
    }
    /* the first results, as you type */
    for (int k = 0; !kb_naming && k < 2 && k < lib_res; k++)
    {
        int e = results[k];
        snprintf(buf, sizeof(buf), "%s", T(e));
        aui_text(AF_SMALL, 14, AUI_BAR + 36 + k * 18, t->text, buf, 170, 0);
        aui_text(AF_SMALLR, AUI_W - 14, AUI_BAR + 36 + k * 18, t->sub, AR(e), 120, 2);
    }
    if (q[0] && lib_res == 0 && !kb_naming)
        aui_text(AF_SMALLR, AUI_W / 2, AUI_BAR + 44, t->sub, "No matches", AUI_W - 20, 1);
    for (int r = 0; r < KB_ROWS; r++)
        for (int c = 0; c < kb_len(r); c++)
        {
            int x, w;
            kb_key(r, c, &x, &w);
            char ch = kb_row[r][c];
            char lb[8] = { ch, 0 };
            const char *label = ch == ' ' ? "space" : ch == '\n' ? "Enter" : ch == '\b' ? "Del" : lb;
            int font = (ch == ' ' || ch == '\n' || ch == '\b') ? AF_SMALL : AF_MED;
            unsigned col = (r == kr && c == kc) ? 0xffffff : t->text;
            aui_text(font, x + w / 2, KB_Y + r * KB_RH + (KB_RH - 3 - aui_font_h(font)) / 2,
                     col, label, w, 1);
        }
    aui_topbar_text(kb_naming ? "New Playlist" : "Keyboard");
    aui_update();
}

/* nearest key in row r to the middle of key (pr, pc) */
static int kb_near(int r, int pr, int pc)
{
    int x, w, best = 0, bd = 9999;
    kb_key(pr, pc, &x, &w);
    int mid = x + w / 2;
    for (int c = 0; c < kb_len(r); c++)
    {
        int x2, w2;
        kb_key(r, c, &x2, &w2);
        int d = abs(x2 + w2 / 2 - mid);
        if (d < bd) { bd = d; best = c; }
    }
    return best;
}

/* returns when the keyboard closes (Enter or hold Play); the text stays */
static bool kb_run_inner(char *q, size_t qn);
/* the wheel does nothing in the keyboard, so it doesn't click either */
static bool kb_run(char *q, size_t qn)
{
    extern bool keyclick_wheel_quiet;
    keyclick_wheel_quiet = true;
    bool r = kb_run_inner(q, qn);
    keyclick_wheel_quiet = false;
    return r;
}
static bool kb_run_inner(char *q, size_t qn)
{
    static int kr = 1, kc = 0;
    bool redraw = true;
    long hold_from = 0;          /* when << started being held */
    bool hold_done = false;      /* this hold already deleted its letter */
    while (1)
    {
        if (aui_woke()) redraw = true;
        if (redraw) { kb_draw(q, kr, kc); redraw = false; }
        int a = kb_action(hold_from ? HZ / 10 : HZ);
        size_t len = strlen(q);
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT:
                if (++kc >= kb_len(kr)) { kr = (kr + 1) % KB_ROWS; kc = 0; }
                redraw = true; break;
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT:
                if (--kc < 0) { kr = (kr + KB_ROWS - 1) % KB_ROWS; kc = kb_len(kr) - 1; }
                redraw = true; break;
            case KB_LEFT:
                hold_from = 0; hold_done = false;
                kc = (kc + kb_len(kr) - 1) % kb_len(kr); redraw = true; break;
            case KB_DELHOLD:
                /* 2.7.3: << held: the letter goes the moment the hold
                 * "clicks" (the first repeat); keep holding and whole
                 * words go, one about every half second */
                if (!hold_from)
                {
                    hold_from = current_tick;
                    hold_done = false;
                    if (len) { q[len - 1] = 0; len--; redraw = true; }
                }
                else if (TIME_AFTER(current_tick, hold_from + (hold_done ? HZ / 2 : HZ * 2 / 3)))
                {
                    hold_from = current_tick;
                    hold_done = true;               /* now in word mode */
                    while (len && q[len - 1] == ' ') q[--len] = 0;
                    while (len && q[len - 1] != ' ') q[--len] = 0;
                    redraw = true;
                }
                if (redraw && !kb_naming) run_search(q);
                break;
            case KB_DELREL:              /* let go: the next hold deletes again */
                hold_from = 0; hold_done = false;
                break;
            case KB_RIGHT:
            {
                /* holding >> moves at one steady pace (no speeding up) */
                static long kb_next;
                if (TIME_BEFORE(current_tick, kb_next)) break;
                kb_next = current_tick + HZ / 7;
                kc = (kc + 1) % kb_len(kr); redraw = true; break;
            }
            case KB_UP:
                if (kr > 0) { kc = kb_near(kr - 1, kr, kc); kr--; }
                redraw = true; break;
            case KB_DOWN:
                if (kr < KB_ROWS - 1) { kc = kb_near(kr + 1, kr, kc); kr++; }
                redraw = true; break;
            case ACTION_STD_OK:
            {
                char ch = kb_row[kr][kc];
                if (ch == '\n') return true;                     /* Enter */
                if (ch == '\b') { if (len) q[len - 1] = 0; }
                else if (ch == ' ') { if (len && len < qn - 1 && q[len - 1] != ' ') { q[len] = ' '; q[len + 1] = 0; } }
                else if (len < qn - 1)
                {
                    /* names: capital at the start of each word */
                    bool cap = kb_naming && (!len || q[len - 1] == ' ');
                    q[len] = (ch >= 'A' && ch <= 'Z' && !cap) ? ch - 'A' + 'a' : ch;
                    q[len + 1] = 0;
                }
                if (!kb_naming) run_search(q);
                redraw = true; break;
            }
            case ACT_KEYBOARD:                   /* hold Play again: close */
                action_wait_for_release();
                return true;
            case ACT_CONTROLS:
                action_wait_for_release();
                asher_music_mode();
                redraw = true; break;
            case ACTION_NONE:
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED) return false;
                redraw = true; break;
        }
    }
}

static int search_inner(void);
/* search keeps the default wheel speed, whatever Music is set to */
static int search(void)
{
    int z = asher_wheel_zone_get();
    asher_wheel_zone(WZ_SEARCH);
    int r = search_inner();
    asher_wheel_zone(z);
    return r;
}

static int search_inner(void)
{
    static char q[32];
    static int letter = 0;
    bool in_results = false;
    int rsel = 0, rtop = 0, minute = -1;
    bool redraw = true;

    run_search(q);
    aui_begin();
    while (1)
    {
        if (aui_woke()) redraw = true;
        if (redraw) { draw_search(q, letter, in_results, rsel, rtop); redraw = false; }
        int a = search_action(HZ);
        size_t len = strlen(q);
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT:
                if (in_results) { if (rsel < lib_res - 1) rsel++; }
                else letter = (letter + 1) % NCH;
                redraw = true; break;
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT:
                if (in_results) { if (rsel > 0) rsel--; }
                else letter = (letter + NCH - 1) % NCH;
                redraw = true; break;
            case ACTION_STD_OK:
                if (in_results)
                {
                    int r = play_entries_ex(results, lib_res, rsel, false, CONT_ONE);
                    if (r > 0) { aui_end(); return r; }
                }
                else if (letter < 36)
                {
                    if (len < sizeof(q) - 1) { q[len] = strip_label(letter)[0] + ('a' - 'A') * (letter < 26); q[len + 1] = 0; }
                    run_search(q); rsel = rtop = 0;
                }
                else if (letter == 36)
                {
                    if (len && len < sizeof(q) - 1 && q[len - 1] != ' ') { q[len] = ' '; q[len + 1] = 0; }
                }
                else if (letter == 37)
                {
                    if (len) { q[len - 1] = 0; run_search(q); rsel = rtop = 0; }
                }
                else if (lib_res > 0) { in_results = true; rsel = rtop = 0; }
                redraw = true; break;
            case ACT_RESULTS:                     /* Play: to the results and back */
                if (!in_results && lib_res > 0) { in_results = true; rsel = rtop = 0; }
                else if (in_results) in_results = false;
                redraw = true; break;
            case ACT_KEYBOARD:                    /* hold Play: the full keyboard */
                action_wait_for_release();
                if (in_results && lib_res > 0)
                {
                    /* on a result: the song menu instead */
                    song_menu_lib(results[rsel]);
                    redraw = true; break;
                }
                if (!kb_run(q, sizeof(q))) { aui_end(); return 0; }
                run_search(q);
                in_results = lib_res > 0; rsel = rtop = 0;
                redraw = true; break;
            case ACT_DELETE:
                if (in_results) in_results = false;
                else if (len) { q[len - 1] = 0; run_search(q); rsel = rtop = 0; }
                redraw = true; break;
            case ACT_CONTROLS:                    /* hold Menu: music controls */
                action_wait_for_release();
                asher_music_mode();
                redraw = true;
                break;
            case ACTION_STD_MENU:
                if (in_results) { in_results = false; redraw = true; break; }
                aui_end();
                return 0;
            case ACTION_NONE:
                if (get_time()->tm_min != minute) { minute = get_time()->tm_min; redraw = true; }
                break;
            default:
                if (default_event_handler(a) == SYS_USB_CONNECTED) { aui_end(); return 0; }
                redraw = true; break;
        }
        if (rsel < rtop) rtop = rsel;
        if (rsel >= rtop + 3) rtop = rsel - 2;
    }
}


/* ------------------------------------------------------------------ */
/* playlists: playlist files and plain folders of songs in /Playlists  */
/* ------------------------------------------------------------------ */
#define PL_DIR "/Playlists"
#define MAX_PL 200
/* every place someone might drop their playlist folders */
static const char *pl_dirs[] = { "/Playlists", "/Playlist", "/Music/Playlists", "/Music/Playlist" };
struct plent { char name[80]; char path[MAX_PATH]; char kind; };   /* d=folder p=file l=loose */
static struct plent pls[MAX_PL];
static int npls;
static bool pl_dirty;             /* a playlist was made or changed on the iPod */

#define VACANT "Vacant Songs"
static bool is_vacant(const char *name)          /* "Vacant Songs" or "Vacant Songs.m3u8" */
{
    size_t n = strlen(VACANT);
    return !strncasecmp(name, VACANT, n) && (name[n] == '\0' || name[n] == '.');
}
static int pl_cmp(const void *a, const void *b)
{
    const struct plent *x = a, *y = b;
    if ((x->kind == 'l') != (y->kind == 'l')) return x->kind == 'l' ? 1 : -1;
    if (is_vacant(x->name) != is_vacant(y->name)) return is_vacant(x->name) ? 1 : -1;
    return strnatcasecmp(x->name, y->name);
}

static bool has_ext(const char *n, const char *const *exts)
{
    const char *e = strrchr(n, '.');
    if (!e) return false;
    for (int i = 0; exts[i]; i++)
        if (!strcasecmp(e, exts[i])) return true;
    return false;
}
static const char *const pl_exts[] = { ".m3u", ".m3u8", NULL };
static const char *const audio_exts[] = { ".mp3", ".m4a", ".aac", ".flac", ".ogg", ".opus",
                                          ".wav", ".wma", ".aiff", ".ape", ".wv", ".mpc", NULL };

/* every folder that looks like a playlists folder: the usual names, plus
 * any folder at the top of the drive (or in Music) with "playlist" in its
 * name, whatever the capitals or spaces */
#define MAX_PLDIRS 8
static char pl_found[MAX_PLDIRS][MAX_PATH];
static int pl_nfound;

static bool ci_contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++)
        if (!strncasecmp(hay, needle, n)) return true;
    return false;
}
static void pl_add_dir(const char *path)
{
    for (int i = 0; i < pl_nfound; i++)
        if (!strcasecmp(pl_found[i], path)) return;
    if (pl_nfound < MAX_PLDIRS && dir_exists(path))
        strlcpy(pl_found[pl_nfound++], path, MAX_PATH);
}
static void pl_find_dirs(void)
{
    static const char *roots[] = { "/", "/Music/" };
    pl_nfound = 0;
    for (unsigned k = 0; k < sizeof(pl_dirs) / sizeof(pl_dirs[0]); k++)
        pl_add_dir(pl_dirs[k]);
    for (unsigned r = 0; r < 2; r++)
    {
        DIR *d = opendir(roots[r]);
        struct dirent *ent;
        if (!d) continue;
        while ((ent = readdir(d)))
        {
            if (ent->d_name[0] == '.') continue;
            if (!(dir_get_info(d, ent).attribute & ATTR_DIRECTORY)) continue;
            if (!ci_contains(ent->d_name, "playlist")) continue;
            char path[MAX_PATH];
            snprintf(path, sizeof(path), "%s%s", roots[r], ent->d_name);
            pl_add_dir(path);
        }
        closedir(d);
    }
}

static void pl_scan(void)
{
    npls = 0;
    pl_find_dirs();
    for (int k = 0; k < pl_nfound; k++)
    {
        DIR *d = opendir(pl_found[k]);
        struct dirent *ent;
        bool loose = false;
        if (!d) continue;
        while (npls < MAX_PL - 1 && (ent = readdir(d)))
        {
            if (ent->d_name[0] == '.') continue;
            bool isdir = dir_get_info(d, ent).attribute & ATTR_DIRECTORY;
            if (!isdir && !has_ext(ent->d_name, pl_exts))
            {
                if (has_ext(ent->d_name, audio_exts)) loose = true;
                continue;
            }
            strlcpy(pls[npls].name, ent->d_name, sizeof(pls[npls].name));
            snprintf(pls[npls].path, sizeof(pls[npls].path), "%s/%s", pl_found[k], ent->d_name);
            pls[npls].kind = isdir ? 'd' : 'p';
            npls++;
        }
        closedir(d);
        if (loose && npls < MAX_PL)          /* songs dropped straight in */
        {
            strlcpy(pls[npls].name, "Songs in the Playlists folder", sizeof(pls[npls].name));
            strlcpy(pls[npls].path, pl_found[k], sizeof(pls[npls].path));
            pls[npls].kind = 'l';
            npls++;
        }
    }
    qsort(pls, npls, sizeof(pls[0]), pl_cmp);
}

static void pl_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    strlcpy(buf, pls[i].name, n);
    if (pls[i].kind == 'p')
    {
        char *e = strrchr(buf, '.');
        if (e) *e = '\0';
    }
    if (sub) strlcpy(sub, pls[i].kind != 'p' ? "Folder of songs"
                          : is_vacant(pls[i].name) ? "Songs in no playlist" : "Playlist", subn);
}

/* ---- the songs inside one playlist (folder, .m3u or loose songs) ---- */
#define FS_MAX   4000
#define FS_POOL  (448 * 1024)
struct fse { uint32_t off; int32_t ent; uint32_t art; };   /* path, library entry (-1),
                                    artist read from the file (0: not yet, NO_ART: none) */
#define NO_ART 0xffffffffu
static int fs_handle = -1;
static int fs_n;
static struct fse *fs_e;
static char *fs_pool;
static size_t fs_used;
static bool fs_full;
/* while mixing every playlist, songs go straight into the play queue */
static struct playlist_insert_context *mix_ctx;
static const char *mix_skip;
static int mix_count;

static void fs_free(void)
{
    if (fs_handle > 0) { core_unpin(fs_handle); asher_free(fs_handle); }
    fs_handle = -1;
    fs_n = 0;
}

static int fs_max = FS_MAX;
static size_t fs_poolsz = FS_POOL;
static bool fs_alloc(void)
{
    fs_free();
    /* less memory to spare (5th gen 30GB, nano): try smaller lists */
    for (int div = 1; div <= 8; div *= 2)
    {
        fs_max = FS_MAX / div;
        fs_poolsz = FS_POOL / div;
        fs_handle = asher_alloc(fs_max * sizeof(struct fse) + fs_poolsz);
        if (fs_handle > 0) break;
    }
    if (fs_handle <= 0) { fs_handle = -1; return false; }
    fs_e = core_get_data_pinned(fs_handle);         /* pinned while in use */
    fs_pool = (char *)(fs_e + fs_max);
    fs_used = 0;
    fs_full = false;
    return true;
}

static void fs_add(const char *path)
{
    if (mix_ctx)
    {
        if (mix_skip && !strcmp(path, mix_skip)) return;
        if (mix_count >= queue_cap()) { fs_full = true; return; }
        if (playlist_insert_context_add(mix_ctx, path) >= 0) mix_count++;
        else fs_full = true;                  /* queue full: stop looking */
        return;
    }
    size_t len = strlen(path) + 1;
    if (fs_n >= fs_max || fs_used + len > fs_poolsz) { fs_full = true; return; }
    memcpy(fs_pool + fs_used, path, len);
    fs_e[fs_n].off = fs_used;
    fs_e[fs_n].ent = -1;
    fs_e[fs_n].art = 0;
    fs_n++;
    fs_used += len;
}
static const char *FS(int i) { return fs_pool + fs_e[i].off; }

/* song name: from the music library when it knows the file, else the
 * file name without its extension */
static void fse_title(const struct fse *e, char *buf, size_t n)
{
    if (e->ent >= 0) { strlcpy(buf, T(e->ent), n); return; }
    const char *path = fs_pool + e->off, *b = strrchr(path, '/');
    strlcpy(buf, b ? b + 1 : path, n);
    char *dot = strrchr(buf, '.');
    if (dot && dot != buf) *dot = '\0';
    const char *c = aui_skip_tracknum(buf);
    if (c != buf) memmove(buf, c, strlen(c) + 1);
}
static const char *fse_artist(const struct fse *e) { return e->ent >= 0 ? AR(e->ent) : ""; }
static void fs_title(int i, char *buf, size_t n) { fse_title(&fs_e[i], buf, n); }

static int fs_cmp_title(const void *a, const void *b)
{
    char x[128], y[128], kx[128], ky[128];
    fse_title(a, x, sizeof(x));
    fse_title(b, y, sizeof(y));
    /* "9" before "10", "159" before "160" (natural number order) */
    int r = strnatcasecmp(sort_key(x, kx, sizeof(kx)), sort_key(y, ky, sizeof(ky)));
    return r ? r : strnatcasecmp(fse_artist(a), fse_artist(b));
}
static int fs_cmp_artist(const void *a, const void *b)
{
    int r = strnatcasecmp(skip_the(fse_artist(a)), skip_the(fse_artist(b)));
    return r ? r : fs_cmp_title(a, b);
}

/* every song in a folder (and the folders inside it, a few levels deep) */
static void fs_scan(char *path, size_t cap, int depth)
{
    DIR *d = opendir(path);
    struct dirent *ent;
    size_t base = strlen(path);
    if (!d) return;
    while (!fs_full && (ent = readdir(d)))
    {
        if (ent->d_name[0] == '.') continue;
        bool isdir = dir_get_info(d, ent).attribute & ATTR_DIRECTORY;
        if (base + 1 + strlen(ent->d_name) + 1 > cap) continue;
        snprintf(path + base, cap - base, "/%s", ent->d_name);
        if (isdir)
        {
            if (depth > 0) fs_scan(path, cap, depth - 1);
        }
        else if (has_ext(ent->d_name, audio_exts))
            fs_add(path);
        path[base] = '\0';
        loading_tick("LOADING", NULL);
    }
    closedir(d);
}

/* 2.5.7: "/Playlists/../Music/x.mp3" -> "/Music/x.mp3". Playlists made on a
 * computer point at songs with "../Music/..."; the player reports the song
 * by its plain path, so without this the playing song was never recognised
 * (no dot in the list, and picking it restarted it) */
static void path_tidy(char *p)
{
    char *src = p, *dst = p;
    while (*src)
    {
        if (src[0] == '/' && src[1] == '/') { src++; continue; }          /* "//" */
        if (src[0] == '/' && src[1] == '.' && (src[2] == '/' || !src[2]))  /* "/." */
            { src += 2; continue; }
        if (src[0] == '/' && src[1] == '.' && src[2] == '.' && (src[3] == '/' || !src[3]))
        {                                                                /* "/.." */
            while (dst > p && *--dst != '/') ;
            src += 3;
            continue;
        }
        *dst++ = *src++;
    }
    *dst = '\0';
    if (!p[0]) strcpy(p, "/");
}

/* one line of an .m3u file -> the song's full path (false: not a song) */
static bool m3u_line(char *line, const char *dir, char *full, size_t n)
{
    char *p = line;
    if (!strncmp(p, "\xef\xbb\xbf", 3)) p += 3;      /* UTF-8 marker */
    while (*p == ' ' || *p == '\t') p++;
    size_t len = strlen(p);
    while (len && (p[len - 1] == '\r' || p[len - 1] == ' ')) p[--len] = '\0';
    if (!len || *p == '#') return false;
    for (char *c = p; *c; c++) if (*c == '\\') *c = '/';
    if (p[1] == ':') return false;                   /* a Windows path, not on the iPod */
    if (*p == '/') strlcpy(full, p, n);
    else snprintf(full, n, "%s/%s", dir, p);
    path_tidy(full);
    return true;
}
static void m3u_dir(const char *file, char *dir, size_t n)
{
    strlcpy(dir, file, n);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = '\0';
}

/* the songs listed in an .m3u / .m3u8 file */
static void fs_read_m3u(const char *file)
{
    char line[MAX_PATH], full[MAX_PATH], dir[MAX_PATH];
    int fd = open(file, O_RDONLY);
    if (fd < 0) return;
    m3u_dir(file, dir, sizeof(dir));
    while (!fs_full && read_line(fd, line, sizeof(line)) > 0)
    {
        if (m3u_line(line, dir, full, sizeof(full)) && file_exists(full)) fs_add(full);
        loading_tick("LOADING", NULL);
    }
    close(fd);
}

static void fs_read_playlist(int i)
{
    char path[MAX_PATH];
    if (pls[i].kind == 'p')
        fs_read_m3u(pls[i].path);
    else
    {
        strlcpy(path, pls[i].path, sizeof(path));
        fs_scan(path, sizeof(path), pls[i].kind == 'd' ? 4 : 0);
    }
}

/* the playlist that is playing (for the dot in the Playlists list) */
static char playing_pl[MAX_PATH];
static int open_pl = -1;          /* the playlist whose songs are shown */

#define FS_TOP 2                  /* SHUFFLE SONGS, PLAY IN ORDER, then the songs */
static void fs_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    if (i < FS_TOP)
    {
        strlcpy(buf, i == 0 ? "SHUFFLE SONGS" : "PLAY IN ORDER", n);
        if (sub) strlcpy(sub, "", subn);
        return;
    }
    fs_title(i - FS_TOP, buf, n);
    if (!sub) return;
    struct fse *e = &fs_e[i - FS_TOP];
    if (e->ent >= 0) { strlcpy(sub, AR(e->ent), subn); return; }
    /* 2.8: not in the library: who made it, from the file itself (once) */
    if (!e->art)
    {
        char a[96];
        size_t len;
        e->art = NO_ART;
        if (file_artist(FS(i - FS_TOP), a, sizeof(a))
            && fs_used + (len = strlen(a) + 1) <= fs_poolsz)
        {
            memcpy(fs_pool + fs_used, a, len);
            e->art = fs_used;
            fs_used += len;
        }
    }
    strlcpy(sub, e->art != NO_ART ? fs_pool + e->art : "Unknown Artist", subn);
}
static int fs_style(struct aui_list *l, int i)
{
    (void)l;
    if (i < FS_TOP) return AUI_ROW_ACTION;
    return is_now_playing(FS(i - FS_TOP)) ? AUI_ROW_DOT : 0;
}

/* play the playlist's songs, starting with song 'start' (-1 = shuffle all,
 * -2 = all of them in the order shown) */
static int fs_play(int start)
{
    struct playlist_insert_context ctx;
    aui_begin();
    loading_screen("LOADING", NULL);
    if (new_playlist() < 0
        || playlist_insert_context_create(NULL, &ctx, PLAYLIST_INSERT_LAST, false, false) < 0)
        { aui_end(); splash(2 * HZ, "Couldn't load those songs"); return 0; }
    int cap = queue_cap();
    /* 2.6.1: a song picked with Shuffle on. The songs above it go first, in
     * the playlist's order, so Back from the picked song walks up the
     * playlist to its first song. Going forward from the picked song, every
     * other song then plays once, shuffled (the ones above come round
     * again as part of that shuffle). */
    static short order[FS_MAX];
    bool own_order = start > 0 && global_settings.playlist_shuffle
                     && fs_n + start <= cap && fs_n <= FS_MAX;
    if (own_order)
    {
        int m = 0;
        for (int k = 0; k < fs_n; k++)
            if (k != start) order[m++] = k;
        srand(current_tick);
        for (int k = m - 1; k > 0; k--)
        {
            int j = rand() % (k + 1);
            short t = order[k]; order[k] = order[j]; order[j] = t;
        }
        bool ok = true;
        for (int k = 0; k <= start && ok; k++)           /* above, then the pick */
            ok = playlist_insert_context_add(&ctx, FS(k)) >= 0;
        for (int k = 0; k < m && ok; k++)                /* everything else, mixed */
        {
            ok = playlist_insert_context_add(&ctx, FS(order[k])) >= 0;
            if ((k & 15) == 0) loading_tick("LOADING", NULL);
        }
    }
    else
    for (int k = 0; k < fs_n && k < cap; k++)
    {
        if (playlist_insert_context_add(&ctx, FS(k)) < 0)
            break;                            /* queue full: play what fits */
        loading_tick("LOADING", NULL);
    }
    playlist_insert_context_release(&ctx);
    if (playlist_amount() <= 0)
        { aui_end(); splash(2 * HZ, "Couldn't load those songs"); return 0; }
    if (open_pl >= 0) strlcpy(playing_pl, pls[open_pl].path, sizeof(playing_pl));
    if (start == -2)
    {
        /* in order: shuffle off for this one */
        if (global_settings.playlist_shuffle)
        {
            global_settings.playlist_shuffle = false;
            settings_save();
        }
        if (asher_shufmode != SHUF_OFF) { asher_shufmode = SHUF_OFF; asher_prefs_save(); }
        return begin_play(0, false);
    }
    if (own_order) keep_order = true;     /* already in the order to play */
    return begin_play(start < 0 ? 0 : start, start == -1);
}

static char pl_changed[MAX_PATH];  /* playlist file the song menu last changed */
static bool m3u_has(const char *file, const char *song);
static int fs_hold(struct aui_list *l, int i)
{
    if (i < FS_TOP) return song_menu(NULL, NULL);    /* SHUFFLE / PLAY rows */
    char name[80];
    fs_title(i - FS_TOP, name, sizeof(name));
    static char path[MAX_PATH];
    strlcpy(path, FS(i - FS_TOP), sizeof(path));
    pl_changed[0] = '\0';
    song_menu(path, name);
    /* 2.6.0: taken out of this playlist (or out of Vacant Songs by adding it
     * somewhere): it goes from the list straight away */
    if (pl_changed[0] && open_pl >= 0 && !strcasecmp(pl_changed, pls[open_pl].path)
        && !m3u_has(pls[open_pl].path, path))
    {
        int k = i - FS_TOP;
        memmove(&fs_e[k], &fs_e[k + 1], (fs_n - k - 1) * sizeof(fs_e[0]));
        fs_n--;
        l->count = fs_n + FS_TOP;
        if (l->sel >= l->count) l->sel = l->count - 1;
        if (fs_n == 0) return AUI_BACK;
    }
    return 0;
}
static int fs_select(struct aui_list *l, int i)
{
    (void)l;
    if (i == 0) return fs_play(-1);
    if (i == 1) return fs_play(-2);
    /* the song that's playing, from this same playlist: just show it.
     * (Picked from a different playlist, it starts this playlist instead.) */
    if (is_now_playing(FS(i - FS_TOP)) && open_pl >= 0
        && !strcasecmp(playing_pl, pls[open_pl].path))
        return open_now_playing();
    return fs_play(i - FS_TOP);
}

static int pl_select(struct aui_list *l, int i)
{
    int r = 0;
    if (!fs_alloc()) { splash(2 * HZ, "Not enough memory"); return 0; }
    aui_begin();
    loading_screen("LOADING", NULL);
    fs_read_playlist(i);
    /* real song names and artists from the music library */
    if (lib_handle <= 0 && tagcache_is_usable())
    {
        /* only the quick saved index here - building the whole library just
         * to open a playlist would take a minute on older iPods */
        struct tagcache_search tcs;
        if (tagcache_search(&tcs, tag_filename))
        {
            long cnt = tcs.entry_count;
            tagcache_search_finish(&tcs);
            lib_cache_load(cnt);
        }
    }
    {
        if (lib_handle > 0)
            for (int k = 0; k < fs_n; k++)
            {
                fs_e[k].ent = lib_find(FS(k));
                if ((k & 15) == 0) loading_tick("LOADING", NULL);
            }
    }
    if (asher_organize == ORG_ALPHA)
        qsort(fs_e, fs_n, sizeof(struct fse), fs_cmp_title);
    else if (asher_organize == ORG_ARTIST)
        qsort(fs_e, fs_n, sizeof(struct fse), fs_cmp_artist);
    if (fs_n == 0)
        splash(2 * HZ, "No songs in there");
    else
    {
        char title[80];
        struct aui_list sl = { 0 };
        pl_get(l, i, title, sizeof(title), NULL, 0);
        sl.title = title; sl.count = fs_n + FS_TOP; sl.two_line = true;
        sl.letter_jump = fs_n > 40 && asher_organize == ORG_ALPHA;
        sl.get = fs_get; sl.select = fs_select; sl.style = fs_style;
        sl.hold = fs_hold;
        /* 2.5.7: opening the playlist that's playing lands on the song
         * that's playing (marked with the dot) */
        if (!strcasecmp(playing_pl, pls[i].path))
            for (int k = 0; k < fs_n; k++)
                if (is_now_playing(FS(k))) { sl.sel = k + FS_TOP; break; }
        open_pl = i;
        r = music_list_run(&sl, WZ_MUSIC);
        open_pl = -1;
    }
    aui_end();
    fs_free();
    /* 2.5.8: a new playlist made from in here shows up in the list too */
    if (pl_dirty)
    {
        char keep[MAX_PATH];
        strlcpy(keep, pls[i].path, sizeof(keep));
        pl_dirty = false;
        pl_scan();
        l->count = MAX(1, npls);
        l->sel = 0;
        for (int k = 0; k < npls; k++)
            if (!strcmp(pls[k].path, keep)) { l->sel = k; break; }
    }
    return r > 0 ? r : 0;
}

/* hold Menu > Shuffle > Playlists: every song from every playlist, mixed.
 * The song that's playing keeps playing where it was. */
void asher_shuffle_playlists(void)
{
    struct playlist_insert_context ctx;
    static char cur[MAX_PATH];
    struct mp3entry *id3 = audio_current_track();
    int st = audio_status();
    unsigned long elapsed = 0, offset = 0;
    cur[0] = '\0';
    if ((st & AUDIO_STATUS_PLAY) && id3)
    {
        strlcpy(cur, id3->path, sizeof(cur));
        elapsed = id3->elapsed;
        offset = id3->offset;
    }
    pl_scan();
    if (npls == 0) { splash(2 * HZ, "No playlists yet"); return; }
    playing_pl[0] = '\0';          /* a mix of all of them, not one */
    aui_begin();
    loading_screen("LOADING", NULL);
    if (new_playlist() < 0
        || playlist_insert_context_create(NULL, &ctx, PLAYLIST_INSERT_LAST, false, false) < 0)
        { aui_end(); return; }
    mix_count = 0;
    if (cur[0] && playlist_insert_context_add(&ctx, cur) >= 0) mix_count++;
    mix_ctx = &ctx;
    mix_skip = cur[0] ? cur : NULL;
    fs_full = false;
    for (int i = 0; i < npls; i++)
        if (!is_vacant(pls[i].name))
            fs_read_playlist(i);
    mix_ctx = NULL;
    mix_skip = NULL;
    playlist_insert_context_release(&ctx);
    aui_end();
    if (mix_count == 0) { splash(2 * HZ, "No songs in your playlists"); return; }
    global_settings.playlist_shuffle = true;
    settings_save();
    int start = playlist_shuffle(current_tick, cur[0] ? 0 : -1);
    if (!cur[0]) start = 0;
    asher_queue_unstarted = false;
    playlist_start(start, cur[0] ? elapsed : 0, cur[0] ? offset : 0);
    queue_restore();
    if (st & AUDIO_STATUS_PAUSE)
    {
        audio_pause();
        get_wps_state()->paused = true;
    }
}

static int pl_style(struct aui_list *l, int i)
{
    (void)l;
    return (playing_pl[0] && now_path()[0] && !strcmp(playing_pl, pls[i].path)) ? AUI_ROW_DOT : 0;
}

/* ------------------------------------------------------------------ */
/* 2.5.8: Add to Playlist (hold Play on a song > Add to Playlist)      */
/* ------------------------------------------------------------------ */
#define PK_MAX 64
struct pkent { char name[64]; char path[MAX_PATH]; bool has; };
static struct pkent pk[PK_MAX];
static int pk_n;
static const char *pk_song;           /* the song being added */

static int pk_cmp(const void *a, const void *b)
{
    return strnatcasecmp(((const struct pkent *)a)->name, ((const struct pkent *)b)->name);
}

/* is that song in this playlist file already? */
static bool m3u_has(const char *file, const char *song)
{
    char line[MAX_PATH], full[MAX_PATH], dir[MAX_PATH];
    bool found = false;
    int fd = open(file, O_RDONLY);
    if (fd < 0) return false;
    m3u_dir(file, dir, sizeof(dir));
    while (!found && read_line(fd, line, sizeof(line)) > 0)
        if (m3u_line(line, dir, full, sizeof(full)) && !strcasecmp(full, song))
            found = true;
    close(fd);
    return found;
}

/* add the song at the end, written the same way computer-made playlists
 * are ("../Music/Artist/Album/song.mp3", relative to the playlist) */
static bool m3u_append(const char *file, const char *song)
{
    char dir[MAX_PATH], rel[MAX_PATH];
    m3u_dir(file, dir, sizeof(dir));
    rel[0] = '\0';
    for (const char *c = dir; *c; c++)
        if (*c == '/' && c[1]) strlcat(rel, "../", sizeof(rel));
    strlcat(rel, song[0] == '/' ? song + 1 : song, sizeof(rel));
    int fd = open(file, O_RDWR);
    if (fd < 0) return false;
    off_t end = lseek(fd, 0, SEEK_END);
    bool ok = true;
    if (end > 0)
    {
        char c = '\n';
        lseek(fd, end - 1, SEEK_SET);
        if (read(fd, &c, 1) != 1) c = '\n';
        lseek(fd, 0, SEEK_END);
        if (c != '\n') ok = write(fd, "\n", 1) == 1;
    }
    size_t n = strlen(rel);
    ok = ok && write(fd, rel, n) == (ssize_t)n && write(fd, "\n", 1) == 1;
    close(fd);
    return ok;
}

/* 2.6.0: take the song out of a playlist file (and its #EXTINF line) */
static bool m3u_remove(const char *file, const char *song)
{
    static char line[MAX_PATH], copy[MAX_PATH], full[MAX_PATH], dir[MAX_PATH],
                tmp[MAX_PATH], hold[MAX_PATH];
    bool held = false, found = false;
    m3u_dir(file, dir, sizeof(dir));
    snprintf(tmp, sizeof(tmp), "%s.tmp", file);
    int in = open(file, O_RDONLY);
    if (in < 0) return false;
    int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) { close(in); return false; }
    while (read_line(in, line, sizeof(line)) > 0)
    {
        if (!strncasecmp(line, "#EXTINF", 7))
        {
            if (held) { write(out, hold, strlen(hold)); write(out, "\n", 1); }
            strlcpy(hold, line, sizeof(hold));
            held = true;
            continue;
        }
        strlcpy(copy, line, sizeof(copy));
        if (m3u_line(copy, dir, full, sizeof(full)) && !strcasecmp(full, song))
        {
            found = true;
            held = false;                       /* its #EXTINF goes too */
            continue;
        }
        if (held) { write(out, hold, strlen(hold)); write(out, "\n", 1); held = false; }
        write(out, line, strlen(line));
        write(out, "\n", 1);
    }
    if (held) { write(out, hold, strlen(hold)); write(out, "\n", 1); }
    close(in);
    close(out);
    if (!found) { remove(tmp); return false; }
    remove(file);
    rename(tmp, file);
    return true;
}

/* does the playlist file still have any songs? */
static bool m3u_empty(const char *file)
{
    static char line[MAX_PATH], full[MAX_PATH], dir[MAX_PATH];
    bool empty = true;
    int fd = open(file, O_RDONLY);
    if (fd < 0) return true;
    m3u_dir(file, dir, sizeof(dir));
    while (empty && read_line(fd, line, sizeof(line)) > 0)
        if (m3u_line(line, dir, full, sizeof(full))) empty = false;
    close(fd);
    return empty;
}

/* the computer's sync needs to know what was taken out on the iPod, or it
 * would put it back: one "playlist file<TAB>song" line per removal */
#define REMOVED_LOG "/.rockbox/asher/removed.txt"
static void log_removed(const char *file, const char *song)
{
    const char *b = strrchr(file, '/');
    int fd = open(REMOVED_LOG, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    fdprintf(fd, "%s\t%s\n", b ? b + 1 : file, song);
    close(fd);
}

static void vacant_file(char *buf, size_t n)
{
    pl_find_dirs();
    snprintf(buf, n, "%s/" VACANT ".m3u8", pl_nfound ? pl_found[0] : PL_DIR);
}
/* a song that's in no playlist any more goes to Vacant Songs */
static void vacant_add(const char *song)
{
    static char vf[MAX_PATH];
    vacant_file(vf, sizeof(vf));
    if (!file_exists(vf))
    {
        int fd = open(vf, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) return;
        write(fd, "#EXTM3U\n", 8);
        close(fd);
    }
    if (!m3u_has(vf, song)) m3u_append(vf, song);
    pl_dirty = true;
}
/* ...and leaves it when it's put in a playlist again (an empty Vacant Songs goes away) */
static void vacant_drop(const char *song)
{
    static char vf[MAX_PATH];
    vacant_file(vf, sizeof(vf));
    if (!file_exists(vf) || !m3u_remove(vf, song)) return;
    strlcpy(pl_changed, vf, sizeof(pl_changed));
    if (m3u_empty(vf)) remove(vf);
    pl_dirty = true;
}

/* every playlist file on the iPod (folders of songs can't take more) */
static void pk_scan(void)       /* every playlist except Vacant Songs */
{
    pk_n = 0;
    pl_find_dirs();
    for (int k = 0; k < pl_nfound; k++)
    {
        DIR *d = opendir(pl_found[k]);
        struct dirent *ent;
        if (!d) continue;
        while (pk_n < PK_MAX && (ent = readdir(d)))
        {
            if (ent->d_name[0] == '.') continue;
            if (dir_get_info(d, ent).attribute & ATTR_DIRECTORY) continue;
            if (!has_ext(ent->d_name, pl_exts)) continue;
            if (is_vacant(ent->d_name)) continue;
            struct pkent *e = &pk[pk_n++];
            strlcpy(e->name, ent->d_name, sizeof(e->name));
            char *dot = strrchr(e->name, '.');
            if (dot && dot != e->name) *dot = '\0';
            snprintf(e->path, sizeof(e->path), "%s/%s", pl_found[k], ent->d_name);
        }
        closedir(d);
    }
    qsort(pk, pk_n, sizeof(pk[0]), pk_cmp);
    for (int k = 0; k < pk_n; k++)
    {
        pk[k].has = m3u_has(pk[k].path, pk_song);
        loading_tick("LOADING", NULL);
    }
}

/* New Playlist: name it with the keyboard; the song goes straight in.
 * Returns the new file's place in the list (or -1) */
static int pk_new(void)
{
    static char name[41];
    static char file[MAX_PATH];
    name[0] = '\0';
    kb_naming = "Name your playlist";
    bool ok = kb_run(name, sizeof(name));
    kb_naming = NULL;
    size_t len = strlen(name);
    while (len && name[len - 1] == ' ') name[--len] = '\0';
    if (!ok || !len) return -1;
    pl_find_dirs();
    const char *dir = pl_nfound ? pl_found[0] : PL_DIR;
    if (!dir_exists(dir)) mkdir(dir);
    snprintf(file, sizeof(file), "%s/%s.m3u8", dir, name);
    for (int k = 2; file_exists(file) && k < 100; k++)
        snprintf(file, sizeof(file), "%s/%s %d.m3u8", dir, name, k);
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) { splash(2 * HZ, "Couldn't make that playlist"); return -1; }
    ok = write(fd, "#EXTM3U\n", 8) == 8;
    close(fd);
    ok = ok && m3u_append(file, pk_song);
    if (ok) vacant_drop(pk_song);
    pl_dirty = true;
    splashf(HZ * 3 / 2, ok ? "Made %s - song added" : "Made %s", name);
    pk_scan();
    for (int k = 0; k < pk_n; k++)
        if (!strcmp(pk[k].path, file)) return k;
    return -1;
}

static void pk_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    if (i == 0)
    {
        strlcpy(buf, "New Playlist", n);
        if (sub) strlcpy(sub, "", subn);
        return;
    }
    strlcpy(buf, pk[i - 1].name, n);
    if (sub) strlcpy(sub, pk[i - 1].has ? "Song is in here" : "Playlist", subn);
}
static int pk_style(struct aui_list *l, int i)
{
    (void)l;
    if (i == 0) return AUI_ROW_ACTION;
    return pk[i - 1].has ? AUI_ROW_CHECK : 0;
}
static int pk_select(struct aui_list *l, int i)
{
    if (i == 0)
    {
        int k = pk_new();
        l->count = pk_n + 1;
        if (k >= 0) l->sel = k + 1;   /* back to the list, on the new one */
        return 0;
    }
    struct pkent *e = &pk[i - 1];
    if (e->has) { splashf(HZ * 3 / 2, "Already in %s", e->name); return 0; }
    if (m3u_append(e->path, pk_song))
    {
        e->has = true;
        pl_dirty = true;
        vacant_drop(pk_song);
        splashf(HZ, "Added to %s", e->name);
    }
    else
        splash(2 * HZ, "Couldn't add to that playlist");
    return 0;
}

static void add_to_playlist(const char *path, const char *name)
{
    static char song[MAX_PATH];
    (void)name;
    strlcpy(song, path, sizeof(song));
    path_tidy(song);
    pk_song = song;
    aui_begin();
    loading_screen("LOADING", NULL);
    pk_scan();
    struct aui_list l = { 0 };
    l.title = "Add to Playlist"; l.count = pk_n + 1; l.two_line = true;
    l.get = pk_get; l.select = pk_select; l.style = pk_style;
    l.sel = pk_n ? 1 : 0;
    music_list_run(&l, WZ_OTHER);
    aui_end();
    pk_song = NULL;
}

/* ------------------------------------------------------------------ */
/* 2.6.0: Remove from Playlist (hold Play on a song)                   */
/* ------------------------------------------------------------------ */
static int rm_idx[PK_MAX], rm_n;
static void rm_build(void)
{
    rm_n = 0;
    for (int k = 0; k < pk_n; k++)
        if (pk[k].has) rm_idx[rm_n++] = k;
}
static void rm_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    strlcpy(buf, pk[rm_idx[i]].name, n);
    if (sub) strlcpy(sub, "Centre takes the song out", subn);
}
static int rm_select(struct aui_list *l, int i)
{
    struct pkent *e = &pk[rm_idx[i]];
    if (!m3u_remove(e->path, pk_song))
    {
        splash(2 * HZ, "Couldn't change that playlist");
        return 0;
    }
    log_removed(e->path, pk_song);
    e->has = false;
    pl_dirty = true;
    strlcpy(pl_changed, e->path, sizeof(pl_changed));
    rm_build();
    if (rm_n == 0)
    {
        vacant_add(pk_song);
        splashf(HZ * 2, "Removed from %s - it's in " VACANT " now", e->name);
        return AUI_BACK;
    }
    splashf(HZ * 3 / 2, "Removed from %s", e->name);
    l->count = rm_n;
    if (l->sel >= rm_n) l->sel = rm_n - 1;
    return 0;
}
static void remove_from_playlist(const char *path, const char *name)
{
    static char song[MAX_PATH];
    (void)name;
    strlcpy(song, path, sizeof(song));
    path_tidy(song);
    pk_song = song;
    aui_begin();
    loading_screen("LOADING", NULL);
    pk_scan();
    rm_build();
    if (rm_n == 0)
        splash(2 * HZ, "That song isn't in any playlist");
    else
    {
        struct aui_list l = { 0 };
        l.title = "Remove from Playlist"; l.count = rm_n; l.two_line = true;
        l.get = rm_get; l.select = rm_select;
        /* looking at a playlist: that one is picked to start with */
        if (open_pl >= 0)
            for (int k = 0; k < rm_n; k++)
                if (!strcasecmp(pk[rm_idx[k]].path, pls[open_pl].path)) { l.sel = k; break; }
        music_list_run(&l, WZ_OTHER);
    }
    aui_end();
    pk_song = NULL;
}

static int playlists(void)
{
    struct aui_list l = { 0 };
    pl_dirty = false;
    pl_scan();
    if (npls == 0)
    {
        if (!dir_exists(PL_DIR)) mkdir(PL_DIR);
        splash(3 * HZ, "No playlists yet\nCopy folders of songs into\nthe Playlists folder");
        return 0;
    }
    l.title = "Playlists"; l.count = npls; l.two_line = true; l.chevrons = true;
    l.letter_jump = npls > 40; l.get = pl_get; l.select = pl_select; l.style = pl_style;
    return aui_list_run(&l);
}

/* ------------------------------------------------------------------ */
/* Music menu                                                          */
/* ------------------------------------------------------------------ */
static int queue_screen(void);
/* Now Playing: hold Play opens the queue */
int asher_queue_screen(void) { return queue_screen(); }
/* the song after this one, for Now Playing (false if none) */
bool asher_up_next(char *buf, size_t n, bool *queued)
{
    struct playlist_info *pl = playlist_get_current();
    struct playlist_track_info info;
    buf[0] = 0;
    if (queued) *queued = false;
    if (!pl->started || pl->amount <= 1 || pl->index < 0) return false;
    if (asher_skipping()) return false;      /* 2.6.1: mid-skip, it'd be stale */
    int idx = pl->index + 1;
    bool rep = global_settings.repeat_mode == REPEAT_ALL
               || global_settings.repeat_mode == REPEAT_SHUFFLE;
    if (idx >= pl->amount) idx = 0;           /* the list goes round from its start point */
    if (!rep && idx == playlist_get_first_index(pl)) return false;
    if (queued) *queued = playlist_is_queued_ahead(1);
    /* the same answer as last time while nothing moved (Now Playing asks
     * every second; this keeps the hard drive out of it) */
    static int c_idx = -1, c_amt = -1;
    static char c_buf[160];
    if (c_idx == pl->index && c_amt == pl->amount && c_buf[0])
    {
        strlcpy(buf, c_buf, n);
        return true;
    }
    c_idx = pl->index; c_amt = pl->amount; c_buf[0] = 0;
    /* the playlist says what's next; the library gives its name */
    if (playlist_get_track_info(NULL, idx, &info) >= 0)
    {
        int e = lib_handle > 0 ? lib_find(info.filename) : -1;
        struct mp3entry *nx = audio_next_track();
        if (e >= 0) snprintf(buf, n, "%s - %s", T(e), AR(e));
        else if (nx && nx->title && nx->title[0] && !strcmp(nx->path, info.filename))
        {
            if (nx->artist && nx->artist[0]) snprintf(buf, n, "%s - %s", aui_skip_tracknum(nx->title), nx->artist);
            else strlcpy(buf, aui_skip_tracknum(nx->title), n);
        }
        else
        {
            const char *b = strrchr(info.filename, '/');
            strlcpy(buf, b ? b + 1 : info.filename, n);
            char *dot = strrchr(buf, '.');
            if (dot && dot != buf) *dot = '\0';
            const char *c = aui_skip_tracknum(buf);
            if (c != buf) memmove(buf, c, strlen(c) + 1);
        }
    }
    else return false;
    strlcpy(c_buf, buf, sizeof(c_buf));
    return true;
}

static const char *music_items[] = { "Playlists", "Shuffle", "All Songs", "Search", "Artists",
                                     "Albums", "Organize", "Queue" };

/* Music > Queue: what's playing and what's next */
#define QROWS 300                    /* 2.8.1: the whole queue (was the next 40) */
static char q_path[QROWS][MAX_PATH];
static bool q_queued[QROWS];
static int q_idx[QROWS];             /* each row's place in the playlist */
static char q_art[QROWS][64];        /* 2.8: artist read from the file ("" = not yet) */
static int q_n;
static char q_for[MAX_PATH];         /* the song the list was made for */

static void queue_build(void)
{
    struct playlist_info *pl = playlist_get_current();
    struct playlist_track_info info;
    q_n = 0;
    strlcpy(q_for, now_path(), sizeof(q_for));
    if (!q_for[0] || !pl->started || pl->amount <= 0 || pl->index < 0) return;
    strlcpy(q_path[0], q_for, MAX_PATH);
    q_queued[0] = false;
    q_idx[0] = pl->index;
    q_art[0][0] = 0;
    q_n = 1;
    bool wrap = global_settings.repeat_mode == REPEAT_ALL
                || global_settings.repeat_mode == REPEAT_SHUFFLE;
    for (int k = 1; k < pl->amount && q_n < QROWS; k++)
    {
        int idx = (pl->index + k) % pl->amount;
        /* without Repeat, playback stops at the end of the list */
        if (!wrap && idx == pl->first_index) break;
        if (playlist_get_track_info(NULL, idx, &info) < 0) break;
        strlcpy(q_path[q_n], info.filename, MAX_PATH);
        q_queued[q_n] = (info.attr & PLAYLIST_ATTR_QUEUED) != 0;
        q_idx[q_n] = idx;
        q_art[q_n][0] = 0;
        q_n++;
    }
}
static void queue_names(int i, char *buf, size_t n, char *sub, size_t subn)
{
    int e = lib_handle > 0 ? lib_find(q_path[i]) : -1;
    const char *artist = "";
    if (e >= 0) { strlcpy(buf, T(e), n); artist = AR(e); }
    else
    {
        const char *b = strrchr(q_path[i], '/');
        strlcpy(buf, b ? b + 1 : q_path[i], n);
        char *dot = strrchr(buf, '.');
        if (dot && dot != buf) *dot = '\0';
        /* 2.8: not in the library: who made it, from the file (once) */
        if (sub && !q_art[i][0] && !file_artist(q_path[i], q_art[i], sizeof(q_art[i])))
            strlcpy(q_art[i], "Unknown Artist", sizeof(q_art[i]));
        artist = q_art[i];
    }
    if (sub)
    {
        if (i == 0) snprintf(sub, subn, artist[0] ? "Now Playing  -  %s" : "Now Playing", artist);
        else if (q_queued[i]) snprintf(sub, subn, artist[0] ? "Queued  -  %s" : "Queued", artist);
        else strlcpy(sub, artist, subn);
    }
}
static void queue_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    if (i >= q_n) { strlcpy(buf, "", n); if (sub) sub[0] = 0; return; }
    queue_names(i, buf, n, sub, subn);
}
static int queue_style(struct aui_list *l, int i)
{
    /* a new song started (or the queue changed): make the list again */
    if (i == 0 && strcmp(now_path(), q_for))
    {
        queue_build();
        l->count = MAX(1, q_n);
        if (l->sel >= l->count) l->sel = l->count - 1;
    }
    return i == 0 ? AUI_ROW_DOT : 0;
}
static int queue_select(struct aui_list *l, int i)
{
    if (i <= 0 || i >= q_n) return 0;
    audio_skip(i);                   /* jump ahead to that song */
    sleep(HZ / 4);
    queue_build();
    l->count = MAX(1, q_n);
    l->sel = 0; l->top = 0;
    return 0;
}
static int queue_hold(struct aui_list *l, int i)
{
    char name[80];
    if (i < 0 || i >= q_n) return 0;
    queue_names(i, name, sizeof(name), NULL, 0);
    if (i > 0)
    {
        /* 2.8.1: a song coming up can be taken out of the queue */
        static const char *const items[] = { "Remove from Queue", "Add to Playlist" };
        int r = asher_popup("QUEUE", name, items, 2);
        if (r == 0)
        {
            /* the playlist may have moved on since the list was made */
            struct playlist_track_info info;
            if (playlist_get_track_info(NULL, q_idx[i], &info) >= 0
                && !strcmp(info.filename, q_path[i]) && q_idx[i] != playlist_get_current()->index
                && playlist_delete(NULL, q_idx[i]) >= 0)
                asher_toast("Removed from Queue", HZ, false);
            else
                splash(HZ, "Couldn't remove that song");
        }
        else if (r == 1)
            add_to_playlist(q_path[i], name);
    }
    else
        song_menu_ex(q_path[i], name, true);
    queue_build();
    l->count = MAX(1, q_n);
    if (l->sel >= l->count) l->sel = l->count - 1;
    return 0;
}
static int queue_screen(void)
{
    aui_begin();
    loading_screen("LOADING", NULL);            /* the record player */
    queue_build();
    aui_end();
    if (q_n == 0) { splash(HZ * 3 / 2, "Nothing playing"); return 0; }
    struct aui_list l = { 0 };
    l.title = "Queue"; l.count = q_n; l.two_line = true;
    l.get = queue_get; l.select = queue_select; l.style = queue_style; l.hold = queue_hold;
    return music_list_run(&l, WZ_MUSIC);
}

/* Music > Organize: how song lists are sorted */
static const char *org_names[3] = { "Alphabet", "Artist", "Off" };
static const char *org_subs[3] = { "Song names A to Z", "Artist names A to Z",
                                   "Leave songs where they are" };
static void org_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l;
    strlcpy(buf, org_names[i], n);
    if (sub) strlcpy(sub, org_subs[i], subn);
}
static int org_style(struct aui_list *l, int i)
{
    (void)l;
    return i == asher_organize ? AUI_ROW_CHECK : 0;
}
static int org_select(struct aui_list *l, int i)
{
    (void)l;
    asher_organize = i;
    asher_prefs_save();
    return AUI_BACK;
}
static int organize(void)
{
    struct aui_list l = { 0 };
    l.title = "Organize"; l.count = 3; l.two_line = true; l.sel = asher_organize;
    l.get = org_get; l.select = org_select; l.style = org_style;
    return aui_list_run(&l);
}

/* All Songs in the chosen order */
static const int *all_songs_order(void)
{
    if (asher_organize == ORG_ARTIST) return by_artist;
    if (asher_organize == ORG_OFF)
    {
        int u = 0;
        for (int k = 0; k < lib_n; k++)        /* as stored, no duplicates */
            if (!L[k].dup) results[u++] = k;
        lib_res = 0;
        return results;
    }
    return by_title;
}

static void music_get(struct aui_list *l, int i, char *buf, size_t n, char *sub, size_t subn)
{
    (void)l; (void)sub; (void)subn;
    strlcpy(buf, music_items[i], n);
}

static int music_select(struct aui_list *l, int i)
{
    (void)l;
    switch (i)
    {
        case 0: return playlists();
        case 1: return shuffle_all();
        case 2: return library_ready() ? songs_list("All Songs", all_songs_order(), lib_u, CONT_ONE) : 0;
        case 3: return library_ready() ? search() : 0;
        case 4: return library_ready() ? artists() : 0;
        case 5: return library_ready() ? albums() : 0;
        case 6: return organize();
        case 7: return queue_screen();
    }
    return 0;
}

/* a short spin of the record player on the way into Music */
static void music_intro(void)
{
    long t0 = current_tick;
    if (!aui_screen_on()) return;
    load_last = 0; load_start = 0;
    while (TIME_BEFORE(current_tick, t0 + HZ / 2))
    {
        loading_tick("LOADING", NULL);
        if (get_action(CONTEXT_STD, 1) != ACTION_NONE) break;   /* any button skips */
    }
}

int asher_music(void)
{
    static int sel = 0;
    struct aui_list l = { 0 };
    asher_wheel_zone(WZ_OTHER);       /* the Music menu: Everything Else speed */
    aui_begin();            /* held across the intro so nothing flashes between */
    music_intro();
    l.title = "Music"; l.count = sizeof(music_items) / sizeof(music_items[0]); l.chevrons = true;
    l.get = music_get; l.select = music_select; l.sel = sel;
    int r = aui_list_run(&l);
    aui_end();
    sel = l.sel;
    return r;
}

/* a PC script (pc-tools/sync_ipod.py) can leave this file behind; at start-up
 * the iPod then adds the new songs to the library by itself */
#define UPDATE_FLAG "/.rockbox/asher/update_library"
void asher_library_check_flag(void)
{
    if (!file_exists(UPDATE_FLAG)) return;
    remove(UPDATE_FLAG);
    lib_free();
    remove(LIB_CACHE);
    tagcache_update();
    asher_toast("Adding your new songs...", 3 * HZ, false);
}

/* Settings > Music Library: rebuild the database from scratch */
static int library_rebuild(void)
{
    lib_free();
    remove(LIB_CACHE);
    rebuild_requested = true;
    tagcache_rebuild();
    splash(3 * HZ, "Rebuilding your music library in the background");
    return 0;
}
MENUITEM_FUNCTION(asher_library_item, 0, "Rebuild Music Library",
                  library_rebuild, NULL, Icon_NOICON);
