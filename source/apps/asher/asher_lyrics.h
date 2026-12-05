#ifndef ASHER_LYRICS_H
#define ASHER_LYRICS_H
#include <stdbool.h>
/* 2.9: lyrics. They live next to each song as "<song>.lrc" (timed or
 * plain), put there by the PC's Get Lyrics script. */
bool asher_lyrics_available(const char *song_path);   /* is there a .lrc? */
int  asher_lyrics_screen(void);                       /* >0 = go there */
#endif
