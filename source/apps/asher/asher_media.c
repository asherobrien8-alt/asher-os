/* Asher OS music controls shared by several screens. */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "audio.h"
#include "metadata.h"
#include "misc.h"
#include "settings.h"
#include "playlist.h"
#include "string-extra.h"
#include <string.h>
#include "gui/wps.h"
#include "asher_music.h"
#include "asher_media.h"

static void play_pause(void)
{
    struct wps_state *ws = get_wps_state();
    int st = audio_status();
    if (!st && asher_queue_unstarted)
    {
        /* songs were added to the queue while nothing was loaded */
        asher_queue_start();
        return;
    }
    if (!st)
    {
        asher_resume_paused();             /* nothing loaded: the last song */
        st = audio_status();
        if (!st) return;
    }
    if (st & AUDIO_STATUS_PAUSE)
    {
        ws->paused = false;
        wps_do_action(WPS_PLAY, false);
    }
    else
    {
        ws->paused = true;
        wps_do_action(WPS_PAUSE, false);
    }
}

/* 2.6.1: what a screen should show as "playing". Right after a skip the
 * player briefly reports the old song again before the new one starts,
 * so the screen flicked new -> old -> new. For a few seconds after a skip
 * the song being skipped to is shown instead, until it really starts. */
static struct mp3entry skip_to;
static char skip_from[MAX_PATH];
static long skip_until;

static void skip_note(const char *from)
{
    struct mp3entry *id3 = audio_current_track();
    if (!id3 || !from[0] || !strcmp(id3->path, from)) { skip_until = 0; return; }
    copy_mp3entry(&skip_to, id3);
    skip_to.elapsed = 0;
    strlcpy(skip_from, from, sizeof(skip_from));
    skip_until = current_tick + 3 * HZ;
}

struct mp3entry *asher_track(void)
{
    struct mp3entry *id3 = audio_current_track();
    if (skip_until)
    {
        if (!TIME_BEFORE(current_tick, skip_until) || !id3
            || !strcmp(id3->path, skip_to.path))
            skip_until = 0;                       /* it's started (or gave up) */
        else if (!strcmp(id3->path, skip_from))
            return &skip_to;                      /* old song flashing back */
    }
    return id3;
}

bool asher_skipping(void)
{
    return skip_until && TIME_BEFORE(current_tick, skip_until);
}

static void skip_track(bool next)
{
    static char from[MAX_PATH];
    struct mp3entry *id3 = audio_current_track();
    strlcpy(from, id3 ? id3->path : "", sizeof(from));
    if (next) audio_next(); else audio_prev();
    skip_note(from);
}

bool asher_media_show_vol(const struct amedia *m)
{
    return m->vol_until && TIME_BEFORE(current_tick, m->vol_until);
}

bool asher_media(struct amedia *m, int a)
{
    struct mp3entry *id3 = audio_current_track();
    int st = audio_status();
    switch (a)
    {
        case ACTION_WPS_PLAY:
            play_pause();
            return true;
        case ACTION_WPS_SKIPNEXT:
            if (st) skip_track(true);
            return true;
        case ACTION_WPS_SKIPPREV:
            if (!st) return true;
            if (id3 && id3->elapsed > 3000)
            {
                audio_pre_ff_rewind();
                audio_ff_rewind(0);
            }
            else
                skip_track(false);
            return true;
        case ACTION_WPS_SEEKFWD:
        case ACTION_WPS_SEEKBACK:
        {
            int dir = a == ACTION_WPS_SEEKFWD ? 1 : -1;
            if (!m->seeking)
            {
                if (!(st & AUDIO_STATUS_PLAY) || !id3 || !id3->length) return true;
                audio_pre_ff_rewind();
                m->seeking = true;
                m->seek_pos = id3->elapsed;
                m->step = 10000;                 /* 2.6.1: always 10 seconds */
                m->next_step = 0;
            }
            /* a steady 10 seconds about every third of a second, however
             * long it's held (it used to speed up) */
            if (m->next_step && TIME_BEFORE(current_tick, m->next_step))
                return true;
            m->next_step = current_tick + HZ * 3 / 10;
            m->seek_pos += dir * m->step;
            if (m->seek_pos < 0) m->seek_pos = 0;
            if (id3 && m->seek_pos > (long)id3->length) m->seek_pos = id3->length;
            return true;
        }
        case ACTION_WPS_STOPSEEK:
            if (m->seeking)
            {
                audio_ff_rewind(m->seek_pos);
                m->seeking = false;
            }
            return true;
        case ACTION_WPS_VOLUP:
        case ACTION_WPS_VOLDOWN:
            adjust_volume(a == ACTION_WPS_VOLUP ? 1 : -1);
            setvol();
            m->vol_until = current_tick + HZ * 3 / 2;
            return true;
    }
    return false;
}

long asher_ticks_to_next_second(void)
{
    struct mp3entry *id3 = audio_current_track();
    int st = audio_status();
    if (!(st & AUDIO_STATUS_PLAY) || (st & AUDIO_STATUS_PAUSE) || !id3)
        return HZ;
    long ms = 1000 - (long)(id3->elapsed % 1000) + 15;   /* just after it ticks over */
    long t = ms * HZ / 1000;
    return t < 1 ? 1 : t;
}
