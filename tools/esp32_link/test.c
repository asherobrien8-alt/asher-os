/* gcc -o /tmp/t test.c -lm && /tmp/t */
#include "main/link.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void)
{
    for (int ppm = -300; ppm <= 300; ppm += 300) {
        ring_w = ring_r = 0; ring_ready = false;
        double in = 0; uint32_t n = 0; int16_t o[2048]; int gaps = 0, jumps = 0, last = 0, lo = RING, hi = 0;
        for (int s = 0; s < 50 * 1200; s++) {                 /* 20 minutes, 882 frames every 20 ms */
            for (in += 882 * (1 + ppm / 1e6); in >= 1; in--) { ring_put(n & 0x7fff, 0); n++; }
            ring_get(o, 882);
            if (s < 10) { last = o[2 * 881]; continue; }
            for (int i = 0; i < 882; i++) {
                int d = (o[2 * i] - last) & 0x7fff; last = o[2 * i];
                if (d > 2) gaps++; else if (d != 1) jumps++;
            }
            int h = ring_w - ring_r; if (h < lo) lo = h; if (h > hi) hi = h;
        }
        printf("%+d ppm: %d gaps, %d single samples dropped or repeated in 20 min, buffer %d..%d\n", ppm, gaps, jumps, lo, hi);
        assert(!gaps && lo > 0 && hi < RING - 1024);
    }
    uint8_t b[11]; key_frame(b, KEY_NEXT);
    for (int i = 0; i < 11; i++) printf("%02x", b[i]);
    puts("");
}
