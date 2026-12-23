#ifndef ASHER_PREFS_H
#define ASHER_PREFS_H
/* small Asher OS preferences kept in /.rockbox/asher/prefs.txt */
enum { ORG_ALPHA, ORG_ARTIST, ORG_OFF };
enum { SHUF_OFF, SHUF_SONGS, SHUF_PLAYLISTS };
extern int asher_organize;     /* Music > Organize */
extern int asher_shufmode;     /* hold Menu > Shuffle */
extern int asher_wheel;        /* scroll steps in one full turn (5..50): everything else */
extern int asher_wheel_main;   /* ... main menu */
extern int asher_wheel_music;  /* ... Music */
enum { BOOT_OFF, BOOT_WHEEL, BOOT_SELECT };
extern int asher_boot_mode;    /* how the logo screen is passed at start-up */
extern int asher_boot_chime;   /* play the chime when it is */
#define WHEEL_DEFAULT 24
/* 2.9.11: every part of the OS has its own wheel zone. Zones are grouped
 * in five areas; an area either has one speed for all its parts, or
 * ("Separate speeds") each part has its own. */
enum {
    WZ_MAIN,                                   /* area 0: the main menu */
    WZ_STATS, WZ_HOME_SHUFFLE,                 /* area 1: the rest of home */
    WZ_MUSIC_MENU, WZ_PLAYLISTS, WZ_SONGS, WZ_SEARCH, WZ_ARTISTS,
    WZ_ALBUMS, WZ_ORGANIZE, WZ_QUEUE,          /* area 2: Music */
    WZ_NOWPLAYING, WZ_LYRICS, WZ_NP_QUEUE, WZ_NP_SHUFFLE,  /* area 3: Now Playing */
    WZ_SETTINGS,                               /* area 4: Settings ... */
    WZ_SETTINGS_SUB,                           /* ... + one per Settings item */
    WZ_COUNT = 32,
    WZ_BOOT = 32,                              /* the logo screen */
};
#define WZ_OTHER WZ_SETTINGS
#define WZ_MUSIC WZ_NOWPLAYING
#define WZ_AREAS 5
extern bool asher_wheel_sep[WZ_AREAS + 1];          /* area has separate speeds */
extern unsigned char asher_wheel_area[WZ_AREAS + 1]; /* [WZ_AREAS] = volume */
extern unsigned char asher_wheel_part[WZ_COUNT];
int  asher_wheel_area_of(int zone);
const char *asher_wheel_zone_name(int zone);
void asher_wheel_save(void);
int  asher_wheel_for(int zone);
void asher_wheel_zone(int zone);   /* use that area's speed from now on */
int  asher_wheel_zone_get(void);
void asher_wheel_try(int steps);
void asher_prefs_load(void);
void asher_prefs_save(void);
void asher_batt_save_if_due(void);   /* from the UI */
void asher_wheel_apply(void);
#endif
