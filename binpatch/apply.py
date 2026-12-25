#!/usr/bin/env python3
"""Make Asher OS 2.11.0 (iPod Video) from the 2.9.13 rockbox.ipod.
usage: apply.py <2.9.13 rockbox.ipod> <patch.bin> <patch.elf> <out rockbox.ipod>"""
import struct, sys, subprocess, hashlib
src, pbin, pelf, out = sys.argv[1:5]
d = bytearray(open(src, 'rb').read())
assert hashlib.md5(d).hexdigest() == '4c982d73cffbd742c476ad34d924fa66', 'not the 2.9.13 iPod Video firmware'
b = memoryview(d)[8:]
syms = {}
for l in subprocess.run(['arm-elf-eabi-nm', pelf], capture_output=True, text=True).stdout.split('\n'):
    p = l.split()
    if len(p) == 3: syms[p[2]] = int(p[0], 16)
patch = open(pbin, 'rb').read()
BASE, END = 0x3360, 0x5d44
assert len(patch) <= END - BASE
b[BASE:BASE + len(patch)] = patch
def word(a): return struct.unpack_from('<I', b, a)[0]
def bl(at, to, expect):
    assert word(at) == expect, '%x: %08x' % (at, word(at))
    off = (to - (at + 8)) >> 2
    struct.pack_into('<I', b, at, 0xeb000000 | (off & 0xffffff))
bl(0x3102c, syms['stub_plugged'],   0xe59f60a8)   # ldr r6, =global_settings
bl(0x30c70, syms['stub_unplugged'], 0xe59f3464)   # ldr r3, =global_settings
bl(0xa920,  syms['asher_audio_init'], 0xeb007b6c) # bl asher_prefs_load
bl(0x3b394, syms['stub_home'], 0xebff472b)         # bl asher_home
bl(0x11f4c, syms['asher_tick'], 0xeb005f2d)        # bl asher_batt_save_if_due (aui_update)
# hold skip: asher_media()'s seek case becomes  asher_seek(m, action); return true;
struct.pack_into('<2I', b, 0x250e4, 0xe1a00004, 0xe1a01005)   # mov r0, r4 / mov r1, r5
bl(0x250ec, syms['asher_seek'], word(0x250ec))
struct.pack_into('<I', b, 0x250f0, 0xea000000 | (((0x2505c - 0x250f8) >> 2) & 0xffffff))
# seeks: show the new time at once (asher_media's two calls), drop old reports
bl(0x250d4, syms['asher_ff'], word(0x250d4)); bl(0x251a8, syms['asher_ff'], word(0x251a8))
def b_keep(at, to):                               # same branch (condition, link), new target
    w = word(at); assert (w >> 25) & 7 == 5
    struct.pack_into('<I', b, at, w & 0xff000000 | (((to - (at + 8)) >> 2) & 0xffffff))
b_keep(0x69d58, syms['asher_position']); b_keep(0x6d514, syms['asher_position'])
# waking: draw, then light up
b_keep(0x8c8e8, syms['asher_wake']); b_keep(0x8c978, syms['asher_wake'])
b_keep(0x12e8c, syms['asher_lit'])                # aui_screen_on
b_keep(0x133ec, syms['asher_lit'])                # aui_woke
# aui_volume_pct
struct.pack_into('<I', b, 0x12e38, 0xea000000 | (((syms['asher_volume_pct'] - 0x12e40) >> 2) & 0xffffff))
# Settings > Sound: our "Mode" item, then the seven it had
items = syms['asher_sound_items']
flags, sub = struct.unpack_from('<2I', b, 0xc0574)
assert flags == 0x7010
b[items + 4:items + 32] = bytes(b[sub:sub + 28])
struct.pack_into('<2I', b, 0xc0574, 0x8010, items)
# the add-on: loaded before the theme is put on, into 512 KB taken off the
# front of the music buffer (core_allocator_init's "audiobuffer")
bl(0xa8d4, syms['stub_ext'], word(0xa8d4))
assert word(0x1e8980) == 0x8648d3
struct.pack_into('<I', b, 0x1e8980, 0x8e48d3)
n = 0
for old, new in ((b'Asher OS 2.9.13\0', b'Asher OS 2.11.0\0'), (b'Version 2.9.13\0', b'Version 2.11.0\0')):
    assert len(new) <= len(old), 'version name too long: it would run into the next text'
    i = bytes(b).find(old); assert i > 0; b[i:i + len(new)] = new; n += 1
csum = (5 + sum(b)) & 0xffffffff
struct.pack_into('>I', d, 0, csum)
open(out, 'wb').write(d)
print('wrote', out)
