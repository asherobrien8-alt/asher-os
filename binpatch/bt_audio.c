/* Asher OS 2.9.14: Bluetooth / wired sound modes.
 *
 * The Bluetooth board is wired to the headphone jack, so:
 *   headphones plugged in  = wired mode
 *   headphones pulled out  = Bluetooth mode
 * Each mode remembers its own volume. Bluetooth also gets a lower maximum,
 * because the headphone output near full volume overloads the Bluetooth
 * board's input (the "crazy, distorted bass" sound).
 * A pop-up says which mode you're in when it changes.
 * Saved in /.rockbox/asher/audio.txt: w=<wired vol> b=<bt vol> l=<wired max> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "settings.h"
#include "misc.h"
#include "button.h"
#include "asher/asher_font3d.h"

#define AUDIO_FILE "/.rockbox/asher/audio.txt"
#define BT_START  (-16)   /* Bluetooth volume the first time */
#define BT_MAX    (-8)    /* Bluetooth never goes louder than this (dB) */
#define UNSET     1000

enum { MODE_BT, MODE_WIRED };
static int vol[2] = { UNSET, UNSET };
static int wired_max = UNSET;
static int mode = -1;

static int num_after(const char *s, char key)
{
    for (const char *p = s; *p; p++)
        if (p[0] == key && p[1] == '=')
            return atoi(p + 2);
    return UNSET;
}

static void load(void)
{
    char buf[64];
    int fd = open(AUDIO_FILE, O_RDONLY);
    if (fd < 0) return;
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return;
    buf[n] = '\0';
    vol[MODE_WIRED] = num_after(buf, 'w');
    vol[MODE_BT] = num_after(buf, 'b');
    wired_max = num_after(buf, 'l');
}

static void save(void)
{
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "w=%d\nb=%d\nl=%d\n",
                     vol[MODE_WIRED], vol[MODE_BT], wired_max);
    int fd = open(AUDIO_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { write(fd, buf, n); close(fd); }
}

static void set_mode(int m, bool popup)
{
    if (m == mode) return;
    /* remember where the old mode was left */
    if (mode >= 0) vol[mode] = global_status.volume;
    if (wired_max == UNSET || mode == MODE_WIRED)
        wired_max = global_settings.volume_limit;
    mode = m;

    int max = wired_max;
    if (m == MODE_BT)
    {
        if (max > BT_MAX) max = BT_MAX;
        if (vol[m] == UNSET) vol[m] = BT_START;
    }
    else if (vol[m] == UNSET) vol[m] = global_status.volume;

    global_settings.volume_limit = max;
    global_status.volume = vol[m] > max ? max : vol[m];
    setvol();
    save();
    if (popup)
        asher_toast(m == MODE_WIRED ? "Headphones" : "Bluetooth", HZ, false);
}

/* from the plug/unplug event (misc.c) */
void asher_hp_change(int inserted)
{
    set_mode(inserted ? MODE_WIRED : MODE_BT, true);
}

/* at start-up, after the preferences are read */
void asher_prefs_load(void);
void asher_audio_init(void)
{
    asher_prefs_load();
    load();
    set_mode(headphones_inserted() ? MODE_WIRED : MODE_BT, false);
}
