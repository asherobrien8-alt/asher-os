/* Asher OS 2.9.16 for the iPod Video: wired / Bluetooth sound, seeking,
 * the volume percentage and the time shown on screen.
 *
 * The Bluetooth board hangs off the headphone jack's pads, so with Sound Mode
 * on Auto:  headphones plugged in = wired,  headphones out = Bluetooth.
 * (The iPod can't sense the board's own power switch: it isn't connected to
 * anything the iPod can read.)
 *
 * Each mode has its own copy of every setting in Settings > Sound: volume,
 * volume limit, bass, treble, EQ, balance, channels and effects. Whatever is
 * changed in the menus belongs to the mode that's on at the time.
 * Saved in /.rockbox/asher/sound.dat, and only when the mode changes: until
 * then the current mode's settings are simply the player's own. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <fcntl.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "settings.h"
#include "settings_list.h"
#include "misc.h"
#include "menu.h"
#include "button.h"
#include "backlight.h"
#include "audio.h"
#include "sound.h"
#include "action.h"
#include "metadata.h"
#include "dsp_proc_settings.h"
#include "asher/asher_font3d.h"
#include "asher/asher_media.h"
#include "asher/asher_check.h"

#define SOUND_FILE "/.rockbox/asher/sound.dat"
#define OLD_FILE   "/.rockbox/asher/audio.txt"      /* 2.9.14 */
#define MAGIC      0x31355341                       /* "AS51" */
#define BT_START   (-16)
#define BT_MAX     (-8)
#define MAXV       96
#define EQ_INTS    ((int)(sizeof(global_settings.eq_band_settings) / (sizeof(int))))

enum { MODE_BT, MODE_WIRED };
enum { PREF_AUTO, PREF_WIRED, PREF_BT,
       PREF_HAND };       /* 3-6: picked by hand, until the plug changes: 3 + mode * 2 + plugged in */

static struct {
    int magic, n, pref, mode;
    int v[2][MAXV];
} st;
static bool ready, home_up, boot_pop;

/* ---- the settings that belong to a mode ---- */
static bool shared(const void *p)      /* playback things, the same in both */
{
    return p == &global_status.resume_pitch || p == &global_status.resume_speed
        || p == &global_settings.timestretch_enabled
        || p == &global_settings.crossfade
        || p == &global_settings.crossfade_fade_in_delay
        || p == &global_settings.crossfade_fade_out_delay
        || p == &global_settings.crossfade_fade_in_duration
        || p == &global_settings.crossfade_fade_out_duration
        || p == &global_settings.crossfade_fade_out_mixmode
#ifdef HAVE_PLAY_FREQ
        || p == &global_settings.play_frequency
#endif
        || p == &global_settings.replaygain_settings.type
        || p == &global_settings.replaygain_settings.noclip
        || p == &global_settings.replaygain_settings.preamp;
}

/* copy the live settings to s[] (put = false) or back; returns how many */
static int walk(int *s, bool put)
{
    int count, n = 0;
    const struct settings_list *l = get_settings_list(&count);
    for (int i = 0; i < count && n < MAXV - EQ_INTS - 2; i++)
    {
        if (!(l[i].flags & (F_SOUNDSETTING | F_EQSETTING))) continue;
        int type = l[i].flags & F_T_MASK;
        void *p = l[i].setting;
        if (shared(p) || p == &global_status.volume) continue;
        if (type == F_T_INT || type == F_T_UINT)
        {
            if (put) *(int *)p = s[n]; else s[n] = *(int *)p;
        }
        else if (type == F_T_BOOL)
        {
            if (put) *(bool *)p = s[n] != 0; else s[n] = *(bool *)p;
        }
        else continue;
        n++;
    }
    int *eq = (int *)global_settings.eq_band_settings;
    for (int i = 0; i < EQ_INTS; i++, n++)
        if (put) eq[i] = s[n]; else s[n] = eq[i];
    if (put) global_settings.volume_limit = s[n]; else s[n] = global_settings.volume_limit;
    n++;
    if (put) global_status.volume = s[n]; else s[n] = global_status.volume;
    return n + 1;
}
#define LIMIT(m) st.v[m][st.n - 2]
#define VOL(m)   st.v[m][st.n - 1]

static void apply(void)
{
    if (global_status.volume > global_settings.volume_limit)
        global_status.volume = global_settings.volume_limit;
    sound_settings_apply();
    dsp_set_crossfeed_type(global_settings.crossfeed);
    dsp_set_crossfeed_direct_gain(global_settings.crossfeed_direct_gain);
    dsp_set_crossfeed_cross_params(global_settings.crossfeed_cross_gain,
                                   global_settings.crossfeed_hf_attenuation,
                                   global_settings.crossfeed_hf_cutoff);
    dsp_eq_enable(global_settings.eq_enabled);
    dsp_set_eq_precut(global_settings.eq_precut);
    for (int i = 0; i < EQ_NUM_BANDS; i++)
        dsp_set_eq_coefs(i, &global_settings.eq_band_settings[i]);
    dsp_dither_enable(global_settings.dithering_enabled);
    dsp_surround_set_balance(global_settings.surround_balance);
    dsp_surround_set_cutoff(global_settings.surround_fx1, global_settings.surround_fx2);
    dsp_surround_mix(global_settings.surround_mix);
    dsp_surround_enable(global_settings.surround_enabled);
    dsp_afr_enable(global_settings.afr_enabled);
    dsp_pbe_precut(global_settings.pbe_precut);
    dsp_pbe_enable(global_settings.pbe);
    dsp_set_compressor(&global_settings.compressor_settings);
    settings_save();
    setvol();
}

static void save(void)
{
    int fd = open(SOUND_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { write(fd, &st, sizeof(st)); close(fd); }
}

static int wanted(void)
{
    if (st.pref >= PREF_HAND)
    {
        /* works after a restart too: a plug moved while it was off counts */
        int k = st.pref - PREF_HAND;
        if ((k & 1) == !!headphones_inserted()) return k >> 1;
        st.pref = PREF_AUTO;
    }
    if (st.pref == PREF_WIRED) return MODE_WIRED;
    if (st.pref == PREF_BT) return MODE_BT;
    return headphones_inserted() ? MODE_WIRED : MODE_BT;
}

static void popup(void)
{
    backlight_on();      /* the screen is usually off when a plug is pulled */
    asher_toast_hold(st.mode == MODE_BT ? "Bluetooth Mode" : "Wired Mode", 2 * HZ, false);
}

static bool set_mode(int m)
{
    if (m == st.mode) return false;
    walk(st.v[st.mode], false);
    st.mode = m;
    walk(st.v[m], true);
    apply();
    save();
    return true;
}

/* ---- hooks ---- */

/* plug / unplug event. The event only says that something changed; what's
 * plugged in is read again, so a wiggled plug can't leave the wrong mode. */
void asher_hp_change(int inserted)
{
    (void)inserted;
    if (!ready) return;
    int pref = st.pref;
    if (set_mode(wanted())) popup();
    else if (pref != st.pref) save();
}

static int num_after(const char *s, char key, int def)
{
    for (; *s; s++)
        if (s[0] == key && s[1] == '=') return atoi(s + 2);
    return def;
}

void asher_prefs_load(void);
/* at start-up, after the preferences are read */
void asher_audio_init(void)
{
    asher_prefs_load();
    if (ready) return;                 /* a theme change runs this again */
    ready = true;

    int fd = open(SOUND_FILE, O_RDONLY), got = 0;
    if (fd >= 0) { got = read(fd, &st, sizeof(st)); close(fd); }
    if (got == (int)sizeof(st) && st.magic == MAGIC
        && (unsigned)st.mode <= MODE_WIRED && (unsigned)st.pref < PREF_HAND + 4)
    {
        /* the player's own settings are the ones of the mode that was on
         * when it was switched off */
        int other = !st.mode, n = walk(st.v[st.mode], false);
        if (n != st.n)                 /* different firmware: start over */
            memcpy(st.v[other], st.v[st.mode], sizeof(st.v[0]));
        st.n = n;
        set_mode(wanted());
    }
    else
    {
        /* first time: both start as they are now, with 2.9.14's volumes */
        char buf[64];
        int len = 0;
        fd = open(OLD_FILE, O_RDONLY);
        if (fd >= 0) { len = read(fd, buf, sizeof(buf) - 1); close(fd); }
        buf[len > 0 ? len : 0] = '\0';
        st.magic = MAGIC;
#ifdef TAYLOR                      /* hers has no Bluetooth board: always the wired sound */
        st.pref = PREF_WIRED;
#else
        st.pref = PREF_AUTO;
#endif
        st.n = walk(st.v[MODE_BT], false);
        memcpy(st.v[MODE_WIRED], st.v[MODE_BT], sizeof(st.v[0]));
        LIMIT(MODE_WIRED) = num_after(buf, 'l', LIMIT(MODE_BT));
        VOL(MODE_WIRED) = num_after(buf, 'w', VOL(MODE_BT));
        VOL(MODE_BT) = num_after(buf, 'b', BT_START);
        if (LIMIT(MODE_BT) > BT_MAX) LIMIT(MODE_BT) = BT_MAX;
        st.mode = wanted();
        walk(st.v[st.mode], true);
        apply();
        save();
    }
#ifdef TAYLOR
    boot_pop = st.pref != PREF_WIRED;
#else
    boot_pop = true;
#endif
}

/* the home screen is about to open (root_menu.c) */
void asher_home_opening(void) { home_up = true; }

/* runs whenever an Asher OS screen redraws (aui_update): once, just after
 * start-up, say which mode it's in */
void asher_batt_save_if_due(void);
extern int aui_depth;
static volatile bool waking, drew;
void asher_tick(void)
{
    drew = true;
    if (boot_pop && home_up && aui_depth > 0)
    {
        boot_pop = false;
        popup();
    }
    asher_batt_save_if_due();
}

/* ---- holding skip: smooth, starts slow, speeds up, never too fast ---- */
#define SEEK_START 4000            /* song ms per second held, to begin with */
#define SEEK_GAIN  60              /* faster by this much every 1/100 s */
#define SEEK_MAX   25000           /* and no faster than this */
extern long asher_stuck_since;     /* the "song got stuck" timer (asher_ui.c) */
void asher_seek(struct amedia *m, int a)
{
    struct mp3entry *id3 = audio_current_track();
    long now = current_tick;
    if (!m->seeking)
    {
        if (!(audio_status() & AUDIO_STATUS_PLAY) || !id3 || !id3->length) return;
        audio_pre_ff_rewind();
        m->seeking = true;
        m->seek_pos = id3->elapsed;
        m->step = now;                         /* when it began */
        m->next_step = now - HZ / 4;           /* the last move */
    }
    long dt = now - m->next_step;
    if (dt <= 0) return;
    if (dt > HZ / 4) dt = HZ / 4;              /* a slow screen never makes it jump */
    m->next_step = now;
    long rate = SEEK_START + (now - m->step) * SEEK_GAIN;
    if (rate > SEEK_MAX) rate = SEEK_MAX;
    long move = rate * dt / HZ;
    m->seek_pos += a == ACTION_WPS_SEEKFWD ? move : -move;
    if (m->seek_pos < 0) m->seek_pos = 0;
    if (id3 && m->seek_pos > (long)id3->length) m->seek_pos = id3->length;
    /* the song stands still while it's held: that isn't "stuck" (long holds
     * used to restart the song) */
    asher_stuck_since = 0;
}

/* ---- the time on screen never jumps back after a seek ---- */
/* The player takes a moment to do a seek. Until it has, it goes on reporting
 * the old position (sometimes for a second), which put the time bar back
 * where it was. So the new time is shown at once, and for a few seconds
 * reports that can only be from before the seek are left out. */
#define SEEK_GUARD (6 * HZ)
static struct { bool on; long to, from, when; } sg;
void asher_ff(long to)
{
    struct mp3entry *id3 = audio_current_track();
    if (id3)
    {
        sg.on = false;
        sg.to = to;
        sg.from = id3->elapsed;
        sg.when = current_tick;
        sg.on = to != sg.from;
        id3->elapsed = to;
    }
    audio_ff_rewind(to);
}
void audio_pcmbuf_position_callback(unsigned long elapsed, off_t offset, unsigned int key);
void asher_position(unsigned long elapsed, off_t offset, unsigned int key)
{
    if (sg.on)
    {
        long e = elapsed, since = current_tick - sg.when;
        if (since > SEEK_GUARD) sg.on = false;
        else if (sg.to > sg.from ? (e >= sg.from - 1500 && e < sg.to - 400)
                                 : e > sg.to + since * (1000 / HZ) + 1500)
            return;
    }
    audio_pcmbuf_position_callback(elapsed, offset, key);
}

/* ---- waking the screen: draw first, then light up ---- */
/* The button that wakes the screen isn't passed on, so a screen only noticed
 * up to two seconds later that it was lit, and showed the time from when it
 * went dark until then. Now the screen is told, and the light waits (a
 * quarter of a second at most) until it has drawn itself again. */
void backlight_update_state(void);
void asher_wake(void)                  /* in the backlight's thread */
{
    if (aui_depth > 0 && !is_backlight_on(true))
    {
        drew = false;
        waking = true;
        button_queue_post(BUTTON_NONE, 0);
        for (int i = 0; i < HZ / 4 && !drew; i++) sleep(1);
    }
    backlight_update_state();
    waking = false;
}
bool asher_lit(bool ignore_always_off) /* is_backlight_on for our screens */
{
    return waking || is_backlight_on(ignore_always_off);
}

/* ---- volume: 100% is the volume limit, whatever it's set to ---- */
int asher_volume_pct(void)
{
    int mn = sound_min(SOUND_VOLUME), mx = MIN(sound_max(SOUND_VOLUME), global_settings.volume_limit);
    if (mx <= mn) return 0;
    int p = (global_status.volume - mn) * 100 / (mx - mn);
    return p < 0 ? 0 : p > 100 ? 100 : p;
}

/* ---- Settings > Sound > Sound Mode ---- */
static const char *const pref_name[3] = { "Auto", "Wired", "Bluetooth" };
static int pref_get(void) { return st.pref >= PREF_HAND ? PREF_AUTO : st.pref; }
static int pref_pick(void *p)
{
    st.pref = (int)(intptr_t)p;
    if (!set_mode(wanted())) save();
    popup();
    return 0;
}
ASHER_CHOICE(sm0, "Auto (by the headphone plug)", pref_pick, PREF_AUTO, pref_get, PREF_AUTO);
ASHER_CHOICE(sm1, "Always Wired", pref_pick, PREF_WIRED, pref_get, PREF_WIRED);
ASHER_CHOICE(sm2, "Always Bluetooth", pref_pick, PREF_BT, pref_get, PREF_BT);
MAKE_MENU(mode_menu, "Sound Mode", NULL, Icon_NOICON, &sm0, &sm1, &sm2);

static int mode_open(void)
{
    int sel = pref_get();
    int r = do_menu(&mode_menu, &sel, NULL, false);
    return r == MENU_ATTACHED_USB ? r : 0;
}
static char *mode_text(int sel, void *data, char *buf, size_t n)
{
    (void)sel; (void)data;
    if (st.pref == PREF_AUTO)
        snprintf(buf, n, "Mode: Auto (%s)", pref_name[st.mode == MODE_BT ? 2 : 1]);
    else
        snprintf(buf, n, "Mode: %s", pref_name[st.mode == MODE_BT ? 2 : 1]);
    return buf;
}
MENUITEM_FUNCTION_DYNTEXT(mode_item, MENU_FUNC_CHECK_RETVAL, mode_open, mode_text, NULL,
                          NULL, NULL, Icon_NOICON);

/* Settings > Sound's items: ours first, then the ones it had (apply.py puts
 * their addresses in) */
const void *asher_sound_items[8] = { &mode_item };

/* ---- hold Menu > Listening (the add-on's menu): the other mode, by hand ----
 * For a dock, which the iPod can't tell from Bluetooth. On Auto it lasts until
 * headphones go in or out; Always Wired / Always Bluetooth just swap. */
static int listen_get(void) { return st.mode; }          /* 0 Bluetooth, 1 wired */
static void listen_swap(void)
{
    int m = !st.mode;
    if (st.pref == PREF_WIRED || st.pref == PREF_BT) st.pref = m == MODE_BT ? PREF_BT : PREF_WIRED;
    else st.pref = PREF_HAND + m * 2 + !!headphones_inserted();
    set_mode(m);
}
/* always at 0x5d00 (patch.ld), where the add-on looks for it */
__attribute__((section(".fixed"), used)) const struct { unsigned magic; int (*get)(void); void (*swap)(void); }
    asher_listen = { 0x314e534c /* LSN1 */, listen_get, listen_swap };
