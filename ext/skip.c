/* Skipping: the new song stays on screen from the first moment.
 *
 * After a skip the player first tells what's coming, then forgets that while
 * it stops the old song, and for up to a second reports the old song again.
 * So every skip notes the song it leads to, and until the player has really
 * got there the screens are told about that one. The player itself, seeking
 * and accessories keep getting the plain truth.
 *
 * The sound: the player lets the old song play on from memory until it has
 * done its chores and is about to start the next one. So the old song fades
 * out (0.03 s) as the skip is made, and the processor runs at full speed
 * until the new one plays.
 *
 * And nothing on the way waits for the card, which may be asleep: the next
 * song is in memory already. Saving the place in the playlist (it looks up
 * the file's name) is put off until the card is awake anyway; stopping and
 * switching off save it too, as always. The new song starts with a quarter
 * second decoded or less instead of half, and the screen lets it go first.
 *
 * 2.10.9: decoding the new song goes before everything else until there's
 * sound, and getting later songs ready waits (x_wait). */
#include "ext.h"
#include "ext_int.h"
#include "buffering.h"
#include "playlist.h"
#include "albumart.h"
#include "pcm_mixer.h"

static struct mp3entry coming;             /* the song a skip leads to */
static char leaving[MAX_PATH];
static volatile bool on, there;            /* watching / the player has got there */
static long since;
static int cover = -1;                     /* its cover, if that's loaded already */

static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static struct mp3entry *now_playing(void) { return ORIG(struct mp3entry *(*)(void), t_curtrack)(); }

static volatile bool quiet, fast;
static volatile long quick;                /* when the last skip was made */

/* how long each step of a skip took, for looking into: skiptime.txt */
#define MARKS 9                            /* 5: codec loaded, 6: a later song put off, 7: next one wasn't in memory, 8: how long its cover took */
static volatile short tm[16][MARKS];
static volatile int tn;
static volatile bool tnew;
static void mark(int i)
{
    if (!quick || !tn) return;
    volatile short *t = tm[(tn - 1) & 15];
    if (!t[i]) t[i] = MAX(1, MIN(30000, current_tick - quick));
}
void skip_log(void)                        /* from the main screen */
{
    if (!tnew || TIME_BEFORE(current_tick, quick + 5 * HZ)) return;
    tnew = false;
    int fd = open("/.rockbox/asher/skiptime.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;
    char b[180];
    strlcpy(b, "1/100 s after the button: begun, codec stopped, old sound cut, codec started, new sound; codec loaded, later song put off, wasn't in memory, cover took\n", sizeof(b));
    write(fd, b, strlen(b));
    for (int i = MAX(0, tn - 16); i < tn; i++)
    {
        volatile short *t = tm[i & 15];
        snprintf(b, sizeof(b), "%d %d %d %d %d; %d %d %d %d\n", t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8]);
        write(fd, b, strlen(b));
    }
    close(fd);
}
static void amp(int quarters) { mixer_channel_set_amplitude(PCM_MIXER_CHAN_PLAYBACK, MIX_AMP_UNITY / 4 * quarters); }
static void hush(void)
{
    if ((audio_status() & (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE)) == AUDIO_STATUS_PLAY
        && (global_settings.crossfade == 0 || global_settings.crossfade == 1))       /* off, or only between songs */
    {
        if (!quiet) for (int i = 3; i > 0; i--) { amp(i); sleep(1); }
        quiet = true;
        amp(0);
    }
    if (!fast) { fast = true; cpu_boost(true); }
}
void skip_settle(void)                     /* from the power thread, twice a second */
{
    if (quiet && TIME_AFTER(current_tick, quick + 3 * HZ)) { quiet = false; pcmbuf_update_volume(); }
    if (fast && TIME_AFTER(current_tick, quick + 2 * HZ)) { fast = false; cpu_boost(false); }
}
/* in the player's own thread */
static volatile bool skipping, unsaved;
bool x_skip_halt(bool stop) { skipping = true; return halt_decoding_track(stop); }
int x_resume_info(const struct mp3entry *id3)
{
    if (skipping && id3) { unsaved = true; return 0; }
    skipping = false;
    unsaved = false;
    return playlist_update_resume_info(id3);
}
void x_begin_change(int type, int stat)
{
    audio_begin_track_change(type, stat);
    skipping = false;
}
void skip_save(void)                       /* from the screens, when the card is awake */
{
    if (!unsaved || TIME_BEFORE(current_tick, quick + 2 * HZ) || !ata_disk_is_active() || usb_exclusive_storage()) return;
    unsaved = false;
    skip_log();
    struct mp3entry *id3 = now_playing();
    if (id3 && !skip_offset && (audio_status() & AUDIO_STATUS_PLAY)) playlist_update_resume_info(id3);
}
/* how much has to be decoded before a song starts (the caller doubles it): right after a skip, half */
unsigned int x_enough(void)
{
    unsigned int f = mixer_get_frequency();
    return quick && TIME_BEFORE(current_tick, quick + 2 * HZ) ? f / 3 : f;
}
bool x_halt(bool stop)
{
    if (stop) mark(0);
    bool r = ORIG(bool (*)(bool), t_halt)(stop);
    if (stop) mark(1);
    return r;
}
void x_play_stop(void)                     /* the old song is thrown away: sound back on */
{
    ORIG(void (*)(void), t_playstop)();
    if (quiet && !skip_offset) { mark(2); quiet = false; pcmbuf_update_volume(); }
}
static bool lately(int ticks) { return quick && TIME_BEFORE(current_tick, quick + ticks); }
void x_codec_go(void)
{
    mark(3);
    if (lately(3 * HZ)) audio_boost_codec(0);   /* it goes back down by itself as the sound memory fills */
    ORIG(void (*)(void), t_codecgo)();
}
int x_codec_load(int hid, int spec) { int r = ORIG(int (*)(int, int), t_codecload)(hid, spec); mark(5); return r; }

/* The player gets later songs ready in the same thread that does the skips,
 * and shrinking a cover takes long. So that waits: for a skip that was just
 * made, and until the new song has played for a moment. Not when the song
 * that's needed is the one being got ready. */
#define FINISH_LOAD 12                     /* Q_AUDIO_FINISH_LOAD_TRACK */
static bool loaded(int n)                  /* is the song n places on all set in memory? */
{
    int info[9];                           /* struct track_info; [8] is the sound itself */
    return track_list_user_current(n, info) && info[8] > 0;
}
static bool put_off(void)
{
    if (skip_offset) return lately(3 * HZ) && loaded(skip_offset);
    return lately(3 * HZ / 2) && tm[(tn - 1) & 15][3] && loaded(1);
}

/* 2.11.0: a song that wasn't in memory yet got its cover shrunk before its
 * sound was even opened. Now the cover is owed, and made once it plays. */
#define NO_COVER -6                        /* ERR_UNSUPPORTED_TYPE: the player doesn't try again */
static int owed[4];                        /* those songs (their info handles) */
static bool owe(void)
{
    int info[9];
    if (!lately(3 * HZ) || tm[(tn - 1) & 15][3] || !track_list_user_current(0, info)) return false;
    for (int i = 0; i < 4; i++) if (owed[i] == info[0]) return true;
    static int n;
    owed[n++ & 3] = info[0];
    return true;
}
bool x_find_cover(const struct mp3entry *id3, char *path, int n, const void *dim) { return !owe() && find_albumart(id3, path, n, dim); }
int x_open_cover(const char *file, int offset, int type, void *data) { return owe() ? NO_COVER : bufopen(file, offset, type, data); }
int x_rebuffer(int action, int offset) { mark(7); return ORIG(int (*)(int, int), t_rebuffer)(action, offset); }

static void make_covers(int *info)         /* what audio_load_albumart does */
{
    struct mp3entry *id3 = bufgetid3(info[1]);
    int pref = global_settings.album_art, *aa = info + 3;
    long t0 = current_tick;
    if (!id3 || pref == AA_OFF) return;
    for (int i = 0; i < 4; i++)
    {
        struct { const void *dim; struct mp3_albumart *in_song; } d = { &albumart_slots[i], NULL };
        char path[MAX_PATH];
        int h = NO_COVER;
        if (aa[i] >= 0 || !albumart_slots[i].used) continue;
        for (int turn = 0; turn < 2 && h < 0 && h != ERR_BUFFER_FULL; turn++)
        {
            if (turn == (pref == AA_PREFER_IMAGE_FILE))
            {
                if (!id3->has_embedded_albumart || (id3->albumart.type & AA_CLEAR_FLAGS_MASK) != AA_TYPE_JPG) continue;
                d.in_song = &id3->albumart;
                h = bufopen(id3->path, 0, TYPE_BITMAP, &d);
            }
            else if (find_albumart(id3, path, sizeof(path), (const void *)&albumart_slots[i]))
                h = load_album_art_from_path(path, &d, true, i);
        }
        aa[i] = h < 0 ? NO_COVER : h;
    }
    track_info_sync(info);
    send_track_event(0x203 /* CUR_TRACK_READY */, 0, static_id3_entries);
    if (tn) tm[(tn - 1) & 15][8] = MAX(1, current_tick - t0);
}
static void covers(struct event_queue *q)
{
    int info[9], i = 0;
    if (!track_list_user_current(0, info) || info[0] <= 0 || info[8] <= 0) return;
    while (i < 4 && owed[i] != info[0]) i++;
    if (i == 4) return;
    while (skip_offset || (lately(3 * HZ / 2) && !tm[(tn - 1) & 15][4]))
    {
        if (!queue_empty(q)) return;       /* later */
        sleep(1);
    }
    owed[i] = 0;
    make_covers(info);
}
static bool later(struct event_queue *q, struct queue_event *ev)
{
    if (ev->id != FINISH_LOAD) return false;
    while (put_off())
    {
        mark(6);
        if (!queue_empty(q)) { audio_queue_post(ev->id, ev->data); return true; }   /* something else first */
        sleep(1);
    }
    covers(q);
    return false;
}
void x_wait(struct event_queue *q, struct queue_event *ev) { covers(q); do queue_wait(q, ev); while (later(q, ev)); }
void x_wait_tmo(struct event_queue *q, struct queue_event *ev, int ticks) { covers(q); do queue_wait_w_tmo(q, ev, ticks); while (later(q, ev)); }
void x_play_start(void)
{
    ORIG(void (*)(void), t_playstart)();
    if (!quiet) mark(4);
}

/* where the last skip leads, as a place in the playlist: no need to look up names */
static int goal;
static int to_goal(void)
{
    int n = playlist_amount();
    if (n < 1) return 0;
    int d = (goal - playlist_get_display_index()) % n;
    return d > n / 2 ? d - n : d < -(n / 2) ? d + n : d;
}
static int from_here(void)                 /* a skip on top of one that isn't done counts from there */
{
    if (!on || there) return skip_offset;
    int d = to_goal();
    return d >= -20 && d <= 20 ? d : skip_offset;
}
void x_skip(int offset)
{
    int at = from_here(), acc = at + offset, o = offset, had = -1;
    while (o && !playlist_check(acc)) { o += o < 0 ? 1 : -1; acc = at + o; }
    bool ok = o && (audio_status() & AUDIO_STATUS_PLAY);
    if (!ok) { ORIG(void (*)(int), t_skip)(offset); return; }
    struct mp3entry *id3 = now_playing();
    if (!on) strlcpy(leaving, id3 ? id3->path : "", sizeof(leaving));
    had = playback_current_aa_hid(aa_slot);
    hush();
    goal = playlist_get_display_index() + acc;
    quick = current_tick;
    volatile short *t = tm[tn++ & 15];
    for (int i = 0; i < MARKS; i++) t[i] = 0;
    tnew = true;
    ORIG(void (*)(int), t_skip)(offset);
    on = false;
    int hid = -1;
    acc = to_goal();
    if (skip_offset && skip_offset == acc && (id3 = now_playing()) && id3->path[0])
    {                                      /* the player tells what's coming (from memory) */
        copy_mp3entry(&coming, id3);
        hid = playback_current_aa_hid(aa_slot);
    }
    else
    {
        static char to[MAX_PATH + 1];
        if (!playlist_peek(acc, to, sizeof(to))) return;
        if (!tagcache_fill_tags(&coming, to)) fill_metadata_from_path(&coming, to);
    }
    cover = hid != had ? hid : -1;
    coming.elapsed = 0; coming.offset = 0;
    since = current_tick;
    there = false;
    on = true;
    /* the sound first, then the screen (unless another button is waiting) */
    while (fast && !t[4] && TIME_BEFORE(current_tick, quick + HZ / 5) && button_queue_empty()) sleep(1);
}
struct mp3entry *x_current_track(void)
{
    unsigned who = (unsigned)__builtin_return_address(0);
    struct mp3entry *id3 = now_playing();
    if (!on) return id3;
    if (who < 0x5d44 || who == 0x11f08                     /* seeking; the "song got stuck" check */
        || (who >= 0x48000 && who < 0x4d000) || (who >= 0x6c000 && who < 0x70000) || (who >= 0xab000 && who < 0xbd000)) return id3;
    if (!(audio_status() & AUDIO_STATUS_PLAY) || !id3 || TIME_AFTER(current_tick, since + 8 * HZ)) { on = false; return id3; }
    if (!skip_offset && id3->path[0] && !strcmp(base(id3->path), base(coming.path)))
    {                                      /* it's there; watched a little longer in case the old one comes back */
        there = true;
        if (TIME_AFTER(current_tick, since + 3 * HZ)) on = false;
        return id3;
    }
    there = false;
    if (!skip_offset && id3->path[0] && TIME_AFTER(current_tick, since + HZ) && strcmp(id3->path, leaving))
    {                                      /* somewhere else altogether (a broken file was passed over)? */
        static char p[MAX_PATH + 1];
        if (playlist_peek(0, p, sizeof(p)) && strcmp(base(p), base(coming.path)) && !strcmp(base(p), base(id3->path))) { on = false; return id3; }
    }
    return &coming;
}
/* the cover for the song on screen, never the last one's */
int x_cover(int slot) { return on && !there ? cover : playback_current_aa_hid(slot); }
