/* Play, next and back from Bluetooth headphones (the ESP32 inside, or on a
 * desk: tools/esp32_link). It sends them over the dock connector's serial
 * line as a simple remote's buttons, with 0xA5 as a fifth byte.
 *
 * A normal remote's buttons go to whatever is on screen: in a menu "next"
 * moves the list. These always go to the music, on any screen and with the
 * hold switch on. The serial code runs in its own thread, so the button is
 * only noted there and done by the screen that's waiting for a button. */
#include "ext.h"
#include "ext_int.h"
#include "action.h"

#define MARK 0xA5
static volatile int todo[4];               /* a few presses may come before the screen gets to them */
static volatile unsigned in, out;
static struct { bool seeking; long pos; int step; long vol_until; int next_step; } m;

/* buf: lingo, command, buttons 0-7, 8-15, 16-23, 24-31, the mark */
void x_remote(unsigned len, const unsigned char *buf)
{
    static unsigned char was;
    if (len < 7 || buf[1] != 0 || buf[6] != MARK) { ORIG(void (*)(unsigned, const unsigned char *), t_remote)(len, buf); return; }
    unsigned char now = buf[2], hit = now & ~was;
    was = now;
    int a = hit & 1 ? ACTION_WPS_PLAY : hit & 8 ? ACTION_WPS_SKIPNEXT : hit & 16 ? ACTION_WPS_SKIPPREV : 0;
    if (!a || in - out >= ARRAYLEN(todo)) return;
    todo[in % ARRAYLEN(todo)] = a;
    in++;
    button_queue_post(BUTTON_REDRAW, 0);   /* ends the wait for a button; doesn't light the screen */
}
int x_get_action(int context, int tmo)
{
    int a = ORIG(int (*)(int, int), t_getact)(context, tmo);
    while (out != in)
    {
        int d = todo[out % ARRAYLEN(todo)];
        out++;
        asher_media(&m, d);
    }
    return a;
}
