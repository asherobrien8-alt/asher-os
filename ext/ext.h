/* Asher OS add-on (ext.bin): things inside the 2.9.13 firmware that it uses.
 * Addresses come from syms.ld. */
#ifndef EXT_H
#define EXT_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include "string-extra.h"
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "action.h"
#include "audio.h"
#include "button.h"
#include "backlight.h"
#include "menu.h"
#include "misc.h"
#include "settings.h"
#include "powermgmt.h"
#include "power.h"
#include "usb.h"
#include "splash.h"
#include "timefuncs.h"
#include "metadata.h"
#include "lcd.h"
#include "font.h"
#include "asher/asher_ui.h"
#include "asher/asher_check.h"

/* aui_list as it is in 2.9.13 (the source tree has an older one) */
struct lst {
    const char *title;
    int count, sel, top;
    bool two_line, chevrons, letter_jump;
    void (*get)(struct lst *, int, char *, size_t, char *, size_t);
    int (*select)(struct lst *, int);
    void *data;
    int (*style)(struct lst *, int);
    bool music;
    int (*hold)(struct lst *, int);
    int (*art)(struct lst *, int, char *, size_t);
    void *slider;
};
struct song { int idx, title, artist, crc, album, aart; unsigned short trk; unsigned char dup, x; };
struct art_row { int name, start, count; };

extern int asher_layout, asher_shufmode, home_vars[], pool_[], xfonts[];
extern int *by_artist_p, *by_title_p;
extern const char *font_names[], *anim_names[], *theme_files[], *theme_names[];
extern fb_data lcd_fb[];                    /* what's on the screen right now */
extern int aui_fonts[];                    /* the font each AF_ slot has now */
extern char pop_text[], pop_line[4][64];   /* the pop-up that's up */
extern int pop_n, pop_w, pop_h, pop_x, pop_y;
extern volatile int skip_offset;            /* skips the player hasn't done yet */
extern int aa_slot;
extern volatile bool live_ok;              /* long names may slide on this screen */
extern bool sleep_on, wake_flag;
extern long quiet_until;
extern unsigned list_chevron, list_tick;
extern struct menu_item_ex eq_menu_item, theme_menu_item, settings_item;
extern const struct menu_item_ex *eq_menu_sub[], *theme_menu_sub[], *settings_sub[];
struct eqp { const char *name; int precut; struct { int type, cutoff, q, gain; } b[10]; };
extern struct eqp eqps[];

void sm_card(int x, int y, int w, int h, unsigned *fg, unsigned *sub);
void sm_sel(int y);
void sm_title(int y, const char *s);
void sm_snap_take(void);
void sm_snap_draw(void);
void sm_snap_free(void);
unsigned q_seltext(void);
void asher_shuffle_set(bool on);
void asher_shuffle_playlists(void);
void asher_prefs_save(void);
void audio_boost_codec(int fill);          /* pcmbuf.c: 0 = decoding goes before everything */
bool track_list_user_current(int offset, int *info);
int  codec_load(int hid, int spec);
void audio_queue_post(long id, intptr_t data);
struct albumart_slot { short w, h; int used; };          /* playback.c */
extern struct albumart_slot albumart_slots[4];
extern struct mp3entry static_id3_entries[];             /* the first is the song playing */
struct mp3entry *bufgetid3(int hid);
int  load_album_art_from_path(char *path, void *data, bool is_current, int slot);
bool track_info_sync(const int *info);
void send_track_event(unsigned id, unsigned flags, struct mp3entry *id3);
int  aui_font(int which);
void pcmbuf_update_volume(void);
int  _battery_voltage(void);
extern unsigned short percent_to_volt_discharge[11];
bool halt_decoding_track(bool stop);
void audio_begin_track_change(int type, int stat);
bool ata_disk_is_active(void);
int  playback_current_aa_hid(int slot);
bool tagcache_fill_tags(struct mp3entry *id3, const char *file);
int  lib_ready_orig(void);
int  list_run(struct lst *l);
void songs_get(struct lst *, int, char *, size_t, char *, size_t);
int  songs_select(struct lst *, int);
int  songs_style(struct lst *, int);
int  songs_hold(struct lst *, int);
int  songs_art(struct lst *, int, char *, size_t);
int  play_entries(int *order, int count, int start, int shuffle, int cont);
void asher_prefs_save(void);
int  pick_theme(int);
extern int by_button;                     /* start-up: click instead of turning the wheel */
void asher_boot_logo(void);
int  aui_volume_pct(void);
bool check_deleted_file_refs_(bool all);
void tagcache_build_(void);
void alert_tick_(void);
void lib_free(void);
void asher_music_mode(void);
bool asher_toast(const char *text, int ticks, bool rockbox_screen);
bool asher_toast_hold(const char *text, int ticks, bool may_wait);
unsigned piezo_hz(unsigned hz);
void piezo_play_for_tick(unsigned short inv_freq, unsigned char form, unsigned int dur);
bool asher_media(void *m, int action);
void button_queue_post(long id, intptr_t data);
void put_rect(int x, int y, int w, int h);
void corner_mark(int x, int y, unsigned c);          /* the sleep timer sign */
long next_second(void);
void stats_orig(void *media);
int  bar_play_state(void);
void volume_size(int v, unsigned long long *kb, unsigned long long *free_kb);
const char *asher_shuffle_word(void);
int  asher_moon_phase(int year, int month, int day, int hour, int minute);
void *memcpy_(void *, const void *, size_t);
void font_disable_all(void);
void commit_idcache(void);
struct mp3entry *np_track(void);
long np_elapsed(struct mp3entry *);
#endif
