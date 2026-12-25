/* Asher OS add-on: /.rockbox/asher/ext.bin
 *
 * Loaded into memory when the iPod starts, on top of the 2.9.16 firmware.
 * ext_main() checks that every place it wants to change holds exactly what
 * it expects, and only then puts its own code in. If the file is missing or
 * doesn't fit the firmware, the iPod simply runs as before.
 *
 *  - artists.c    one profile per artist, shuffle on an artist's page
 *  - loader.c     loading screens
 *  - themes.c     Mirage and Nocturne, the Connected screens, theme menu
 *  - popup.c      system pop-ups, each theme with its own lettering
 *  - skip.c       the new song shows at once after a skip, and stays
 *  - battery.c    a battery percentage that isn't fooled by charging
 *  - charge.c     stops charging at a limit
 *  - this file    putting it all in place, EQ presets                     */
#include "ext.h"
#include "ext_int.h"

/* ---- putting code in place ---- */
struct hook { unsigned at, expect; int kind; void *fn; unsigned *tramp; };
enum { H_ENTRY, H_BL, H_WORD };

static unsigned b_to(unsigned at, unsigned to, unsigned op)
{ return op | (((to - (at + 8)) >> 2) & 0xffffff); }

unsigned t_theme[4], t_text[4], t_textw[4], t_fonth[4], t_round[4], t_vgrad[4], t_bar[4], t_bartext[4],
         t_loading[4], t_ticks[4], t_usbdraw[4], t_usbej[4], t_usbon[4], t_homedraw[4], t_spritec[4], t_present[4], t_maxcur[4], t_bolt[4], t_backdrop[4], t_curtrack[4], t_skip[4], t_halt[4], t_playstop[4], t_playstart[4], t_codecgo[4], t_codecload[4], t_rebuffer[4], t_bootdraw[4], t_smcard[4], t_rebuild[4], t_search[4], t_remote[4], t_getact[4];
void stub_homedraw(void);
void stub_np(void);

static const struct hook hooks[] = {
    { 0x0e5ac, 0xe59f3018, H_ENTRY, x_theme, t_theme },
    { 0x119a8, 0, H_ENTRY, x_text, t_text },
    { 0x10110, 0, H_ENTRY, x_text_w, t_textw },
    { 0x100dc, 0, H_ENTRY, x_font_h, t_fonth },
    { 0x0f040, 0xe92d4ff0, H_ENTRY, x_round, t_round },
    { 0x0f29c, 0xe92d401f, H_ENTRY, x_vgrad, t_vgrad },
    { 0x0fba0, 0, H_ENTRY, x_sprite_c, t_spritec },
    { 0x11928, 0xe92d4013, H_ENTRY, x_present, t_present },
    { 0x11028, 0xe92d4ff0, H_ENTRY, x_topbar, t_bar },
    { 0x120bc, 0xe92d4ff0, H_ENTRY, x_topbar_text, t_bartext },
    { 0x12538, 0xe92d4ff0, H_ENTRY, x_loading_draw, t_loading },
    { 0x1016c, 0xe92d4010, H_ENTRY, x_loading_ticks, t_ticks },
    { 0x1328c, 0xe92d41f3, H_ENTRY, x_intro, NULL },
    { 0x1437c, 0xe92d4010, H_ENTRY, x_usbs_on, t_usbon },
    { 0x1439c, 0xe92d4070, H_ENTRY, x_usbs_draw, t_usbdraw },
    { 0x1442c, 0xe92d4070, H_ENTRY, x_usbs_eject, t_usbej },
    { 0x0da4c, 0xe3530002, H_ENTRY, stub_homedraw, t_homedraw },
    { 0x0d0c8, 0, H_BL, x_home_woke, NULL },
    { 0x0dd20, 0, H_BL, x_home_open, NULL },
    { 0x0c8c4, 0, H_BL, x_stats, NULL },
    { 0x211f8, 0, H_BL, x_np_bg, NULL },
    { 0x15340, 0, H_ENTRY, x_pop_layout, NULL },
    { 0x15908, 0xe92d4ff0, H_ENTRY, x_pop_draw, NULL },
    { 0x6d644, 0xe92d4010, H_ENTRY, x_current_track, t_curtrack },
    { 0x6bf8c, 0, H_ENTRY, x_halt, t_halt },
    { 0x6a2f4, 0xe92d4010, H_ENTRY, x_play_stop, t_playstop },
    { 0x6a294, 0, H_ENTRY, x_play_start, t_playstart },
    { 0x6b278, 0, H_ENTRY, x_codec_go, t_codecgo },
    { 0x6b250, 0, H_ENTRY, x_codec_load, t_codecload },
    { 0x6c9ac, 0xe92d4070, H_ENTRY, x_rebuffer, t_rebuffer },
    { 0x6e190, 0, H_BL, x_find_cover, NULL },
    { 0x6e24c, 0, H_BL, x_find_cover, NULL },
    { 0x6e214, 0, H_BL, x_open_cover, NULL },
    { 0x6e5d4, 0, H_BL, x_wait_tmo, NULL },
    { 0x6e5e4, 0, H_BL, x_wait, NULL },
    { 0x25ff0, 0xe92d4ff0, H_ENTRY, x_shuffle_menu, NULL },
    { 0x6daec, 0, H_BL, x_skip_halt, NULL },
    { 0x6dbb8, 0, H_BL, x_begin_change, NULL },
    { 0x6cc68, 0, H_BL, x_resume_info, NULL },
    { 0x6ba48, 0, H_BL, x_resume_info, NULL },
    { 0x6a60c, 0, H_BL, x_enough, NULL },
    { 0x6e8fc, 0xe92d4070, H_ENTRY, x_skip, t_skip },
    { 0x105d4, 0, H_BL, x_cover, NULL },
    { 0x10a24, 0xe92d47f3, H_ENTRY, x_bolt, t_bolt },
    { 0x9bc38, 0, H_ENTRY, x_backdrop, t_backdrop },
    { 0x8def4, 0, H_ENTRY, x_battery_level, NULL },
    { 0xa1860, 0xe3500063, H_ENTRY, x_maxcurrent, t_maxcur },
    { 0x8e564, 0, H_BL, x_power_inputs, NULL },
    { 0x1da9c, 0, H_BL, x_lib_ready, NULL },
    { 0x1d020, 0, H_BL, x_build_action, NULL },
    { 0x1dac0, 0xe92d4070, H_ENTRY, x_rebuild, t_rebuild },
    { 0x771d8, 0, H_BL, x_full_build, NULL },
    { 0x771f4, 0, H_BL, x_update_done, NULL },
    { 0x75754, 0xe92d41f0, H_ENTRY, x_search, t_search },
    { 0x13114, 0, H_BL, x_alert_tick, NULL },
    { 0x1c7dc, 0, H_BL, x_artist_page, NULL },
    { 0x4aba4, 0xe92d43f7, H_ENTRY, x_remote, t_remote },
    { 0x015f4, 0xe92d41f0, H_ENTRY, x_get_action, t_getact },
#ifdef TAYLOR
    { 0x21158, 0, H_BL, stub_np, NULL },
    { 0x223d8, 0, H_ENTRY, x_boot_draw, t_bootdraw },
    { 0x25344, 0xe92d43f0, H_ENTRY, x_sm_card, t_smcard },
#endif
};
#define NH ((int)(sizeof(hooks) / sizeof(hooks[0])))
#define W(a) (*(volatile unsigned *)(a))

static bool fits(void)
{
    for (int i = 0; i < NH; i++)
    {
        unsigned w = W(hooks[i].at);
        if (hooks[i].expect && w != hooks[i].expect) return false;
        if (hooks[i].kind == H_BL && (w >> 24) != 0xeb) return false;
    }
    return eq_menu_item.flags == 0x13010 && theme_menu_item.flags == 0x5010 && settings_item.flags == 0xe010
        && !strcmp(eqps[2].name, "Cadenza Fix") && list_chevron == 0x6c7290;
}

static void put_in(void)
{
    for (int i = 0; i < NH; i++)
    {
        const struct hook *h = &hooks[i];
        unsigned w = W(h->at);
        if (h->tramp)                     /* a way to still run the original */
        {
            unsigned lit = 0;
            if ((w & 0xffff0000) == 0xe59f0000 || (w & 0x0fff0000) == 0x059f0000)
            {                             /* ldr rX, [pc, #n]: take the value along */
                lit = W(h->at + 8 + (w & 0xfff));
                w = (w & 0xfffff000) | 4;
            }
            h->tramp[0] = w;
            h->tramp[1] = 0xe51ff004;     /* ldr pc, [pc, #-4] */
            h->tramp[2] = h->at + 4;
            h->tramp[3] = lit;
        }
        W(h->at) = b_to(h->at, (unsigned)h->fn, h->kind == H_BL ? 0xeb000000 : 0xea000000);
    }
}

/* ---- EQ ----
 * "CMF Buds + Rap" is made for the CMF Buds 2 Plus over the Bluetooth board.
 * Measured (SoundGuys, B&K 5128) they already push 20-60 Hz by 7 dB, sag
 * around 500-800 Hz where a voice has its body, peak at 2.5-5 kHz and dip at
 * 10 kHz. So: a little more kick, the mud under the vocals out, the voice
 * filled in, the harsh hi-hat region down, air back on top. The sub-bass
 * stays as it is: the buds have plenty. */
#define LS EQ_FILTER_LOW_SHELF
#define PK EQ_FILTER_PEAK
#define HS EQ_FILTER_HIGH_SHELF
static const struct eqp cmf = { "CMF Buds + Rap", 25, {
    {LS,  35, 7,  10}, {PK, 100, 11,  20}, {PK, 230, 12, -20}, {PK, 620,  9,  20},
    {PK,1200, 12,  10}, {PK,2900, 12, -20}, {PK,5000, 25, -25}, {PK,8000, 30, -10},
    {PK,10000, 14, 25}, {HS,12500, 7,  15} } };
static const struct menu_item_ex *eq_items[18];

static void eq_presets(void)
{
    eqps[1] = cmf;
    eqps[2].precut = -1;                  /* Cadenza Fix: gone, and never "current" */
    for (int i = 0, n = 0; i < 19; i++)
        if (i != 2) eq_items[n++] = eq_menu_sub[i];
    eq_menu_item.flags = 0x12010;
    *(const void **)((char *)&eq_menu_item + 4) = eq_items;
}

/* ---- start ---- */
__attribute__((section(".entry"))) int ext_main(void)
{
    if (!fits()) return 0;
    put_in();
    eq_presets();
    for (int i = 0; i < 5; i++)           /* the other loading pictures aren't used any more: */
        if (i != 1) anim_names[i] = "-";  /* a quicker start, and more memory for songs */
    themes_start();
    charge_start();
    commit_idcache();
    return 1;
}
