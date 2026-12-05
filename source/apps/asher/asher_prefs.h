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
enum { WZ_MAIN, WZ_MUSIC, WZ_OTHER, WZ_SEARCH, WZ_BOOT };
int  asher_wheel_for(int zone);
void asher_wheel_zone(int zone);   /* use that area's speed from now on */
int  asher_wheel_zone_get(void);
void asher_wheel_try(int steps);
void asher_prefs_load(void);
void asher_prefs_save(void);
void asher_batt_save_if_due(void);   /* from the UI */
void asher_wheel_apply(void);
#endif
