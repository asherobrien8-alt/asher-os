/* hold Menu on Now Playing: Shuffle, Repeat, Queue and (2.10.9) Listening:
 * wired or Bluetooth sound, picked by hand. For a dock, which the iPod can't
 * tell from Bluetooth. The firmware's part of it is in binpatch/bt_audio.c. */
#include "ext.h"
#include "ext_int.h"
#include "action.h"

struct listen { unsigned magic; int (*get)(void); void (*swap)(void); };
#define LISTEN ((const struct listen *)0x5d00)
#define HAS_LISTEN (LISTEN->magic == 0x314e534c)
#define RH 36

static void draw(int row, int rows, int shuf, int rep)
{
    static const char *const names[] = { "Shuffle", "Repeat", "Queue", "Listening" };
    static const char *const shufs[] = { "< Off >", "< Songs >", "< Playlists >" };
    static const char *const reps[] = { "< Off >", "< All >", "< One >" };
    unsigned fg, sub;
    int h = 34 + rows * RH + 28, y = (LCD_HEIGHT - h) / 2 + 6;

    sm_snap_draw();
    sm_card(30, y, 260, h, &fg, &sub);
    sm_sel(y + 34 + row * RH);
    aui_present();
    sm_title(y, "PLAYBACK");
    for (int r = 0; r < rows; r++)
    {
        int yy = y + 42 + r * RH;
        unsigned c = r == row ? q_seltext() : fg;
        const char *v = r == 0 ? shufs[shuf] : r == 1 ? reps[rep] : r == 2 ? ">" : LISTEN->get() ? "< Wired >" : "< Bluetooth >";
        if (r == 3 && aui_text_w(AF_MED, names[r]) + aui_text_w(AF_MED, v) > 210)     /* wide letters: no arrows */
            v = LISTEN->get() ? "Wired" : "Bluetooth";
        aui_text(AF_MED, 50, yy, c, names[r], 100, 0);
        aui_text(AF_MED, 270, yy, c, v, 130, 2);
    }
    aui_text(AF_SMALLR, 160, y + h - 18, sub, "centre changes  -  menu closes", 240, 1);
    aui_update();
}

int x_shuffle_menu(void)                   /* 1: open the queue */
{
    static const int modes[3] = { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE };
    int row = 0, rows = HAS_LISTEN ? 4 : 3, shuf = asher_shufmode, shuf0 = shuf, queue = 0;
    int rep = global_settings.repeat_mode == REPEAT_ALL ? 1 : global_settings.repeat_mode == REPEAT_ONE ? 2 : 0, rep0 = rep;
    bool redraw = true, open = true;

    aui_init();
    viewportmanager_theme_enable(SCREEN_MAIN, false, NULL);
    sm_snap_take();
    while (open)
    {
        if (aui_woke() || redraw) draw(row, rows, shuf, rep);
        redraw = true;
        int a = get_action(CONTEXT_STD, HZ);
        switch (a)
        {
            case ACTION_STD_NEXT: case ACTION_STD_NEXTREPEAT: row = (row + 1) % rows; break;
            case ACTION_STD_PREV: case ACTION_STD_PREVREPEAT: row = (row + rows - 1) % rows; break;
            case ACTION_STD_OK:
                if (row == 0) shuf = (shuf + 1) % 3;
                else if (row == 1) rep = (rep + 1) % 3;
                else if (row == 2) { queue = 1; open = false; }
                else LISTEN->swap();
                break;
            case ACTION_STD_MENU: case ACTION_STD_QUICKSCREEN: case ACTION_STD_CANCEL: open = false; break;
            case ACTION_NONE: redraw = false; break;
            default: if (default_event_handler(a) == SYS_USB_CONNECTED) open = false;
        }
    }
    if (rep != rep0)
    {
        global_settings.repeat_mode = modes[rep];
        if (audio_status() & AUDIO_STATUS_PLAY) audio_flush_and_reload_tracks();
        settings_save();
    }
    sm_snap_free();
    viewportmanager_theme_undo(SCREEN_MAIN, true);
    if (shuf != shuf0)
    {
        if (shuf == 2) asher_shuffle_playlists(); else asher_shuffle_set(shuf == 1);
        asher_shufmode = shuf;
        asher_prefs_save();
    }
    return queue;
}
