#!/usr/bin/env python3
"""Runs the patch's real ARM code (inside the finished firmware) in an emulator
and checks what it does. usage: test_patch.py out/rockbox.ipod patch.elf"""
import struct, subprocess, sys
from unicorn import *
from unicorn.arm_const import *
fw = open(sys.argv[1], 'rb').read()[8:]
S = {}
for l in subprocess.run(['arm-elf-eabi-nm', sys.argv[2]], capture_output=True, text=True).stdout.split('\n'):
    p = l.split()
    if len(p) == 3: S[p[2]] = int(p[0], 16)
files, calls = {}, []
class M:
    def __init__(s, hp):
        u = s.u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        u.mem_map(0, 0x2000000); u.mem_map(0x10000000, 0x2000000); u.mem_map(0x40000000, 0x20000)
        u.mem_write(0, fw); s.hp = hp; s.status = 1; s.id3 = 0x1800000; s.playing = True
        u.mem_write(s.id3, b'/x\0'); s.w(s.id3 + 0x160, 180000); s.w(s.id3 + 0x164, 60000)
        s.fd = None
        
        for n in ('asher_prefs_load asher_toast_hold atoi headphones_inserted rbfs_close rbfs_open rbfs_read rbfs_write setvol memcpy '
                  'sound_settings_apply backlight_on settings_save do_menu asher_batt_save_if_due asher_home audio_current_track audio_status '
                  'audio_pre_ff_rewind snprintf').split() + [k for k in S if k.startswith('dsp_')]:
            u.hook_add(UC_HOOK_CODE, s.stub, n, S[n], S[n])
        u.hook_add(UC_HOOK_MEM_INVALID, s.bad)
    def bad(s, u, t, a, sz, v, d): print('BAD MEM %x pc %x' % (a, u.reg_read(UC_ARM_REG_PC))); return False
    def w(s, a, v): s.u.mem_write(a, struct.pack('<i', v))
    def r(s, a): return struct.unpack('<i', s.u.mem_read(a, 4))[0]
    def cs(s, a): return bytes(s.u.mem_read(a, 64)).split(b'\0')[0].decode('latin1')
    def stub(s, u, a, sz, n):
        g = lambda i: u.reg_read([UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3][i])
        ret = 0
        if n == 'headphones_inserted': ret = int(s.hp)
        elif n == 'rbfs_open':
            p = s.cs(g(0)); s.fd = p
            if g(1) & 3: files[p] = b''; ret = 3
            else: ret = 3 if p in files else -1
        elif n == 'rbfs_read':
            d = files[s.fd][:g(2)]; u.mem_write(g(1), d); ret = len(d)
        elif n == 'rbfs_write': files[s.fd] += bytes(u.mem_read(g(1), g(2))); ret = g(2)
        elif n == 'memcpy': u.mem_write(g(0), bytes(u.mem_read(g(1), g(2)))); ret = g(0)
        elif n == 'atoi':
            t = s.cs(g(0)); i = 1 if t[:1] == '-' else 0
            while i < len(t) and t[i].isdigit(): i += 1
            ret = int(t[:i])
        elif n == 'asher_toast_hold': calls.append(('toast', s.cs(g(0)), g(1)))
        elif n == 'audio_current_track': ret = s.id3
        elif n == 'audio_status': ret = s.status
        elif n == 'snprintf':
            f = s.cs(g(2)); a = [g(3)] + [s.r(u.reg_read(UC_ARM_REG_SP) + 4 * i) & 0xffffffff for i in range(4)]
            a = [s.cs(x) if c == 's' else x for x, c in zip(a, [f[i + 1] for i in range(len(f)) if f[i] == '%'])]
            o = (f % tuple(a)).encode('latin1'); u.mem_write(g(0), o[:g(1) - 1] + b'\0'); ret = len(o)
        else: calls.append((n,))
        u.reg_write(UC_ARM_REG_R0, ret & 0xffffffff); u.reg_write(UC_ARM_REG_PC, u.reg_read(UC_ARM_REG_LR))
    def call(s, a, *args):
        for r, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), args): s.u.reg_write(r, v & 0xffffffff)
        s.u.reg_write(UC_ARM_REG_SP, 0x1f00000); s.u.reg_write(UC_ARM_REG_LR, 0x1ffff00)
        saved = [0x11111111 * i for i in range(4, 12)]
        regs = [UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11]
        for r, v in zip(regs, saved): s.u.reg_write(r, v & 0xffffffff)
        s.u.emu_start(a, 0x1ffff00, count=3000000)
        assert s.u.reg_read(UC_ARM_REG_PC) == 0x1ffff00, hex(s.u.reg_read(UC_ARM_REG_PC))
        if a == S['stub_plugged']:             # this one hands back r6
            assert s.u.reg_read(UC_ARM_REG_R6) == S['global_settings']; regs.pop(2); saved.pop(2)
        assert [s.u.reg_read(r) for r in regs] == [v & 0xffffffff for v in saved], 'registers not kept'
        assert s.u.reg_read(UC_ARM_REG_SP) == 0x1f00000
        return s.u.reg_read(UC_ARM_REG_R0)
GS, VOL, LIM = S['global_settings'], S['global_status'], 0x7e2238
def setting(m, name):
    n = m.u.mem_read(0x1f80000, 4) and None
    base = m.call(S['get_settings_list'], 0x1f80000); cnt = m.r(0x1f80000)
    for size in (24, 28, 32, 36, 40, 44):
        for i in range(cnt):
            e = struct.unpack('<%dI' % (size // 4), m.u.mem_read(base + i * size, size))
            if any(0xb0000 < x < 0x1c0000 and m.cs(x) == name for x in e[2:]): 
                if S['global_settings'] <= e[1] < S['global_settings'] + 0x900: return e[1]
def text(m, item_fn): 
    m.call(S['mode_text'], 0, 0, 0x1f90000, 64); return m.cs(0x1f90000)
ADDR = {}
# ---- 1. upgrade from 2.9.14, headphones out
files['/.rockbox/asher/audio.txt'] = b'w=-8\nb=-12\nl=-3\n'
m = M(False)
for k in ('bass', 'treble', 'eq enabled', 'balance'):
    ADDR[k] = setting(m, k)
print('setting addresses', {k: v and hex(v) for k, v in ADDR.items()})
B = ADDR['balance']; m.w(VOL, -16); m.w(LIM, -8); m.w(B, 0)
m.call(S['asher_audio_init'])
print('BT start: vol', m.r(VOL), 'limit', m.r(LIM), '|', text(m, 0), '| settings per mode', m.r(S['st'] + 4))
assert (m.r(VOL), m.r(LIM)) == (-12, -8)
# popup only once home is up
calls.clear(); m.w(S['aui_depth'], 1); m.call(S['asher_tick']); assert not any(c[0] == 'toast' for c in calls)
m.call(S['asher_home_opening']); m.call(S['asher_tick']); m.call(S['asher_tick'])
assert [c for c in calls if c[0] == 'toast'] == [('toast', 'Bluetooth Mode', 200)], calls
# ---- 2. change BT sound, plug in, change wired, pull out: each keeps its own
m.w(B, 25); m.w(VOL, -14); m.w(ADDR['eq enabled'], 1); calls.clear()
m.hp = True; m.call(S['stub_plugged'])
assert m.u.reg_read(UC_ARM_REG_R4) == 0x44444444
print('wired: vol', m.r(VOL), 'limit', m.r(LIM), 'balance', m.r(B), calls[-1])
assert (m.r(VOL), m.r(LIM), m.r(B)) == (-8, -3, 0) and calls[-1][1] == 'Wired Mode'
assert ('dsp_set_eq_coefs',) in calls and calls.count(('dsp_set_eq_coefs',)) == 10
m.w(B, -10); m.w(VOL, -5)
calls.clear(); m.call(S['stub_plugged']); assert not calls         # wiggle: nothing
m.hp = False; m.call(S['stub_unplugged'])
assert (m.r(VOL), m.r(LIM), m.r(B), m.r(ADDR['eq enabled']) & 255) == (-14, -8, 25, 1)
m.hp = True; m.call(S['stub_plugged']); assert (m.r(VOL), m.r(LIM), m.r(B)) == (-5, -3, -10)
# ---- 3. toggle
calls.clear(); m.call(S['pref_pick'], 2); print(text(m, 0), calls[-1]); assert m.r(B) == 25
m.hp = False; m.call(S['stub_unplugged']); m.hp = True; m.call(S['stub_plugged']); assert m.r(B) == 25   # stays BT
m.call(S['pref_pick'], 1); assert m.r(B) == -10; print(text(m, 0))
m.call(S['pref_pick'], 0); print(text(m, 0))
# ---- 4. restart: was wired, tweaked, comes up with headphones out
m.w(B, -33); live = bytes(m.u.mem_read(GS, 0x7ec)), m.r(VOL)
m2 = M(False); m2.u.mem_write(GS, live[0]); m2.w(VOL, live[1]); m2.call(S['asher_audio_init'])
assert m2.r(B) == 25 and m2.r(VOL) == -14
m2.hp = True; m2.call(S['stub_plugged']); assert m2.r(B) == -33
m2.call(S['asher_audio_init']); assert m2.r(B) == -33              # theme change: no reset
# ---- 5. seeking, through the firmware's own asher_media()
A = 0x1f70000; SEEKBACK, SEEKFWD, STOP = 0x14, 0x15, 0x16
def hold(act, secs, every):
    m2.u.mem_write(A, b'\0' * 20); t = 5000; log = []
    for k in range(int(secs * 100 / every)):
        m2.w(S['current_tick'], t); m2.call(0x24fe8, A, act)
        log.append(m2.r(A + 4)); t += every
    return log
for every in (5, 12, 40):
    L = hold(SEEKFWD, 6, every); n = 100 // every
    print('every %d ticks, position each second:' % every, [round((x - 60000) / 1000, 1) for x in L[n - 1::n]])
L = hold(SEEKFWD, 5, 5); d = [(b - a) / 50 for a, b in zip(L, L[1:])]
print('speed (song s per s): start %.1f, top %.1f' % (d[0], max(d))); assert max(d) <= 25.01 and d == sorted(d)
L = hold(SEEKBACK, 12, 5); assert L[-1] == 0 and min(L) == 0
L = hold(SEEKFWD, 12, 5); assert L[-1] == 180000
assert m2.r(S['asher_stuck_since']) == 0
# ---- 6. the Sound menu
f, sub, d = struct.unpack('<3I', m2.u.mem_read(0xc0574, 12)); it = struct.unpack('<8I', m2.u.mem_read(sub, 32))
assert f == 0x8010 and it[0] == S['mode_item'] and it[1:] == (0xc07d4, 0xc07c8, 0xc05f4, 0xc05dc, 0xc05c4, 0xc058c, 0xc05a8)
print('ALL OK')
