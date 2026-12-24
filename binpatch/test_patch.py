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
IAP = 0; w_ = struct.unpack_from('<I', fw, 0x6d4d8)[0] & 0xffffff; IAP = 0x6d4d8 + 8 + 4 * (w_ - (1 << 24) if w_ >> 23 else w_)
class M:
    def __init__(s, hp):
        u = s.u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        u.mem_map(0, 0x2000000); u.mem_map(0x10000000, 0x2000000); u.mem_map(0x40000000, 0x20000)
        u.mem_write(0, fw); s.hp = hp; s.status = 1; s.id3 = 0x1800000; s.playing = True
        u.mem_write(s.id3, b'/x\0'); s.w(s.id3 + 0x160, 180000); s.w(s.id3 + 0x164, 60000)
        s.fd = None
        
        S['iap_on_track_time_position'] = IAP
        s.lit = True; s.on_sleep = None
        for n in ('asher_prefs_load asher_toast_hold atoi headphones_inserted rbfs_close rbfs_open rbfs_read rbfs_write setvol memcpy '
                  'sound_settings_apply backlight_on settings_save do_menu asher_batt_save_if_due asher_home audio_current_track audio_status '
                  'audio_pre_ff_rewind snprintf audio_ff_rewind backlight_update_state is_backlight_on button_queue_post sleep iap_on_track_time_position').split() + [k for k in S if k.startswith('dsp_')]:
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
        elif n == 'is_backlight_on': ret = int(s.lit)
        elif n == 'audio_ff_rewind': calls.append((n, g(0)))
        elif n == 'backlight_update_state': s.lit = True; calls.append((n,))
        elif n == 'button_queue_post': calls.append((n, g(0)))
        elif n == 'sleep': s.on_sleep and s.on_sleep(); calls.append((n,)); ret = 0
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
# ---- 4b. hold Menu > Listening: by hand until the plug changes
magic, get, swap = struct.unpack('<3I', m2.u.mem_read(0x5d00, 12)); assert magic == 0x314e534c
def boot_again(m, hp):
    live = bytes(m.u.mem_read(GS, 0x7ec)), m.r(VOL); n = M(hp); n.u.mem_write(GS, live[0]); n.w(VOL, live[1]); n.call(S['asher_audio_init']); return n
W, T_ = -33, 25                                                    # wired / Bluetooth balance
m2.hp = False; m2.call(S['stub_unplugged']); assert m2.r(B) == T_
m2.call(swap); assert m2.r(B) == W and m2.call(get) == 1; print('dock, picked by hand:', text(m2, 0))
m2.call(S['stub_unplugged']); assert m2.r(B) == W                  # an event without a change
n = boot_again(m2, False); assert n.r(B) == W                      # kept after a restart
n.call(swap); assert n.r(B) == T_; n.call(swap); assert n.r(B) == W
q = boot_again(n, True); assert q.r(B) == W; q.hp = False; q.call(S['stub_unplugged']); assert q.r(B) == T_   # plugged in while off: Auto again
m2 = boot_again(q, False); m2.call(swap)
m2.hp = True; m2.call(S['stub_plugged']); assert m2.r(B) == W and m2.r(S['st'] + 8) == 0       # Auto again
m2.hp = False; m2.call(S['stub_unplugged']); assert m2.r(B) == T_
m2.hp = True; m2.call(S['stub_plugged']); m2.call(swap); assert m2.r(B) == T_                  # Bluetooth with a plug in
m2.hp = False; m2.call(S['stub_unplugged']); assert m2.r(B) == T_ and m2.r(S['st'] + 8) == 0
m2.call(S['pref_pick'], 1); m2.call(swap); assert m2.r(S['st'] + 8) == 2 and m2.r(B) == T_     # Always Wired -> Always Bluetooth
m2.call(S['pref_pick'], 0); m2.hp = True; m2.call(S['stub_plugged']); assert m2.r(B) == W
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
# ---- 7. the time after a seek: right at once, never back
m3 = M(False); I = m3.id3; T = S['current_tick']
KEY = m3.r(struct.unpack_from('<I', fw, 0x6d4e4)[0] + 0x134); STAT = struct.unpack_from('<I', fw, 0x6d4e8)[0]
m3.id3 = I = STAT; m3.w(I + 0x160, 180000)
def seek(frm, to):
    m3.w(I + 0x164, frm); m3.w(T, 9000); m3.u.mem_write(A, b'\1' + b'\0' * 19); m3.w(A + 4, to); calls.clear()
    m3.call(0x24fe8, A, STOP); assert ('audio_ff_rewind', to) in calls and m3.r(I + 0x164) == to
def report(e, after):
    m3.w(T, 9000 + after); m3.call(S['asher_position'], e, 0, KEY); return m3.r(I + 0x164)
seek(60000, 95000)
assert [report(60100, 5), report(63000, 60), report(94990, 90), report(95500, 140)] == [95000, 95000, 94990, 95500]
seek(60000, 20000); assert [report(60100, 5), report(62000, 60), report(20050, 90), report(21000, 190)] == [20000, 20000, 20050, 21000]
seek(60000, 63000); assert [report(60500, 5), report(62000, 20), report(63100, 50)] == [63000, 63000, 63100]
seek(60000, 178000); assert report(178100, 60) == 178100 and report(200, 300) == 200     # next song starts
seek(60000, 95000); assert report(61000, 700) == 61000                                   # never stuck for good
# the firmware's own callers go through it
for at, want in ((0x69d58, 'asher_position'), (0x6d514, 'asher_position'), (0x250d4, 'asher_ff'), (0x251a8, 'asher_ff'),
                 (0x8c8e8, 'asher_wake'), (0x8c978, 'asher_wake'), (0x12e8c, 'asher_lit'), (0x133ec, 'asher_lit'), (0x12e38, 'asher_volume_pct')):
    w = struct.unpack_from('<I', fw, at)[0]; o = w & 0xffffff; o -= (1 << 24) if o >> 23 else 0
    assert at + 8 + 4 * o == S[want], hex(at)
assert fw[0x69d5b] == 0x1b and fw[0x6d517] == 0xea      # still "blne" and "b"
# ---- 8. waking: the screen draws before the light
AUI_ON = 0x12e84
m3.w(S['aui_depth'], 1); m3.lit = False; calls.clear(); n = [0]
assert m3.call(AUI_ON) == 0
seen = []
def draws():
    n[0] += 1
    if n[0] == 4: m3.u.mem_write(S['drew'], b'\1'); seen.append(m3.u.mem_read(S['waking'], 1)[0])
m3.on_sleep = draws; m3.call(S['asher_wake'])
assert calls[0] == ('button_queue_post', 0) and calls.count(('sleep',)) == 4 and calls[-1] == ('backlight_update_state',) and seen == [1]
assert m3.call(AUI_ON) == 1 and m3.u.mem_read(S['waking'], 1)[0] == 0
m3.lit = False; m3.on_sleep = None; calls.clear(); m3.call(S['asher_wake']); assert calls.count(('sleep',)) == 25   # gives up
calls.clear(); m3.call(S['asher_wake']); assert calls == [('backlight_update_state',)]                              # already lit
m3.lit = False; m3.w(S['aui_depth'], 0); calls.clear(); m3.call(S['asher_wake']); assert calls == [('backlight_update_state',)]
# ---- 9. volume: 100% at the limit
for lim in (6, -3, -8, -30):
    m3.w(LIM, lim); out = []
    for v in (lim, lim + 3, (lim - 90) // 2, -90, -95): m3.w(VOL, v); out.append(m3.call(0x12e38))
    print('limit', lim, 'percent at limit / above / half / lowest:', out); assert out[0] == 100 and out[1] == 100 and 48 <= out[2] <= 51 and out[3] == 0
print('ALL OK')
