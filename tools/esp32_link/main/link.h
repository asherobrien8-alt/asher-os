/* The parts that don't need the hardware, so test.c can check them on a PC. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Sound from the ADC to Bluetooth. They run on slightly different clocks, so
 * the reader drops or repeats one sample now and then to stay in the middle. */
#define RING 8192                          /* frames; a power of two */
#define MIDDLE 2048                        /* 46 ms */
static int16_t ring[RING][2];
static volatile uint32_t ring_w, ring_r;
static bool ring_ready;
static void ring_put(int16_t l, int16_t r)
{
    ring[ring_w % RING][0] = l; ring[ring_w % RING][1] = r;
    ring_w++;
}
static void ring_get(int16_t *o, int n)
{
    int have = (int)(ring_w - ring_r);
    if (have > RING - 1024 || have < 0) { ring_r = ring_w - MIDDLE; have = MIDDLE; }   /* nobody was listening */
    if (!ring_ready && have >= MIDDLE) ring_ready = true;
    if (have < n + 1) ring_ready = false;
    if (!ring_ready) { memset(o, 0, n * 4); return; }
    static int avg = MIDDLE * 16;
    avg += have - avg / 16;
    for (int i = 0; i < n; i++, ring_r++) { o[2 * i] = ring[ring_r % RING][0]; o[2 * i + 1] = ring[ring_r % RING][1]; }
    if (avg / 16 > MIDDLE + n) ring_r++;
    if (avg / 16 < MIDDLE - n) ring_r--;
}

/* One button for the iPod: Apple's simple remote message, with 0xA5 at the end
 * so Asher OS sends it to the music and not to the menu on screen (ext/remote.c). */
#define KEY_PLAY 1
#define KEY_NEXT 8
#define KEY_BACK 16
static int key_frame(uint8_t *o, uint8_t key)
{
    uint8_t f[11] = { 0xff, 0x55, 7, 2, 0, key, 0, 0, 0, 0xA5 }, sum = 0;
    for (int i = 2; i < 10; i++) sum += f[i];
    f[10] = -sum;
    memcpy(o, f, 11);
    return 11;
}
