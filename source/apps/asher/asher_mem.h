#ifndef ASHER_MEM_H
#define ASHER_MEM_H
#include <stddef.h>
/* memory set aside so screens never make the music buffer shrink (which
 * pauses the music); see asher_mem.c */
void asher_mem_init(size_t pool);
int  asher_alloc(size_t size);       /* like core_alloc */
void asher_free(int handle);         /* like core_free */
size_t asher_mem_avail(void);
void asher_mem_lend(void);           /* around Rockbox loading skins/fonts */
void asher_mem_back(void);        /* free without pausing the music */
#endif
