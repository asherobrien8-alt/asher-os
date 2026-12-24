"""Skipping songs against a pretend player that behaves like the real one."""
from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
SO=0x809e78+0x62c
def make(ext=True):
    p=boot(maxframes=1<<30); song(p); p.L=['/Music/A.mp3','/Music/B.mp3','/Music/C.mp3','/Music/D.mp3','/Music/E.mp3']; p.i=1; p.play=1; p.ev=[]; p.ids={}
    base=0x1f30000
    for k,f in enumerate(p.L+['x']):
        a=base+k*0x1000; p.u.mem_write(a,bytes(p.u.mem_read(p.id3,0xb00))); p.u.mem_write(a,f.encode()+b'\0'); p.ids[f]=a
    so=lambda: p.r(SO)
    def cur(*a):
        if so(): x=p.ids[p.L[p.i+so()]]; p.wt(x+0x164,1234); return x           # the preview (with a left-over time)
        x=p.ids[p.L[p.play]]; p.wt(x+0x164,50000 if not p.fresh else 900); return x
    p.fresh=False; p.wt(SO,0)
    def skip(o,*a):
        p.wt(SO,so()+o); t=p.tick
        p.ev=[e for e in p.ev if e[1]!='take']+[(t+6,'take')]; return 0
    def step():
        for e in sorted(p.ev):
            if e[0]<=p.tick:
                p.ev.remove(e)
                if e[1]=='take': p.d=so(); p.wt(SO,0); p.ev.append((p.tick+30,'list',p.d))
                if e[1]=='list': p.i+=e[2]; p.ev.append((p.tick+70,'go'))
                if e[1]=='go': p.play=p.i; p.fresh=True
    p.step=step
    p.hook(S['playlist_check'],lambda o,*a:int(0<=p.i+(o-(1<<32) if o>>31 else o)<len(p.L)))
    def peek(o,b,n,*a):
        p.peeks+=1
        o=o-(1<<32) if o>>31 else o; 
        if not 0<=p.i+o<len(p.L): return 0
        p.u.mem_write(b,p.L[p.i+o].encode()+b'\0'); return b
    p.hook(S['playlist_peek'],peek)
    p.hook(S['audio_next_track'],lambda *a:p.ids[p.L[min(4,p.i+so()+1)]])
    p.hook(S['playback_current_aa_hid'],lambda *a:100+p.i+so())
    def fix(n,f,t):
        p.u.hook_del(p.hooks[S[n]]) if S[n] in p.hooks else None
        p.hook(sy[t] if ext else S[n],f)
    p.hook(S['playlist_get_display_index'],lambda *a:p.i+1); p.hook(S['playlist_amount'],lambda *a:5000)
    p.hook(S['button_queue_empty'],lambda *a:1); p.hook(S['mixer_channel_set_amplitude'],lambda *a:0)
    p.u.hook_del(p.hooks[S['sleep']]) if S['sleep'] in p.hooks else None
    def slp(n,*a): p.t(n); p.step(); return 0
    p.hook(S['sleep'],slp)
    p.peeks=0
    fix('audio_current_track',cur,'t_curtrack'); fix('audio_skip',skip,'t_skip')
    for n in('audio_next','audio_prev'): p.u.hook_del(p.hooks[S[n]])
    p.u.ctl_flush_tb(); return p
def see(p,dirs,label):
    out=[]
    for d,gap in dirs:
        p.fresh=False; p.call(0x24e1c,d)
        for k in range(gap//5):
            n=p.cs(p.call(0x24f0c))[7:8]; c=p.cs(p.call(S['audio_current_track']))[7:8]; v=n+c
            if not out or out[-1][1]!=v: out.append((k*50,v))
            p.t(5); p.step()
    print('%-26s'%label,' '.join('%dms:%s'%o for o in out),'| name look-ups',p.peeks,'| cover',p.call(sy['x_cover'],0) if p.ext else '')
import shutil
E='disk/.rockbox/asher/ext.bin'
for ext in (False,True):
    if not ext: shutil.move(E,'/tmp/e.bin')
    try:
        for dirs,l in (([(1,400)],'next'),([(0,400)],'back'),([(1,20),(1,20),(1,400)],'next x3 quickly'),([(1,60),(1,400)],'next, next mid-switch'),([(1,20),(0,400)],'next then back')):
            p=make(ext); p.ext=ext; see(p,dirs,('new: ' if ext else 'before: ')+l)
    finally:
        if not ext: shutil.move('/tmp/e.bin',E)
