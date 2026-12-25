"""The ESP32's button messages, byte by byte, through the real serial and accessory code to the music."""
import sys, subprocess
from run import *
sy={p[2]:int(p[0],16) for p in (l.split() for l in subprocess.run(['arm-elf-eabi-nm','/home/claude/asher-os/ext/obj/ext.elf'],capture_output=True,text=True).stdout.splitlines()) if len(p)==3}
def frame(*d):
    b=[len(d),*d]; return bytes([0xff,0x55,*b,-sum(b)&0xff])
def key(b): return frame(2,0,b,0,0,0,0xA5)
if __name__=='__main__':
    p=boot(maxframes=100000); song(p); p.playing=True
    ev=[]; q=[]; post=[]
    for n in ('audio_pause','audio_resume','audio_next','audio_prev','audio_pre_ff_rewind','audio_ff_rewind'): p.hook(S[n],lambda *a,n=n:ev.append(n) or 0)
    p.hook(S['audio_skip'],lambda o,*a:ev.append('skip %+d'%(o-(o>>31<<32))) or 0)
    p.hook(S['button_queue_post'],lambda i,*a:post.append(i) or 0)
    def wait(qq,e,*a):
        if not q: p.halt(); return 0
        p.wt(e,q.pop(0)); return 0
    p.hook(S['queue_wait'],wait)
    p.hook(S['create_thread'],lambda *a:5)
    ids=[]; p.hook(S['queue_post'],lambda qq,i,d,*a:(ids.append((qq,i)),0)[1])
    p.call(S['iap_setup'],0)
    def send(b):
        for x in b: p.call(S['iap_getc'],x)
        q.extend(i for _,i in ids if _==ids[-1][0]) if ids else None; ids.clear()
        p.call(S['iap_thread'])
    send(b'\xff'); print('started')
    btn=lambda:p.r(S['iap_remotebtn'])
    p.hook(0x1324,lambda *a:0); p.hook(S['asher_ui_input'],lambda a,*b:a) if 'asher_ui_input' in S else None
    def screen(): return p.call(sy['x_get_action'],0,1)
    def press(b): ev.clear(); post.clear(); send(key(b)); send(key(b)); send(key(0)); screen(); return list(ev)
    p.wt(p.id3+0,p.r(p.id3)); r={}
    for n,b in (('play',1),('next',8),('back',16),('nothing',0)): r[n]=press(b); print(n,r[n],'wakes',['%x'%x for x in post],'menu button %x'%btn())
    # three quick presses before the screen looks: none lost, and in order
    ev.clear(); [send(key(b)) for b in (8,0,8,0,16,0)]; screen(); print('quick',ev)
    # an ordinary remote still works the ordinary way
    ev.clear(); send(frame(2,0,8)); print('ordinary remote: button %x'%btn(),ev); assert btn() and not ev; [p.call(S['remote_control_rx']) for _ in range(3)]; send(frame(2,0,0)); assert not btn()
    # damage on the wire
    ev.clear(); k=key(8); send(k[:5]+b'\x00'+k[6:]); screen(); p.t(10); print('damaged',ev); assert not ev
    assert r['play'] and r['next'] and r['back'] and not r['nothing']
    print('REMOTE OK')
