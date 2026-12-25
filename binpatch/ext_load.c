/* Asher OS 2.10.0: loads the add-on (../ext) into the memory set aside for
 * it, just below the music buffer. A missing or damaged file, or holding <<
 * while the iPod starts, means running without it. */
#include <fcntl.h>
#include "config.h"
#include "system.h"
#include "file.h"
#include "button.h"

#define EXT_FILE "/.rockbox/asher/ext.bin"
#define EXT_BASE 0x864900
#ifndef EXT_END
#define EXT_END  0x8e48d0
#endif

void commit_idcache(void);

void asher_ext_load(void)
{
    static bool done;
    struct { unsigned magic, base, size, mem, sum; int (*start)(void); } h;
    unsigned char *p = (unsigned char *)EXT_BASE;
    if (done) return;
    done = true;
    if (button_status() & BUTTON_LEFT) return;
    int fd = open(EXT_FILE, O_RDONLY);
    if (fd < 0) return;
    bool ok = read(fd, &h, sizeof(h)) == (ssize_t)sizeof(h) && h.magic == 0x31545841 /* AXT1 */
        && h.base == EXT_BASE && h.size <= h.mem && h.mem <= EXT_END - EXT_BASE
        && read(fd, p, h.size) == (ssize_t)h.size;
    close(fd);
    if (!ok) return;
    unsigned sum = 0;
    for (unsigned i = 0; i < h.size; i++) sum += p[i];
    if (sum != h.sum) return;
    for (unsigned i = h.size; i < h.mem; i++) p[i] = 0;
    commit_idcache();
    h.start();
}
