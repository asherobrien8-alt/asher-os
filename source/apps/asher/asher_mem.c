/* Asher OS memory reserve.
 *
 * Rockbox gives all spare memory to the music buffer. When something asks
 * for memory while a song plays, the music buffer has to shrink, and
 * shrinking it stops and restarts playback: a short pause in the music.
 *
 * So Asher OS sets memory aside at start-up (before any music plays) and
 * hands it out from there: the reserve is let go just before an
 * allocation, and taken back again, as large as it can be without
 * touching the music buffer, right after. Freed memory goes back into the
 * reserve the same way. */
#include <string.h>
#include "config.h"
#include "system.h"
#include "core_alloc.h"
#include "asher_mem.h"
#include "audio.h"

static int res_h = -1;
static size_t res_sz;            /* size of the reserve right now */
static size_t res_want;          /* how big the reserve should be */

#define MAXH 24
static struct { int h; size_t sz; } held[MAXH];

static void res_drop(void)
{
    if (res_h > 0) core_free(res_h);
    res_h = -1;
    res_sz = 0;
}

static void res_take(void)
{
    size_t used = 0;
    for (int i = 0; i < MAXH; i++) if (held[i].h > 0) used += held[i].sz;
    size_t want = res_want > used ? res_want - used : 0;
    size_t can = core_allocatable();          /* without shrinking music */
    if (can > 64 * 1024) can -= 64 * 1024;    /* leave a little slack */
    else can = 0;
    if (want > can) want = can;
    if (want >= 32 * 1024)
    {
        res_h = core_alloc(want);
        res_sz = res_h > 0 ? want : 0;
        if (res_h <= 0) res_h = -1;
    }
}

void asher_mem_init(size_t pool)
{
    if (res_want) return;
    res_want = pool;
    res_h = core_alloc(pool);                 /* at start-up: nothing playing yet */
    res_sz = pool;
    if (res_h <= 0) { res_h = -1; res_sz = 0; res_take(); }
}

int asher_alloc(size_t size)
{
    res_drop();
    int h = core_alloc(size);
    if (h <= 0 && audio_status())
    {
        /* 2.6.2: the music's memory is off limits now (see playback.c);
         * let go of what can be loaded again later and try once more */
        extern void asher_wp_preview_close(void);
        asher_wp_preview_close();
        res_drop();
        h = core_alloc(size);
    }
    if (h > 0)
    {
        for (int i = 0; i < MAXH; i++)
            if (held[i].h <= 0) { held[i].h = h; held[i].sz = size; break; }
    }
    res_take();
    return h;
}

/* let Rockbox itself use the reserve for a moment (theme skins and fonts
 * load through it), then take what's left back */
void asher_mem_lend(void) { res_drop(); }
void asher_mem_back(void) { if (res_h <= 0) res_take(); }

/* how much can be handed out without touching the music buffer */
size_t asher_mem_avail(void)
{
    return res_sz + core_allocatable();
}

void asher_free(int handle)
{
    if (handle <= 0) return;
    for (int i = 0; i < MAXH; i++)
        if (held[i].h == handle) { held[i].h = 0; held[i].sz = 0; break; }
    core_free(handle);
    res_drop();
    res_take();
}
