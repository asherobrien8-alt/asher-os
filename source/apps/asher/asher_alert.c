/* Asher OS 2.7.3: low battery warning.
 * When the battery holds at 2% (or less) the iPod buzzes twice like a
 * text message (through the click speaker, or a small vibration motor if
 * one has been fitted in its place), and plays a short soft three-note chime of its own over
 * the music, with the music turned down while it plays.
 * Same care as the low-battery shutdown: never in the first two minutes
 * after switching on (the reading settles), never while charging, the
 * level has to stay low for several seconds, and it only happens once per
 * charge (it comes back after charging, or if the battery reads 5%+). */
#include <stdbool.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "powermgmt.h"
#include "power.h"
#include "pcm.h"
#include "pcm_mixer.h"
#include "asher_ui.h"
#include "asher_font3d.h"
#include "asher_alert.h"
#if defined(IPOD_VIDEO) && !defined(SIMULATOR)
#include "piezo.h"
#endif

#define WARN_PCT      2
#define REARM_PCT     5
#define BOOT_QUIET    (120 * HZ)     /* first two minutes: never */
#define HOLD_SECS     8              /* the low reading has to stay */

/* ---- the chime: E5, C5, G4, ringing into each other like a bell ------ */
static const struct { unsigned short hz, start_ms, len_ms; } notes[3] = {
    { 659, 0, 330 }, { 523, 170, 330 }, { 392, 340, 560 } };
#define CHIME_MS 900
#define NOTE_AMP 11000              /* three overlapping: about half volume */

static short sine[256];
static bool sine_ok;
static uint32_t ch_rate, ch_pos, ch_total, ch_step[3], ch_phase[3];
#define CHUNK 512
static int16_t ch_buf[2][CHUNK * 2];
static int ch_which;
static volatile bool ch_playing;
static long ch_done_at;

static void make_sine(void)
{
    /* Bhaskara's sine, good to about 0.2%: plenty for a chime */
    for (int i = 0; i < 256; i++)
    {
        int d = (i * 360) / 256;                  /* degrees */
        int s = 1, x = d;
        if (x >= 180) { x -= 180; s = -1; }
        long num = 4L * x * (180 - x), den = 40500L - (long)x * (180 - x);
        sine[i] = (short)(s * (num * 32767 / den));
    }
    sine_ok = true;
}

static void synth(int16_t *out, int frames)
{
    for (int f = 0; f < frames; f++)
    {
        uint32_t t = ch_pos + f;
        int32_t sum = 0;
        for (int n = 0; n < 3; n++)
        {
            uint32_t st = notes[n].start_ms * ch_rate / 1000;
            uint32_t ln = notes[n].len_ms * ch_rate / 1000;
            if (t < st || t >= st + ln) continue;
            uint32_t k = t - st;
            ch_phase[n] += ch_step[n];
            int32_t v = sine[ch_phase[n] >> 24] + sine[(ch_phase[n] >> 23) & 255] / 4;
            /* quick 5 ms rise, then a soft fall to nothing */
            uint32_t att = ch_rate / 200;
            int32_t env = k < att ? (int32_t)(k * 256 / att)
                                  : (int32_t)(((ln - k) * 256 / ln) * ((ln - k) * 256 / ln) / 256);
            sum += v * env / 256 * NOTE_AMP / 32767;
        }
        if (sum > 32000) sum = 32000;
        if (sum < -32000) sum = -32000;
        out[2 * f] = out[2 * f + 1] = (int16_t)sum;
    }
    ch_pos += frames;
}

static void chime_more(const void **start, size_t *size)
{
    if (ch_pos >= ch_total) { *size = 0; ch_playing = false; return; }
    int n = MIN(CHUNK, (int)(ch_total - ch_pos));
    ch_which ^= 1;
    synth(ch_buf[ch_which], n);
    *start = ch_buf[ch_which];
    *size = n * 4;
}

static void chime_start(void)
{
    if (!sine_ok) make_sine();
    ch_rate = mixer_get_frequency();
    if (!ch_rate) ch_rate = 44100;
    ch_pos = 0;
    ch_total = CHIME_MS * ch_rate / 1000;
    for (int n = 0; n < 3; n++)
    {
        ch_phase[n] = 0;
        ch_step[n] = (uint32_t)(((uint64_t)notes[n].hz << 32) / ch_rate);
    }
    /* the music steps back to about a third while the chime plays */
    mixer_channel_set_amplitude(PCM_MIXER_CHAN_PLAYBACK, MIX_AMP_UNITY * 3 / 10);
    mixer_channel_set_amplitude(PCM_MIXER_CHAN_VOICE, MIX_AMP_UNITY);
    static const struct mixer_play_cbs cbs = { .get_more = chime_more };
    const void *s; size_t sz;
    ch_which = 0;
    synth(ch_buf[0], CHUNK);
    s = ch_buf[0]; sz = CHUNK * 4;
    ch_playing = true;
    mixer_channel_play_data(PCM_MIXER_CHAN_VOICE, &cbs, s, sz);
}

/* the buzz: one firm ~0.8 s pulse (runs on the piezo thread,
   so nothing here waits for it) */
static void buzz(void)
{
#if defined(IPOD_VIDEO) && !defined(SIMULATOR)
    piezo_play_for_tick(piezo_hz(175), 0x80, HZ * 8 / 10);
#endif
}

static void warn_now(bool may_wait)
{
    chime_start();
    buzz();
    ch_done_at = current_tick + HZ;            /* music back up after this */
    if (aui_screen_on())
        asher_toast_hold("Battery 2% - charge soon", 4 * HZ, may_wait);
}

/* called about ten times a second from the helper thread */
void asher_alert_tick(void)
{
    static long last_check;
    static int low_secs;
    static bool warned;

    /* bring the music back up once the chime is done */
    if (ch_done_at && TIME_AFTER(current_tick, ch_done_at)
        && (!ch_playing || TIME_AFTER(current_tick, ch_done_at + 2 * HZ)))
    {
        ch_done_at = 0;
        mixer_channel_set_amplitude(PCM_MIXER_CHAN_PLAYBACK, MIX_AMP_UNITY);
    }
    if (TIME_BEFORE(current_tick, last_check + HZ)) return;
    last_check = current_tick;

    int pct = battery_level();
    bool charging = false;
#if CONFIG_CHARGING
    charging = power_input_present();
#endif
    if (charging || pct >= REARM_PCT) { warned = false; low_secs = 0; return; }
    if (current_tick < BOOT_QUIET || pct < 0 || pct > WARN_PCT) { low_secs = 0; return; }
    if (warned) return;
    if (++low_secs < HOLD_SECS) return;
    warned = true;
    warn_now(false);
}

/* Settings test hook: play it now (no battery checks) */
void asher_alert_test(void)
{
    warn_now(true);
}
