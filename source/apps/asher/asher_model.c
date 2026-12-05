/* Asher OS 2.5.2: which iPod this is, exactly.
 *
 * The model number (like MB150) says the model, capacity, colour and year.
 * It is read once and kept in /.rockbox/asher/model.txt:
 *  - 6th/7th gen and nano 3rd gen: from the iPod's own settings chip (SysCfg)
 *  - 5th/5.5 gen: from the SysInfo file Apple's software keeps on the drive
 *    (iPod_Control/Device/SysInfo)
 * If neither is there, a good guess from the hardware is shown instead (and
 * not kept, so the real number is picked up once it can be read). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "system.h"
#include "file.h"
#include "string-extra.h"
#include "disk.h"
#include "asher_model.h"
#if (CONFIG_CPU == S5L8702) && !defined(SIMULATOR)
#include "norboot-target.h"
#endif

#define MODEL_FILE "/.rockbox/asher/model.txt"

struct known { const char *code, *name, *detail; };
static const struct known models[] = {
    /* iPod Video, 5th gen (October 2005) */
    { "A002", "iPod Video 5th gen", "30 GB  -  White  -  Late 2005" },
    { "A146", "iPod Video 5th gen", "30 GB  -  Black  -  Late 2005" },
    { "A003", "iPod Video 5th gen", "60 GB  -  White  -  Late 2005" },
    { "A147", "iPod Video 5th gen", "60 GB  -  Black  -  Late 2005" },
    { "A452", "iPod Video 5th gen", "30 GB  -  U2 Special Edition  -  2005" },
    /* iPod Video, 5.5 gen (September 2006) */
    { "A444", "iPod Video 5.5 gen", "30 GB  -  White  -  Late 2006" },
    { "A446", "iPod Video 5.5 gen", "30 GB  -  Black  -  Late 2006" },
    { "A448", "iPod Video 5.5 gen", "80 GB  -  White  -  Late 2006" },
    { "A450", "iPod Video 5.5 gen", "80 GB  -  Black  -  Late 2006" },
    { "A664", "iPod Video 5.5 gen", "30 GB  -  U2 Special Edition  -  2006" },
    /* iPod Classic */
    { "B029", "iPod Classic 6th gen", "80 GB  -  Silver  -  2007" },
    { "B147", "iPod Classic 6th gen", "80 GB  -  Black  -  2007" },
    { "B145", "iPod Classic 6th gen", "160 GB  -  Silver  -  2007" },
    { "B150", "iPod Classic 6th gen", "160 GB  -  Black  -  2007" },
    { "B562", "iPod Classic 6.5 gen", "120 GB  -  Silver  -  2008" },
    { "B565", "iPod Classic 6.5 gen", "120 GB  -  Black  -  2008" },
    { "C293", "iPod Classic 7th gen", "160 GB  -  Silver  -  2009" },
    { "C297", "iPod Classic 7th gen", "160 GB  -  Black  -  2009" },
    /* iPod nano, 3rd gen (September 2007) */
    { "A978", "iPod nano 3rd gen", "4 GB  -  Silver  -  2007" },
    { "A980", "iPod nano 3rd gen", "8 GB  -  Silver  -  2007" },
    { "B261", "iPod nano 3rd gen", "8 GB  -  Black  -  2007" },
    { "B249", "iPod nano 3rd gen", "8 GB  -  Blue  -  2007" },
    { "B253", "iPod nano 3rd gen", "8 GB  -  Green  -  2007" },
    { "B257", "iPod nano 3rd gen", "8 GB  -  (PRODUCT) RED  -  2007" },
    { "B453", "iPod nano 3rd gen", "8 GB  -  Pink  -  2008" },
};

static char m_code[16];      /* "MB150" style */
static char m_serial[24];
static char m_name[48], m_detail[64];
static bool m_done;

/* "xB150", "MB150LL/A", "B150" -> "B150" (the letter and 3 digits) */
static bool short_code(const char *s, char *out)
{
    while (*s == ' ') s++;
    size_t n = strlen(s);
    for (size_t i = 0; i + 4 <= n; i++)
        if ((s[i] == 'A' || s[i] == 'B' || s[i] == 'C')
            && s[i + 1] >= '0' && s[i + 1] <= '9' && s[i + 2] >= '0' && s[i + 2] <= '9'
            && s[i + 3] >= '0' && s[i + 3] <= '9')
        {
            memcpy(out, s + i, 4);
            out[4] = 0;
            return true;
        }
    return false;
}

static void clean(char *s)
{
    char *e = s + strlen(s);
    while (e > s && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
}

static bool read_saved(void)
{
    char buf[64];
    int fd = open(MODEL_FILE, O_RDONLY);
    if (fd < 0) return false;
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    buf[n] = 0;
    char *nl = strchr(buf, '\n');
    if (nl) { *nl = 0; strlcpy(m_serial, nl + 1, sizeof(m_serial)); clean(m_serial); }
    clean(buf);
    strlcpy(m_code, buf, sizeof(m_code));
    return m_code[0] != 0;
}

static void save(void)
{
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%s\n%s\n", m_code, m_serial);
    int fd = open(MODEL_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { write(fd, buf, n); close(fd); }
}

#if (CONFIG_CPU == S5L8702) && !defined(SIMULATOR)
static bool read_syscfg(void)
{
    static struct SysCfg sc;
    if (syscfg_read(&sc) != 0) return false;
    size_t n = MIN(sc.header.num_entries, SYSCFG_MAX_ENTRIES);
    bool got = false;
    for (size_t i = 0; i < n; i++)
    {
        char v[17];
        memcpy(v, sc.entries[i].data, 16);
        v[16] = 0;
        if (sc.entries[i].tag == SYSCFG_TAG_MODN && v[0])
        {
            char c[8];
            if (short_code(v, c)) { snprintf(m_code, sizeof(m_code), "M%s", c); got = true; }
        }
        else if (sc.entries[i].tag == SYSCFG_TAG_SRNM && v[0])
            strlcpy(m_serial, v, sizeof(m_serial));
    }
    return got;
}
#endif

/* SysInfo: lines like "ModelNumStr: xA446" and "pszSerialNumber: 8K6..." */
static bool read_sysinfo(void)
{
    static char buf[2048];
    int fd = open("/iPod_Control/Device/SysInfo", O_RDONLY);
    if (fd < 0) return false;
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    buf[n] = 0;
    bool got = false;
    for (char *line = buf; line && *line; )
    {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        clean(line);
        char c[8];
        if (!strncmp(line, "ModelNumStr:", 12) && short_code(line + 12, c))
            { snprintf(m_code, sizeof(m_code), "M%s", c); got = true; }
        else if (!strncmp(line, "pszSerialNumber:", 16))
        {
            const char *v = line + 16;
            while (*v == ' ') v++;
            strlcpy(m_serial, v, sizeof(m_serial));
        }
        line = next;
    }
    return got;
}

/* no model number anywhere: a good guess from the hardware */
static void guess(void)
{
    sector_t size = 0, freek = 0;
    volume_size(IF_MV(0,) &size, &freek);
    int gb = (int)(((unsigned long long)size * 1024ULL) / 1000000000ULL);   /* marketing GB */
#if defined(IPOD_VIDEO)
    /* 2.5.4: there's a 5th gen and a 5.5 gen version of Asher OS; each
     * knows which iPod it was made for. The capacity comes from the
     * memory (30 GB ones have 32 MB) and the drive */
    int cap = 30;
#ifndef SIMULATOR
    extern unsigned char probed_ramsize;
    if (probed_ramsize > 32) cap = gb > 65 ? 80 : 60;
#endif
#if defined(ASHER_VIDEO_GEN) && ASHER_VIDEO_GEN == 55
    strlcpy(m_name, "iPod Video 5.5 gen", sizeof(m_name));
    snprintf(m_detail, sizeof(m_detail), "%d GB  -  Late 2006", cap == 60 ? 80 : cap);
#else
    strlcpy(m_name, "iPod Video 5th gen", sizeof(m_name));
    snprintf(m_detail, sizeof(m_detail), "%d GB  -  Late 2005", cap == 80 ? 60 : cap);
#endif
#elif defined(IPOD_NANO3G)
    strlcpy(m_name, "iPod nano 3rd gen", sizeof(m_name));
    snprintf(m_detail, sizeof(m_detail), "%d GB  -  2007", gb > 6 ? 8 : 4);
#else
    strlcpy(m_name, "iPod Classic", sizeof(m_name));
    snprintf(m_detail, sizeof(m_detail), "%d GB", gb > 140 ? 160 : (gb > 100 ? 120 : 80));
#endif
}

static void describe(void)
{
    char c[8];
    if (short_code(m_code, c))
        for (unsigned i = 0; i < sizeof(models) / sizeof(models[0]); i++)
            if (!strcmp(models[i].code, c))
            {
                strlcpy(m_name, models[i].name, sizeof(m_name));
                strlcpy(m_detail, models[i].detail, sizeof(m_detail));
                return;
            }
    /* a number we don't know: the hardware guess, with the number */
    guess();
}

static void detect(void)
{
    if (m_done) return;
    m_done = true;
    if (read_saved()) { describe(); return; }
    bool got = false;
#if (CONFIG_CPU == S5L8702) && !defined(SIMULATOR)
    got = read_syscfg();
#endif
    if (!got) got = read_sysinfo();
    if (got) { save(); describe(); }
    else guess();
}

const char *asher_model_name(void)   { detect(); return m_name; }
const char *asher_model_detail(void) { detect(); return m_detail; }
const char *asher_model_number(void) { detect(); return m_code; }
const char *asher_model_serial(void) { detect(); return m_serial; }
