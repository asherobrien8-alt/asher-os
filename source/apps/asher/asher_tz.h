#ifndef ASHER_TZ_H
#define ASHER_TZ_H
#define TZ_DEFAULT 2              /* Pacific (Las Vegas) */
extern int asher_tz;              /* which zone the clock is set to */
int asher_tz_screen(void);        /* Settings > Time & Date > Time Zone */
const char *asher_tz_name(void);
int asher_tz_count(void);
#endif
