/* Rebuild Music Library in the background (2.11.1).
 *
 * It used to hold a waiting screen until it was done. Now the library that's
 * there stays in use while the iPod looks for new, changed and deleted songs,
 * and it buzzes and says so when it's finished. Only while the result is being
 * saved can the song lists not be read: opening one then shows how far it is.
 * With no usable library at all it's still the old way, with its own page. */
#include "ext.h"
#include "ext_int.h"
#include "action.h"
#include "tagcache.h"

static volatile bool job, done, stale;     /* running / to be announced / the song lists must be made again */
static volatile unsigned ui_thread = ~0u, helper = ~0u;
static bool told;                          /* that it waits for the music */

/* the helper thread keeps loading pictures moving while the rest is busy */
bool in_helper(void) { return thread_self() == helper; }
static bool saving(void) { return tagcache_get_stat()->commit_step > 0; }

/* the page with the count, until it's over; false: Menu was pressed */
static bool page(bool only_saving)
{
    bool ok = true;
    aui_begin();
    while (only_saving ? saving() : job)
    {
        x_loading_draw(0, "BUILDING LIBRARY", "", current_tick, false);
        int a = x_build_action(CONTEXT_STD, 3);
        if (a == ACTION_STD_MENU || a == ACTION_STD_CANCEL) { ok = false; break; }
        if (a == ACTION_STD_QUICKSCREEN) asher_music_mode();
        else if (a != ACTION_NONE && default_event_handler(a) == SYS_USB_CONNECTED) { ok = false; break; }
    }
    aui_end();
    return ok;
}

/* Settings > Rebuild Music Library */
int x_rebuild(void)
{
    ui_thread = thread_self();
    if (job) { page(false); return 0; }    /* again while it runs: how far is it */
    told = false;
    if (!tagcache_is_usable()) return ORIG(int (*)(void), t_rebuild)();
    job = true;
    tagcache_update();
    asher_toast("Rebuilding in the background", 3 * HZ, false);
    return 0;
}

/* the library's own thread is through with an update or a rebuild */
static void finished(void) { stale = true; done = true; job = false; }
void x_update_done(bool all) { check_deleted_file_refs_(all); finished(); }
void x_full_build(void) { job = true; tagcache_build_(); finished(); }

/* before a song list opens: made again if the library is new */
void lib_fresh(void)
{
    ui_thread = thread_self();
    if (!stale || saving()) return;
    stale = false;
    lib_free();
    remove("/.rockbox/asher/library.idx");
}
/* reading the library while it's being saved would freeze the screen until
 * that's done (a minute or so): show the page instead */
bool x_search(struct tagcache_search *t, int tag)
{
    if (job && saving() && thread_self() == ui_thread && !page(true)) { memset(t, 0, sizeof(*t)); return false; }
    return ORIG(bool (*)(struct tagcache_search *, int), t_search)(t, tag);
}

/* ten times a second, from the firmware's helper thread (the low battery
 * warning buzzes and pops up from there too) */
void x_alert_tick(void)
{
    helper = thread_self();
    alert_tick_();
    if (done)
    {
        done = false;
        if (usb_exclusive_storage()) return;
        piezo_play_for_tick(piezo_hz(175), 0x80, HZ / 2);        /* the Taptic Engine, or the clicker */
        backlight_on();
        asher_toast_hold("Your music library is ready", 4 * HZ, false);
    }
    if (job && !told && !build_showing() && tagcache_get_stat()->commit_delayed && audio_status())
    {
        told = true;                       /* not enough spare memory next to the music */
        backlight_on();
        asher_toast_hold("Library: stop the music to finish", 4 * HZ, false);
    }
}
