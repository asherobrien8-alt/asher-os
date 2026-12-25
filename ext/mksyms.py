#!/usr/bin/env python3
"""syms.ld: where everything is inside the 2.9.13 firmware.  usage: mksyms.py gsyms.txt syms_video.ld"""
import re, sys
S = {}
for l in open(sys.argv[1]):
    p = l.split()
    if len(p) >= 2 and re.match(r'^[A-Za-z_]\w*$', p[1]) and not p[1].startswith('f_'): S.setdefault(p[1], int(p[0], 16))
for l in open(sys.argv[2]):
    p = l.replace(';', '').split()
    if len(p) == 3 and p[1] == '=': S[p[0]] = int(p[2], 16)
S.update(home_vars=0x1c8ea8, pool_=0x3a2570, xfonts=0x1bc39c, by_artist_p=0x3a4568 + 0xd84, by_title_p=0x3a4568 - 0x9c8,
  font_names=0xbd45c, anim_names=0xbd45c + 0x174, theme_files=0xbd0e4, theme_names=0xbd0f8, sleep_on=0x1c8eb0 + 0xd11, wake_flag=0x1c9291, quiet_until=0x1ca128, list_chevron=0x17628, list_tick=0x4f844,
  eq_menu_item=0xbf3c0, theme_menu_item=0xbd10c, settings_item=0xbf828, settings_sub=0x1bc640, eq_menu_sub=0x1bc5b0, theme_menu_sub=0x1bc388, eqps=0xbe6d8,
  lib_ready_orig=0x1cef8, check_deleted_file_refs_=0x73778, tagcache_build_=0x76d00, alert_tick_=0x14f48, list_run=0x17cb8, lcd_fb=0x831b10, live_ok=0x1c9bc5, skip_offset=0x809e78 + 0x62c, aa_slot=0x1bc39c + 0x9c, aui_fonts=0x1bc39c, pop_text=0x36d0ac, pop_line=0x36d178, pop_n=0x36d174, pop_w=0x36d278, pop_h=0x36d27c, pop_x=0x36d280, pop_y=0x36d284, songs_get=0x1849c, songs_select=0x1b484, songs_style=0x194a4, songs_hold=0x1eb7c, songs_art=0x1876c,
  play_entries=0x1af8c, asher_media=0x24fe8, put_rect=0x13640, corner_mark=0xf4c0, next_second=0x252dc, stats_orig=0xae80, memcpy_=0xbb5e0, commit_idcache=0xbb638,
  sm_card=0x25344, sm_sel=0x258a8, sm_title=0x2597c, sm_snap_take=0x25a08, sm_snap_draw=0x25ac4, sm_snap_free=0x25628, audio_boost_codec=0x69b74,
  asher_layout=0x1c8ea0, loading_orig=0x12538, np_track=0x24f0c, np_elapsed=0x25238, aui_albumart_bitmap=0x10568, __aeabi_uidiv=0xb8fe4)
for n in ('memset', 'memcpy', 'strlen'): S.pop(n, None)
S['memcpy'] = 0xbb5e0; S['lcd_bitmap_part'] = S['__lcd_bitmap_part_veneer']
for a, b in (('memset', '__memset_veneer'), ('strlen', '__strlen_veneer')):
    if b in S: S[a] = S[b]
print('/* made by mksyms.py */')
for k, v in sorted(S.items()): print('PROVIDE(%s = 0x%x);' % (k, v))
