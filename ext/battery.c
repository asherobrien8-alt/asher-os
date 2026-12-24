/* The battery percentage.
 *
 * All the iPod can measure is the battery's voltage, and charging pushes that
 * up, so the firmware's number jumps up when the cable goes in and drops when
 * it comes out. Here the voltage only counts while the iPod runs from the
 * battery: charge.c cuts the power for a few seconds every four minutes so
 * that there's something honest to go by. The number on screen then moves
 * towards it a step at a time: up while charging, down while not. */
#include "ext.h"
#include "ext_int.h"

static volatile int shown = -1;            /* the number everybody gets */
static int target = -1;

static int pct(int mv)
{
    const unsigned short *t = percent_to_volt_discharge;
    if (mv <= t[0]) return 0;
    if (mv >= t[10]) return 100;
    int i = 0;
    while (i < 9 && t[i + 1] <= mv) i++;
    return i * 10 + (mv - t[i]) * 10 / (t[i + 1] - t[i]);
}
int x_battery_level(void)
{
    if (shown >= 0) return shown;
    return pct(_battery_voltage() - (charging_state() ? 90 : 0));       /* the very first moment */
}
/* once a second, from the power thread. fed: power comes in; looks: charge.c gives us honest moments */
void battery_step(bool plugged, bool fed, bool looks)
{
    static int f, tb, tc, done, wild, wait, up;
    static bool raised;                    /* a battery that was just charged reads high for a while */
    int mv = _battery_voltage();
    up++;
    if (!fed)
    {
        tc = done = 0;
        if (++tb < 3) return;              /* let it settle */
        f = tb == 3 ? mv * 16 : f + (mv * 16 - f) / (tb < 20 ? 4 : 32);
        if (tb > 900) raised = false;
        /* 12: what running the iPod itself pulls it down by */
        target = pct(f / 16 + 12 - (raised ? 30 * (900 - MIN(tb, 900)) / 900 : 0));
    }
    else
    {
        tb = 0;
        if (++tc > 60) raised = true;
        done = charging_state() ? 0 : done + 1;
        if (done > 20 && mv >= 4120) target = 100;
        else if (target < 0) target = pct(mv - 90);
        else if (!looks)                   /* the best guess without */
        {
            target = MAX(target, MIN(99, pct(mv - 90)));
            if (mv >= 4150 && tc % 180 == 0) target = MIN(99, target + 1);
        }
        if (!done && target > 99) target = 99;
    }
    if (shown < 0) { shown = target; return; }
    int d = target - shown;
    wild = d > 10 || d < -10 ? wild + 1 : 0;
    bool any = wild > 30 || up < 120;      /* far off, or just switched on: go there whichever way it is */
    bool rising = plugged && !charge_held();
    if (!d || (!any && (d > 0) != rising)) { wait = 0; return; }
    if (++wait < (any ? 2 : rising ? 20 : 15)) return;
    wait = 0;
    shown += d > 0 ? 1 : -1;
}
