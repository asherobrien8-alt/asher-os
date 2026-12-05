#ifndef ASHER_MEDIA_H
#define ASHER_MEDIA_H
#include <stdbool.h>
/* music controls shared by Now Playing, Stats and the home screen:
 * play/pause, skip, hold to seek, wheel volume */
struct amedia {
    bool seeking;
    long seek_pos, step;
    long vol_until;          /* show the volume until this tick */
    long next_step;          /* seeking: when the next 10 s step may happen */
};
bool asher_media(struct amedia *m, int action);   /* true = it was a music action */
bool asher_media_show_vol(const struct amedia *m);
/* ticks until the song's time shows the next second (so a clock on screen
 * steps exactly once a second); a second when nothing is playing */
long asher_ticks_to_next_second(void);
/* the song a screen should show as playing (steady across skips) */
struct mp3entry *asher_track(void);
bool asher_skipping(void);          /* a skip is still settling */
#endif
