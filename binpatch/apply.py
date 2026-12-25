#!/usr/bin/env python3
"""Make Asher OS 2.11.1 (iPod Video) from the 2.9.13 rockbox.ipod.
usage: apply.py <2.9.13 rockbox.ipod> <patch.bin> <patch.elf> <out rockbox.ipod>"""
import os, re, struct, sys, subprocess, hashlib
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
TAYLOR = bool(os.environ.get('TAYLOR'))
struct.pack_into('<I', b, 0x1e8980, 0x9348d3 if TAYLOR else 0x8e48d3)
VER = '2.0.1' if TAYLOR else '2.11.1'
def text(old, new):
    assert len(new) <= len(old), 'version name too long: it would run into the next text'
    i = bytes(b).find(old + b'\0'); assert i > 0, old
    b[i:i + len(old) + 1] = new.ljust(len(old) + 1, b'\0')
text(b'Version 2.9.13', b'Version ' + VER.encode())
text(b'Asher OS 2.9.13', (b'Taylor OS ' if TAYLOR else b'Asher OS ') + VER.encode())
if TAYLOR:                                        # Taylor OS: names, wallpapers, start-up picture
    text(b'Asher OS Version', b'Taylor OS')
    for a, new in ((0x157774, b'Taylor  '), (0xc387c, b'Taylor\0\0')):
        assert bytes(b[a:a + 9]) == b'Asher OS\0'; b[a:a + 8] = new
    LANG = range(0x140000, 0x16a000)              # Rockbox counts its way through these texts: same lengths
    for m in list(re.finditer(rb'(?<=\0)[ -~]*(Asher OS|ASHER OS|Asher\'s)[ -~]*\0', bytes(b[:0x1c0000]))):
        old = m.group()[:-1]
        new = old.replace(b'Asher OS', b'Taylor').replace(b'ASHER OS', b'TAYLOR').replace(b"Asher's", b"Taylor's"[:8] if len(old) > 30 else b'My')
        if len(new) > len(old): new = old.replace(b"Asher's", b'My')
        a = m.start()
        if a in LANG: new = new.ljust(len(old))
        b[a:a + len(old)] = new.ljust(len(old), b'\0'); print('  %x %r -> %r' % (a, old, new))
    # the wallpaper list: hers first, then twelve of the live scenes, then as it was from 20 on
    WPS, rows = 0xbcf94, []
    for i in range(28): rows.append(bytes(b[WPS + 12 * i:WPS + 12 * i + 12]))
    cs = lambda p: bytes(b[p:p + 40]).split(b'\0')[0].decode() if p else ''
    names = {cs(struct.unpack('<I', r[:4])[0]): r for r in rows}
    keep = ['Street (Time of Day)', 'Blossom Lane', 'Moonlit Castle', 'Christmas Toy Shop', 'Snowy Cottage', 'Snowy Cafe', 'Rainy Cabin', 'City Sunset', 'Frozen Creek', 'Dusk Street', 'Night Train', 'Pumpkin Witch']
    gone = [r for r in rows[:20] if cs(struct.unpack('<I', r[:4])[0]) not in keep]
    assert len(gone) == 8
    free, new = [], []                            # the texts of the ones that go make room for the new names
    for p in sorted(p for r in gone for p in struct.unpack('<2I', r[:8])):
        q = p + len(cs(p)) + 1
        if free and free[-1][1] == p: free[-1][1] = q
        else: free.append([p, q])
    def room(v):
        for g in free:
            if g[1] - g[0] > len(v):
                p = g[0]; b[p:p + len(v) + 1] = v.encode() + b'\0'; g[0] += len(v) + 1
                return p
        raise SystemExit('no room for ' + v)
    for k in range(8): new.append(struct.pack('<3I', room('Kitty %d' % (k + 1)), room('kwall%d' % (k + 1)), 0x1700))
    for i, r in enumerate(new + [names[n] for n in keep] + rows[20:]): b[WPS + 12 * i:WPS + 12 * i + 12] = r
    logo = open(os.environ['TAYLOR_LOGO'], 'rb').read(); assert len(logo) == 153600
    assert struct.unpack_from('<6I', b, 0x1c1cc8 + 0x1244) == (320, 240, 1, 0, 0, 0x3e8125c)
    b[0x1c1cc8 + 0x125c:0x1c1cc8 + 0x125c + 153600] = logo
csum = (5 + sum(b)) & 0xffffffff
struct.pack_into('>I', d, 0, csum)
open(out, 'wb').write(d)
print('wrote', out)
