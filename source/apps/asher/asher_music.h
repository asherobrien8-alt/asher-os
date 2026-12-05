#ifndef ASHER_MUSIC_H
#define ASHER_MUSIC_H
#include <stdbool.h>
#include "menu.h"
int asher_music(void);                         /* Music menu; GO_TO_* or 0 */
int asher_nowplaying(void);                    /* custom Now Playing screen */
int asher_queue_screen(void);                  /* Music > Queue */
bool asher_up_next(char *buf, size_t n, bool *queued);   /* the next song */
extern bool asher_queue_unstarted;             /* queued while nothing loaded */
void asher_queue_start(void);                  /* Play on that waiting queue */
void asher_resume_paused(void);                /* load the last song, paused */
void asher_shuffle_set(bool on);               /* shuffle on/off (also what's playing) */
void asher_shuffle_playlists(void);            /* mix every playlist together */
extern bool asher_np_skip_intro;               /* music just loaded: no NP intro */
extern const struct menu_item_ex asher_library_item;   /* Settings entry */
extern const struct menu_item_ex asher_shuffle_item;   /* Settings entry */
void asher_library_check_flag(void);   /* new songs from Add Songs: update the library */
#endif
