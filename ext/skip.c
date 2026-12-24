/* Skipping: the new song stays on screen from the first moment.
 *
 * After a skip the player first tells what's coming, then forgets that while
 * it stops the old song, and for up to a second reports the old song again.
 * So every skip notes the song it leads to, and until the player has really
 * got there the screens are told about that one. The player itself, seeking
 * and accessories keep getting the plain truth. */
#include "ext.h"
#include "ext_int.h"
#include "playlist.h"
#include "albumart.h"

static struct mp3entry coming;             /* the song a skip leads to */
static char leaving[MAX_PATH];
static volatile bool on, there;            /* watching / the player has got there */
static long since;
static int cover = -1;                     /* its cover, if that's loaded already */

static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static struct mp3entry *now_playing(void) { return ORIG(struct mp3entry *(*)(void), t_curtrack)(); }

/* skipping again before the last skip is done: count from the song it leads to */
static int from_here(void)
{
    static char p[MAX_PATH + 1];
    if (on && !there)
        for (int i = 0; i <= 12; i++)
        {
            int j = skip_offset + (i & 1 ? (i + 1) / 2 : -(i / 2));
            if (playlist_peek(j, p, sizeof(p)) && !strcmp(base(p), base(coming.path))) return j;
        }
    return skip_offset;
}
void x_skip(int offset)
{
    static char to[MAX_PATH + 1];
    int at = from_here(), acc = at + offset, o = offset, had = -1;
    while (o && !playlist_check(acc)) { o += o < 0 ? 1 : -1; acc = at + o; }
    bool ok = o && (audio_status() & AUDIO_STATUS_PLAY) && playlist_peek(acc, to, sizeof(to));
    if (ok)
    {
        struct mp3entry *id3 = now_playing();
        if (!on) strlcpy(leaving, id3 ? id3->path : "", sizeof(leaving));
        had = playback_current_aa_hid(aa_slot);
    }
    ORIG(void (*)(int), t_skip)(offset);
    if (!ok) return;
    on = false;
    struct mp3entry *id3 = now_playing();
    int hid = playback_current_aa_hid(aa_slot);
    cover = hid != had ? hid : -1;
    if (id3 && !strcmp(base(id3->path), base(to))) copy_mp3entry(&coming, id3);
    else if (!tagcache_fill_tags(&coming, to)) fill_metadata_from_path(&coming, to);
    coming.elapsed = 0; coming.offset = 0;
    since = current_tick;
    there = false;
    on = true;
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
    if (!skip_offset && id3->path[0] && strcmp(id3->path, leaving))
    {                                      /* somewhere else altogether (a broken file was passed over)? */
        static char p[MAX_PATH + 1];
        if (playlist_peek(0, p, sizeof(p)) && strcmp(base(p), base(coming.path)) && !strcmp(base(p), base(id3->path))) { on = false; return id3; }
    }
    return &coming;
}
/* the cover for the song on screen, never the last one's */
int x_cover(int slot) { return on && !there ? cover : playback_current_aa_hid(slot); }
