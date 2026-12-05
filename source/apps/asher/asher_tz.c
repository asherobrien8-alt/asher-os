/* Asher OS 2.7.4: quick time zone switch.
 * Picking a new zone moves the clock by the difference between the two
 * zones (summer time included) and keeps the minutes and seconds as they
 * are, so the time never has to be set again by hand. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "time.h"
#include "timefuncs.h"
#include "settings.h"
#include "splash.h"
#include "asher_prefs.h"
#include "asher_tz.h"

enum { DST_NONE, DST_US, DST_EU };

static const struct { const char *name; int std_min; int dst; } zones[] = {
    { "Hawaii",                 -10 * 60, DST_NONE },
    { "Alaska",                  -9 * 60, DST_US   },
    { "Pacific (Las Vegas)",     -8 * 60, DST_US   },
    { "Mountain (Wyoming)",      -7 * 60, DST_US   },
    { "Arizona",                 -7 * 60, DST_NONE },
    { "Central",                 -6 * 60, DST_US   },
    { "Eastern",                 -5 * 60, DST_US   },
    { "Atlantic (Puerto Rico)",  -4 * 60, DST_NONE },
    { "London",                   0,      DST_EU   },
    { "Central Europe",           1 * 60, DST_EU   },
    { "Japan / Korea",            9 * 60, DST_NONE },
};
#define NZONES ((int)(sizeof(zones) / sizeof(zones[0])))

int asher_tz = TZ_DEFAULT;

/* our own calendar maths (the C library's mktime/gmtime can apply the
 * computer's own time zone in the simulator; these never do) */
static long days_from_civil(int y, int m, int d)      /* m 1..12 */
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static void civil_from_days(long z, int *y, int *m, int *d)
{
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    long doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long yy = yoe + era * 400;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yy + (*m <= 2));
}
static long long tm_to_secs(const struct tm *t)
{
    return (long long)days_from_civil(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday) * 86400
         + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}
static void secs_to_tm(long long s, struct tm *t)
{
    long days = (long)(s >= 0 ? s / 86400 : (s - 86399) / 86400);
    long rem = (long)(s - (long long)days * 86400);
    int y, m, d;
    civil_from_days(days, &y, &m, &d);
    memset(t, 0, sizeof(*t));
    t->tm_year = y - 1900; t->tm_mon = m - 1; t->tm_mday = d;
    t->tm_hour = rem / 3600; t->tm_min = (rem / 60) % 60; t->tm_sec = rem % 60;
    t->tm_wday = (int)((days % 7 + 11) % 7);        /* 1970-01-01 was a Thursday */
    t->tm_yday = (int)(days - days_from_civil(y, 1, 1));
}

/* seconds since 1970 (UTC) of 00:00 on the nth Sunday of a month
   (n = -1: the last one) */
static long long nth_sunday(int year, int mon, int n)
{
    long long first = (long long)days_from_civil(year, mon + 1, 1) * 86400;
    struct tm g; secs_to_tm(first, &g);
    int day = 1 + (7 - g.tm_wday) % 7;          /* first Sunday */
    if (n > 0) day += 7 * (n - 1);
    else
    {
        static const int len[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
        while (day + 7 <= len[mon]) day += 7;   /* Mar / Oct have 31 days */
    }
    return first + (long long)(day - 1) * 86400;
}

/* minutes ahead of UTC for zone z at the moment utc */
static int offset_at(int z, long long utc)
{
    int std = zones[z].std_min;
    if (zones[z].dst == DST_NONE) return std;
    struct tm g; secs_to_tm(utc, &g);
    int y = g.tm_year + 1900;
    long long on, off;
    if (zones[z].dst == DST_US)
    {   /* 2:00 local standard time .. 2:00 local summer time */
        on  = nth_sunday(y, 2, 2)  + 2 * 3600 - std * 60;
        off = nth_sunday(y, 10, 1) + 2 * 3600 - (std + 60) * 60;
    }
    else
    {   /* 01:00 UTC on the last Sundays of March and October */
        on  = nth_sunday(y, 2, -1) + 3600;
        off = nth_sunday(y, 9, -1) + 3600;
    }
    return (utc >= on && utc < off) ? std + 60 : std;
}

static void move_clock(int from, int to)
{
    struct tm *now = get_time();
    if (!now || now->tm_year < 100) return;     /* clock never set */
    long long local = tm_to_secs(now);
    /* this zone's offset, looked up at the UTC the clock is showing */
    long long utc = local - (long long)zones[from].std_min * 60;
    utc = local - (long long)offset_at(from, utc) * 60;
    long long nl = utc + (long long)offset_at(to, utc) * 60;
    struct tm out; secs_to_tm(nl, &out);
    set_time(&out);
}

const char *asher_tz_name(void)
{
    return (asher_tz >= 0 && asher_tz < NZONES) ? zones[asher_tz].name : "";
}

int asher_tz_count(void) { return NZONES; }

int asher_tz_screen(void)
{
    static struct opt_items items[NZONES];
    for (int i = 0; i < NZONES; i++)
    {
        items[i].string = (const unsigned char *)zones[i].name;
        items[i].voice_id = -1;
    }
    int old = asher_tz, pick = asher_tz;
    if (old < 0 || old >= NZONES) old = pick = TZ_DEFAULT;
    set_option("Time Zone", &pick, RB_INT, items, NZONES, NULL);
    if (pick != old && pick >= 0 && pick < NZONES)
    {
        move_clock(old, pick);
        asher_tz = pick;
        asher_prefs_save();
        splash(HZ, "Clock moved to the new time zone");
    }
    return 0;
}
