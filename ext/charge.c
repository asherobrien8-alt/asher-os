/* Charge limit: stops charging at 80 to 95 percent, like a phone does.
 *
 * The iPod's charging chip (LTC4066) has a "suspend" pin that cuts it off
 * from USB power; the iPod then runs from its battery. It works while Asher
 * OS is running, not when the iPod is switched off or in Apple's software.
 *
 * The battery reads higher while it's being charged than it really is, so
 * every four minutes the power is cut for seven seconds to see how full it is
 * (battery.c). At the limit charging pauses for two minutes, and only if the battery is
 * really there does it stay off; otherwise it gets five more minutes.
 *
 * Before it's ever used, the pin is tried out for two seconds right after the
 * cable goes in, before a computer can have the drive: if cutting the power
 * looked like the cable being pulled, a copy could break. The answer is kept
 * in charge.txt. */
#include "ext.h"
#include "ext_int.h"

#define SAVE "/.rockbox/asher/charge.txt"

static volatile int limit = 80, works;     /* works: 0 not tried yet, 1 yes, -1 no */
static volatile bool dirty, cut, told;
static volatile enum { CHARGE, REST, HOLD, TRY, LOOK } st;
static int asked = 500;                    /* what the USB code last asked for */
static long until, next, looked, keep;

static void set_pin(void)
{
    if (cut)
    {
        GPIO_SET_BITWISE(GPIOL_ENABLE, 4);
        GPIO_SET_BITWISE(GPIOL_OUTPUT_EN, 4);
    }
    ORIG(void (*)(int), t_maxcur)(cut ? 0 : asked);
}
static void go(int s, long ticks)
{
    st = s; until = current_tick + ticks;
    bool c = s != CHARGE;
    if (c != cut) { cut = c; set_pin(); }
}
/* the USB code changes the current when a computer says hello */
void x_maxcurrent(int ma)
{
    asked = ma;
    set_pin();
}
/* from the power thread, twice a second */
unsigned int x_power_inputs(void)
{
    unsigned int in = power_input_status();
    skip_settle();
    long now = current_tick;
    if (next && TIME_BEFORE(now, next)) return in;
    next = now + HZ;
    battery_step(in & POWER_INPUT_USB, (in & POWER_INPUT_USB) && !cut, works > 0 && (limit < 100 || battery_level() < 90));
    if (!(in & POWER_INPUT_USB))           /* not plugged in */
    {
        static int gone;                   /* it looked like a pulled cable, or was one: three times is no accident */
        if (st == TRY && ++gone == 3) { works = -1; dirty = true; }
        /* full enough: keep the power off already, so that nothing goes in when the cable does */
        bool ready = works > 0 && limit < 100 && battery_level() >= limit - 1;
        if (ready ? st != HOLD : st != CHARGE || until) { go(ready ? HOLD : CHARGE, 0); until = 0; }
        told = false;
        looked = now - 230 * HZ;           /* the first look comes soon after plugging in */
        return in;
    }
    if (st == TRY)
    {
        if (TIME_BEFORE(now, until)) return in;
        works = charging_state() ? -1 : 1; /* (full already: not charging anyway, HOLD looks again) */
        dirty = true;
        go(CHARGE, 0);
        return in;
    }
    if (works == 0)
    {
        if (limit < 100 && !usb_exclusive_storage()) go(TRY, 2 * HZ);
        return in;
    }
    if (st == LOOK)
    {
        if (TIME_BEFORE(now, until)) return in;
        go(CHARGE, 0);
        until = keep;
        looked = now;
        return in;
    }
    if (st == CHARGE && works > 0 && TIME_AFTER(now, looked + 240 * HZ) && charging_state() && (limit < 100 || battery_level() < 90))
    {
        keep = until;
        go(LOOK, 7 * HZ);
        return in;
    }
    if (works < 0 || limit >= 100) { if (cut) go(CHARGE, 0); return in; }
    int bat = battery_level();
    static int odd;                        /* still charging though it's cut: it doesn't work after all */
    odd = cut && charging_state() ? odd + 1 : 0;
    if (odd > 10) { works = -1; dirty = true; go(CHARGE, 0); return in; }
    if (bat < 0) return in;
    switch (st)
    {
    case CHARGE:
        if (bat >= limit && TIME_AFTER(now, until)) go(REST, 120 * HZ);
        break;
    case REST:
        if (TIME_BEFORE(now, until)) break;
        if (bat >= limit - 1) go(HOLD, 0); else go(CHARGE, 300 * HZ);
        break;
    case HOLD:
        if (!until) until = now;           /* it was ready before the cable went in */
        if (bat <= limit - 3) go(CHARGE, 300 * HZ);
        else if (bat >= 99 && TIME_AFTER(now, until + 90 * 60 * HZ))     /* it would be down by now */
        { works = -1; dirty = true; go(CHARGE, 0); }
        break;
    default: break;
    }
    return in;
}
bool charge_held(void) { return st == REST || st == HOLD; }
bool charge_news(void)                     /* it has just stopped: say so, once per time it's plugged in */
{
    if (!charge_held() || told || !charger_inserted()) return false;
    told = true;
    return true;
}
/* what to say about the battery while plugged in */
void charge_words(char *b, size_t n)
{
    int bat = battery_level();
    if (charge_held()) snprintf(b, n, "Paused %d%%, limit %d%%", bat, limit);
    else snprintf(b, n, bat >= 100 ? "Charged" : "Charging  %d%%", bat);
}

static void save(void)
{
    char b[16];
    int fd = open(SAVE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;
    snprintf(b, sizeof(b), "%d:%d", limit, works);
    write(fd, b, strlen(b));
    close(fd);
}
void charge_save(void)                     /* from the main screen: the power thread can't use the disk */
{
    if (dirty && !usb_exclusive_storage()) { dirty = false; save(); }
}

/* ---- Settings > Charge Limit ---- */
static int get(void) { return limit; }
static int pick(int v)
{
    limit = v;
    if (works < 0) works = 0;              /* picking again tries it again */
    if (st == HOLD || st == REST) go(CHARGE, 0);
    dirty = false;
    save();
    return 0;
}
ASHER_CHOICE(cl0, "80%  (best for the battery)", pick, 80, get, 80);
ASHER_CHOICE(cl1, "85%", pick, 85, get, 85);
ASHER_CHOICE(cl2, "90%", pick, 90, get, 90);
ASHER_CHOICE(cl3, "95%", pick, 95, get, 95);
ASHER_CHOICE(cl4, "100%  (no limit)", pick, 100, get, 100);
MAKE_MENU(charge_menu, "Charge Limit", NULL, Icon_NOICON, &cl0, &cl1, &cl2, &cl3, &cl4);

static const struct menu_item_ex *items[15];

void charge_start(void)
{
    for (int i = 0, n = 0; i < 14; i++)
    {
        items[n++] = settings_sub[i];
        if (i == 7) items[n++] = &charge_menu;             /* after Screen Off Timer */
    }
    settings_item.flags = 0xf010;
    *(const void **)((char *)&settings_item + 4) = items;
    char b[16];
    int fd = open(SAVE, O_RDONLY);
    if (fd < 0) return;
    int n = read(fd, b, sizeof(b) - 1);
    close(fd);
    if (n < 4) return;
    b[n] = 0;
    int v = atoi(b);
    const char *c = strchr(b, ':');
    if (v >= 80 && v <= 100) limit = v;
    if (c) works = atoi(c + 1);
}
