#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include "config.h"
#include "file.h"
#include "settings.h"
#include "powermgmt.h"
#include "storage.h"
#include "usb.h"
#include "asher_prefs.h"
#include "asher_tz.h"

#define PREFS_FILE "/.rockbox/asher/prefs.txt"

int asher_organize = ORG_ALPHA;
int asher_shufmode = SHUF_OFF;
int asher_wheel = 24;          /* steps in one full turn: everything else */
int asher_wheel_main = 24;     /* ... on the main (home) menu */
int asher_wheel_music = 24;    /* ... anywhere in Music */
static int wheel_zone = WZ_OTHER;
int asher_boot_mode = BOOT_WHEEL;
int asher_boot_chime = 1;

void button_set_wheel_steps(int steps);

static void wheel_set(int steps)
{
#if !defined(SIMULATOR) && !defined(IPOD_NANO) && !defined(IPOD_NANO2G) \
    && (CONFIG_KEYPAD == IPOD_4G_PAD)
    button_set_wheel_steps(steps);
#else
    (void)steps;
#endif
}

int asher_wheel_for(int zone)
{
    switch (zone)
    {
        case WZ_MAIN:   return asher_wheel_main;
        case WZ_MUSIC:  return asher_wheel_music;
        case WZ_SEARCH: return WHEEL_DEFAULT;     /* search always uses the default */
        case WZ_BOOT:   return 30;                /* the logo screen: 30 per spin */
        default:        return asher_wheel;
    }
}

static int wheel_now = -1;
/* the wheel speed for the screen being shown */
void asher_wheel_zone(int zone)
{
    wheel_zone = zone;
    int v = asher_wheel_for(zone);
    if (v != wheel_now) { wheel_now = v; wheel_set(v); }
}
int asher_wheel_zone_get(void) { return wheel_zone; }

/* set a speed directly (Scroll Speed screen, while trying one out) */
void asher_wheel_try(int steps)
{
    if (steps != wheel_now) { wheel_now = steps; wheel_set(steps); }
}

void asher_wheel_apply(void)
{
    wheel_now = -1;
    asher_wheel_zone(wheel_zone);
}

void asher_prefs_load(void)
{
    char buf[128];
    int fd = open(PREFS_FILE, O_RDONLY), n = 0;
    if (fd >= 0) { n = read(fd, buf, sizeof(buf) - 1); close(fd); }
    if (n < 0) n = 0;
    buf[n] = '\0';
    bool got_m = false, got_u = false;     /* older files have one speed for all */
    int batt = -1;
    bool seen_h = false;
    for (char *p = buf; *p; p++)
    {
        if (p[1] != '=' || p[2] < '0' || p[2] > '9') continue;
        int v = p[2] - '0';
        bool two = p[3] >= '0' && p[3] <= '9';
        if (two) v = v * 10 + (p[3] - '0');
        if (p[0] == 'o' && v <= ORG_OFF) asher_organize = v;
        if (p[0] == 's' && v <= SHUF_PLAYLISTS) asher_shufmode = v;
        if (p[0] == 'w')
        {
            if (!two && v >= 1 && v <= 8) v = 96 / v;   /* old "clicks per step" */
            if (v >= 5 && v <= 50) { asher_wheel = v; if (!got_m) asher_wheel_main = v;
                                     if (!got_u) asher_wheel_music = v; }
        }
        if (p[0] == 'b' && v <= 99) batt = v;
        if (p[0] == 'h') seen_h = true;
        if (p[0] == 'g' && v <= BOOT_SELECT) asher_boot_mode = v;
        if (p[0] == 'c' && v <= 1) asher_boot_chime = v;
        if (p[0] == 'm' && v >= 5 && v <= 50) { asher_wheel_main = v; got_m = true; }
        if (p[0] == 'z' && v < asher_tz_count()) asher_tz = v;
        if (p[0] == 'u' && v >= 5 && v <= 50) { asher_wheel_music = v; got_u = true; }
    }
    /* the player's own shuffle switch is the truth for on/off */
    if (!global_settings.playlist_shuffle) asher_shufmode = SHUF_OFF;
    else if (asher_shufmode == SHUF_OFF) asher_shufmode = SHUF_SONGS;
    asher_wheel_apply();
#ifdef HAVE_HEADPHONE_DETECTION
    /* 2.4: pause when the headphones come out, unless set otherwise */
    if (!seen_h && global_settings.unplug_mode == 0)
    {
        global_settings.unplug_mode = 1;
        settings_save();
    }
#endif
    /* 2.5.3: the battery % is Rockbox's own reading again (no saved
     * number carried over a restart) */
    (void)batt;
}

void asher_prefs_save(void)
{
    char buf[128];
    int b = battery_level();
    if (b > 99) b = 99;
    int n = snprintf(buf, sizeof(buf), "o=%d\ns=%d\nm=%d\nu=%d\nw=%d\nb=%02d\nh=1\ng=%d\nc=%d\nz=%d\n",
                     asher_organize, asher_shufmode, asher_wheel_main,
                     asher_wheel_music, asher_wheel, b < 0 ? 0 : b,
                     asher_boot_mode, asher_boot_chime, asher_tz);
    int fd = open(PREFS_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { write(fd, buf, n); close(fd); }
}

/* the battery % is kept in the prefs file so a reboot starts from the same
 * number. The power task only notes that it has moved 2% since the last
 * save; the save itself happens here in the UI the next time the hard
 * drive is spinning anyway (2.4.4: it used to run inside the hard drive's
 * own task, whose tiny stack a file write can overflow and crash) */
static int saved_batt = -1;
static volatile bool batt_pending;
void asher_batt_changed(int pct)
{
    if (saved_batt < 0) { saved_batt = pct; return; }
    if (pct - saved_batt >= 2 || saved_batt - pct >= 2)
    {
        saved_batt = pct;
        batt_pending = true;
    }
}
void asher_batt_save_if_due(void)
{
    if (!batt_pending) return;
#ifndef SIMULATOR
    if (usb_inserted() || !storage_disk_is_active()) return;
#endif
    batt_pending = false;
    asher_prefs_save();
}
