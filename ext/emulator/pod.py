"""Runs the real iPod Video firmware's screens in an ARM emulator and grabs what they draw."""
import ctypes, json, os, struct, sys
from unicorn import *
from unicorn.arm_const import *
import numpy as np
from PIL import Image
RE = '/home/claude/re/'; ROOT = os.environ.get('PODROOT', '/home/claude/emu/disk')
S = {}
for k, v in json.load(open(RE + 'tmap.json')).items():
    if v and '+' not in v: S.setdefault(v, int(k))
for l in open(RE + 'gsyms.txt'):
    p = l.split()
    if len(p) >= 2 and '+' not in p[1]: S[p[1]] = int(p[0], 16)
for l in open('/home/claude/asher-os/binpatch/syms_video.ld'):
    p = l.replace(';', '').split()
    if len(p) == 3 and p[1] == '=': S[p[0]] = int(p[2], 16)
S.update(loading_draw=0x12538, aui_loading=0x12c50, audiobuffer=0x8648d0)
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]
RET = 0x1fffff0
class Stop(Exception): pass
class Pod:
    def __init__(s, fw, verbose=False):
        img = open(fw, 'rb').read()[8:]; s.v = verbose
        s.ram = ctypes.create_string_buffer(0x2000000); s.p = ctypes.addressof(s.ram)
        u = s.u = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        u.mem_map_ptr(0, 0x2000000, UC_PROT_ALL, s.p); u.mem_map_ptr(0x10000000, 0x2000000, UC_PROT_ALL, s.p)
        u.mem_map(0x2000000, 0x2000000); u.mem_map(0x40000000, 0x20000); u.mem_map(0x60000000, 0x10000000); u.mem_map(0x70000000, 0x100000); u.mem_map(0xc0000000, 0x100000); u.mem_map(0xf0000000, 0x100000)
        u.mem_write(0, img[:0x1bf4a4]); u.mem_write(0x40006b04, img[0x1bf4a4:0x1bf4a4 + 0x2824])
        s.img = img; s.tick = 5000; s.shots = []; s.acts = []; s.fds = {}; s.nfd = 3; s.missing = set(); s.log = []; s.count = 0; s.onframe = None; s.hooks = {}
        s.playing = False; s.id3 = 0x1f00000; s.usbmode = False; s.maxframes = 400; s.toasts = []; s.stopat = None; s.bat = 87
        s.wt(S['current_tick'], s.tick)
        st = {n[3:]: getattr(s, n) for n in dir(s) if n.startswith('st_')}
        zero = ('mutex_lock mutex_unlock mutex_init queue_init queue_post queue_send semaphore_init semaphore_wait semaphore_release create_thread thread_self cpu_boost '
                'corelock_init backlight_on button_hold charger_inserted button_clear_queue settings_save asher_batt_save_if_due asher_skiplog_flush '
                'viewportmanager_theme_enable viewportmanager_theme_undo settings_apply settings_apply_skins asher_alert_tick usb_set_hid storage_spindown '
                'set_poweroff_timeout lcd_set_sleep_after_backlight_off backlight_set_fade_out backlight_set_on_button_hold playlist_queued_ahead splashf splash cancel_cpu_boost trigger_cpu_boost '
                'audio_ff_rewind audio_pre_ff_rewind audio_pause audio_resume audio_stop audio_next audio_prev button_get_w_tmo action_wait_for_release default_event_handler add_event '
                'usb_inserted storage_sleep storage_spin tagcache_search_finish peak_meter_enable skin_reset_buffers asher_prefs_save keyclick_click system_sound_play lcd_sleep lcd_awake priority_yield').split()
        if os.environ.get('REAL'): zero += [k for k in S if k.startswith(('dsp_', 'sound_set', 'audiohw', 'pcmbuf_', 'talk_', 'usb_', 'ata_', 'disk_', 'backlight_set', 'button_set', 'lcd_set_flip', 'tagcache_', 'dircache_')) and k not in ('talk_buffer',)]
        for n in zero: st.setdefault(n, lambda *a: 0)
        for n in os.environ.get('REAL','').split(): st.pop(n, None)
        for n, f in st.items():
            a = {'lcd_wait': None}.get(n, S.get(n))
            if a is None: s.missing.add(n); continue
            s.hook(a, f, n)
        u.hook_add(UC_HOOK_MEM_INVALID, s.bad)
        ab = (struct.unpack_from('<I', img, 0x1e8980)[0] & ~3) + 0x20; s.call(S['buflib_init'], S['core_ctx'], ab, 0x1e00000 - ab)
        s.u.mem_write(0x831ac8, b'\xff' * 56)
    def hook(s, a, f, n=None):
        def h(u, pc, sz, _):
            r = f(*[u.reg_read(x) for x in R])
            if r is Ellipsis: return
            u.reg_write(UC_ARM_REG_R0, (r or 0) & 0xffffffff); lr = u.reg_read(UC_ARM_REG_LR)
            u.reg_write(UC_ARM_REG_PC, lr)
        s.hooks[a] = s.u.hook_add(UC_HOOK_CODE, h, None, a, a)
    def bad(s, u, t, a, sz, v, d):
        print('BAD MEM %x' % a, bt(s)); return False
    # memory
    def r(s, a): return struct.unpack('<i', s.u.mem_read(a, 4))[0]
    def wt(s, a, v): s.u.mem_write(a, struct.pack('<I', v & 0xffffffff))
    def cs(s, a, n=300): return bytes(s.u.mem_read(a, n)).split(b'\0')[0].decode('utf8', 'replace') if a else ''
    def sp(s, i): return s.r(s.u.reg_read(UC_ARM_REG_SP) + 4 * i)
    def call(s, a, *args, n=0):
        u = s.u
        for x, v in zip(R, args): u.reg_write(x, v & 0xffffffff)
        sp = 0x40020000 - 0x100; ex = args[4:]
        for i, v in enumerate(ex): s.wt(sp + 4 * i, v)
        u.reg_write(UC_ARM_REG_SP, sp); u.reg_write(UC_ARM_REG_LR, RET)
        try: u.emu_start(a, RET, count=n)
        except UcError as e:
            pc = u.reg_read(UC_ARM_REG_PC); print('CRASH %s pc=%x lr=%x' % (e, pc, u.reg_read(UC_ARM_REG_LR))); raise
        except Stop: return None
        if s.stopat == 'now': s.stopat = None; return None
        return u.reg_read(R[0])
    def halt(s): s.stopat = 'now'; s.u.emu_stop()
    def t(s, n): s.tick += max(0, n); s.wt(S['current_tick'], s.tick)
    # ---- kernel
    def st_sleep(s, n, *a): s.t(n); return 0
    def st_yield(s, *a): s.t(1); return 0
    def st_lcd_update(s, *a):
        s.grab(); return 0
    def st_lcd_update_rect(s, *a): s.grab(); return 0
    def grab(s):
        fb = s.r(S['lcd_fb']) if 'lcd_fb' in S else FB
        im = np.frombuffer(bytes(s.u.mem_read(FB, 320 * 240 * 2)), '<u2').reshape(240, 320); s.last = im.copy(); s.t(2)
        s.shots.append((s.tick, im.copy()))
        if s.onframe: s.onframe(s)
        if len(s.shots) > s.maxframes: s.halt()
    def st_is_backlight_on(s, *a): return 1
    def act(s, tmo):
        if tmo > 0: s.t(min(tmo, 3000))
        else: s.t(1)
        while s.acts:
            a = s.acts[0]
            if callable(a): s.acts.pop(0); a(s); continue
            if isinstance(a, tuple):                     # ('wait', ticks)
                if a[1] > 0: s.acts[0] = ('wait', a[1] - max(1, tmo)); return 0
                s.acts.pop(0); continue
            return s.acts.pop(0)
        if s.acts == [] and s.stop_empty: s.halt()
        return 0
    stop_empty = True
    def st_get_action(s, c, t, *a): return s.act(t if t < 0x80000000 else 1)
    def st_get_custom_action(s, c, t, *a): return s.act(t if t < 0x80000000 else 1)
    def st_get_time(s, *a):
        # Wed Dec 23 2026 3:47 pm
        s.u.mem_write(0x1e80000, struct.pack('<9i', 12, 47, 15, 23, 11, 126, 3, 356, 0)); return 0x1e80000
    def st_battery_level(s, *a): return s.bat
    # ---- files
    def path(s, p): return ROOT + p
    def st_rbfs_open(s, p, fl, *a):
        n = s.cs(p); f = s.path(n)
        try: h = open(f, 'r+b' if fl & 3 and not fl & 0x400 else 'w+b' if fl & 0x200 or fl & 3 else 'rb')
        except OSError as e: s.log.append('open? ' + n); return -1
        s.nfd += 1; s.fds[s.nfd] = h; s.log.append('open ' + n); return s.nfd
    def st_rbfs_read(s, fd, b, n, *a):
        if fd not in s.fds: return -1
        d = s.fds[fd].read(n); s.u.mem_write(b, d); return len(d)
    def st_rbfs_write(s, fd, b, n, *a): s.fds[fd].write(bytes(s.u.mem_read(b, n))); return n
    def st_rbfs_lseek(s, fd, o, w, *a):
        o = o - (1 << 32) if o >> 31 else o; s.fds[fd].seek(o, w); return s.fds[fd].tell()
    def st_rbfs_close(s, fd, *a): (s.fds.pop(fd).close() if fd in s.fds else s.log.append('close? %d %s' % (fd, bt(s)[:5]))); return 0
    def st_rbfs_file_exists(s, p, *a): return int(os.path.isfile(s.path(s.cs(p))))
    def st_rbfs_dir_exists(s, p, *a): return int(os.path.isdir(s.path(s.cs(p))))
    def st_rbfs_creat(s, p, *a): return s.st_rbfs_open(p, 0x203)
    def st_rbfs_ffilesize(s, fd, *a): return os.fstat(s.fds[fd].fileno()).st_size if fd in s.fds else -1
    def st_rbfs_opendir(s, *a): return 0
    def st_rbfs_mkdir(s, *a): return 0
    def st_rbfs_ftruncate(s, *a): return 0
    def st_rbfs_rename(s, a, b, *c):
        try: os.replace(s.path(s.cs(a)), s.path(s.cs(b)))
        except OSError: return -1
        return 0
    def st_panicf(s, f, *a): print('PANIC', s.cs(f), [s.cs(x) if 0x1000 < x < 0x2000000 else x for x in a], bt(s)); s.halt(); raise SystemExit
    def st_rbfs_remove(s, p, *a): return 0
    # ---- music database (the library cache does the rest)
    def st_tagcache_is_usable(s, *a): return 1
    def st_tagcache_search(s, t, tag, *a): s.wt(t + 0x29c, s.dbn); return 1
    dbn = 0
    def st_tagcache_retrieve(s, t, i, tag, b, *a): s.u.mem_write(b, b'/Music/x%d.mp3\0' % i); return 1
    def st_volume_size(s, v, sz, fr, *a):
        s.u.mem_write(sz, struct.pack('<Q', 61050000)); s.u.mem_write(fr, struct.pack('<Q', 29000000)); return 0
    def st_volume_recalc_free(s, *a): return 0
    def st_ata_get_identify(s, *a): return 0x1f08000
    def st_mixer_channel_calculate_peaks(s, c, p, *a): s.u.mem_write(p, struct.pack('<2I', 20000, 18000)); return 0
    # ---- player
    def st_audio_status(s, *a): return 1 if s.playing else 0
    def st_audio_current_track(s, *a): return s.id3 if s.playing else 0
    def st_playlist_amount(s, *a): return 24 if s.playing else 0
    def st_settings_load_config(s, p, *a): s.log.append('cfg ' + s.cs(p)); return 1
    def st_asher_toast_hold(s, p, *a): s.toasts.append(s.cs(p)); return 0
FB = 0x831b10
def img(a):
    a = a.astype('u4'); r = np.stack([((a >> 11) & 31) * 255 // 31, ((a >> 5) & 63) * 255 // 63, (a & 31) * 255 // 31], -1).astype('u1'); return Image.fromarray(r)
import bisect
_sy = sorted((v & 0xfffffff, k) for k, v in S.items()); _sa = [a for a, _ in _sy]
def sym(a):
    i = bisect.bisect_right(_sa, a) - 1; return '%s+%x' % (_sy[i][1], a - _sy[i][0]) if i >= 0 else hex(a)
def bt(p, n=400):
    sp = p.u.reg_read(UC_ARM_REG_SP); out = [sym(p.u.reg_read(UC_ARM_REG_PC)), sym(p.u.reg_read(UC_ARM_REG_LR))]
    for i in range(n):
        try: v = p.r(sp + 4 * i) & 0xffffffff
        except Exception: break
        if 0x1000 < v < 0xbd000 and v % 4 == 0:
            w = struct.unpack('<I', p.u.mem_read(v - 4, 4))[0]
            if (w >> 24) & 0xf == 0xb: out.append(sym(v))
    return out[:14]
