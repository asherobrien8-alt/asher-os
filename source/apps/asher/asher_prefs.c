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

bool asher_wheel_sep[WZ_AREAS + 1];
unsigned char asher_wheel_part[WZ_COUNT];
int asher_organize = ORG_ALPHA;
int asher_shufmode = SHUF_OFF;
unsigned char asher_wheel_area[WZ_AREAS + 1] = { 24, 24, 24, 24, 24, 24 };
static int wheel_zone = WZ_OTHER;
static int wheel_now = -1;
int asher_wheel = 24;          /* steps in one full turn: everything else */
int asher_wheel_main = 24;     /* ... on the main (home) menu */
int asher_wheel_music = 24;    /* ... anywhere in Music */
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

/* which area a zone belongs to */
int asher_wheel_area_of(int zone)
{
    if (zone == WZ_MAIN) return 0;
    if (zone < WZ_MUSIC_MENU) return 1;
    if (zone < WZ_NOWPLAYING) return 2;
    if (zone < WZ_SETTINGS) return 3;
    return 4;
}

static const char *const zone_names[WZ_SETTINGS_SUB] = {
    "Main Menu", "Stats", "Shuffle Menu",
    "Music Menu", "Playlists", "All Songs", "Search", "Artists", "Albums",
    "Organize", "Queue",
    "Now Playing", "Lyrics", "Queue", "Shuffle Menu",
    "Settings Menu",
};
extern int asher_settings_item_count(void);
extern const char *asher_settings_item_name(int i);
const char *asher_wheel_zone_name(int zone)
{
    if ((unsigned)zone < WZ_SETTINGS_SUB) return zone_names[zone];
    if (zone >= WZ_SETTINGS_SUB && zone < WZ_SETTINGS_SUB + asher_settings_item_count())
        return asher_settings_item_name(zone - WZ_SETTINGS_SUB);
    return NULL;
}

int asher_wheel_for(int zone)
{
    if (zone == WZ_BOOT) return 30;                /* the logo screen: 30 per spin */
    if ((unsigned)zone >= WZ_COUNT) zone = WZ_OTHER;
    int a = asher_wheel_area_of(zone);
    if (a && asher_wheel_sep[a]) return asher_wheel_part[zone];
    return asher_wheel_area[a];
}

/* /.rockbox/asher/wheel.txt: "W1", then per area "separate speed", then
 * every part's speed, then the volume speed */
#define WHEEL_FILE "/.rockbox/asher/wheel.txt"
void asher_wheel_save(void)
{
    char buf[200];
    int n = snprintf(buf, sizeof(buf), "W1");
    for (int a = 0; a < WZ_AREAS; a++)
        n += snprintf(buf + n, sizeof(buf) - n, " %d %d", asher_wheel_sep[a], asher_wheel_area[a]);
    for (int z = 0; z < WZ_COUNT; z++)
        n += snprintf(buf + n, sizeof(buf) - n, " %d", asher_wheel_part[z]);
    int m = snprintf(buf + n, sizeof(buf) - n, " %d\n", asher_wheel_area[WZ_AREAS]);
    int fd = open(WHEEL_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0)
    {
        n += m;
        if (n > (int)sizeof(buf) - 1) n = sizeof(buf) - 1;
        write(fd, buf, n);
        close(fd);
    }
}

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

static bool wheel_load(void)
{
    char wb[200];
    int vals[2 * WZ_AREAS + WZ_COUNT + 1];
    int nv = 0;
    int fd = open(WHEEL_FILE, O_RDONLY);
    if (fd < 0) return false;
    int n = read(fd, wb, sizeof(wb) - 1);
    close(fd);
    if (n < 2 || wb[0] != 'W' || wb[1] != '1') return false;
    wb[n] = '\0';
    for (char *p = wb + 2; *p && nv < (int)ARRAYLEN(vals); )
    {
        while (*p == ' ') p++;
        if (*p < '0' || *p > '9') break;
        int v = 0;
        while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        vals[nv++] = v;
    }
    if (nv < 2 * WZ_AREAS) return false;
    for (int a = 0; a < WZ_AREAS; a++)
    {
        asher_wheel_sep[a] = a != 0 && vals[2 * a] == 1;
        if (vals[2 * a + 1] >= 5 && vals[2 * a + 1] <= 50)
            asher_wheel_area[a] = vals[2 * a + 1];
    }
    for (int i = 2 * WZ_AREAS; i < 2 * WZ_AREAS + WZ_COUNT; i++)
    {
        int v = vals[i];
        if (!(i < nv && v >= 5 && v <= 50))
            v = asher_wheel_area[asher_wheel_area_of(i - 2 * WZ_AREAS)];
        asher_wheel_part[i - 2 * WZ_AREAS] = v;
    }
    int v = vals[ARRAYLEN(vals) - 1];
    if (nv != (int)ARRAYLEN(vals) || !(v >= 5 && v <= 50))
        v = asher_wheel_for(WZ_NOWPLAYING);
    asher_wheel_area[WZ_AREAS] = v;
    return true;
}

void asher_prefs_load(void)
{
    char buf[128];
    int fd = open(PREFS_FILE, O_RDONLY), n = 0;
    if (fd >= 0) { n = read(fd, buf, sizeof(buf) - 1); close(fd); }
    if (n < 0) n = 0;
    buf[n] = '\0';
    bool got_m = false, got_u = false;     /* older files have one speed for all */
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

    /* 2.9.11: the speed of every part */
    if (!wheel_load())
    {
        /* older prefs: three speeds */
        asher_wheel_area[0] = asher_wheel_main;
        asher_wheel_area[4] = asher_wheel;
        asher_wheel_area[1] = asher_wheel;
        asher_wheel_area[3] = asher_wheel_music;
        asher_wheel_area[2] = asher_wheel_music;
        for (int z = 0; z < WZ_COUNT; z++)
            asher_wheel_part[z] = asher_wheel_area[asher_wheel_area_of(z)];
        asher_wheel_area[WZ_AREAS] = asher_wheel_music;
    }
    asher_wheel_apply();
#ifdef HAVE_HEADPHONE_DETECTION
    /* 2.4: pause when the headphones come out, unless set otherwise */
    if (!seen_h && global_settings.unplug_mode == 0)
    {
        global_settings.unplug_mode = 1;
        settings_save();
    }
#endif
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
