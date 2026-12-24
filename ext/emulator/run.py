import sys
from pod import *
from pod import _sy
import pod
NEXT,PREV,OK,CANCEL,CONTEXT,MENU=8,6,10,11,12,13
FW=os.environ.get('FW','/tmp/r210.ipod')
def boot(**k):
    p=Pod(FW); hd=open(ROOT+'/.rockbox/asher/library.idx','rb').read(40); p.dbn=struct.unpack('<4s5i4I',hd)[5]
    p.hook(0x185fc, lambda *a: struct.unpack('<4s5i4I',hd)[9])
    for a,v in k.items(): setattr(p,a,v)
    if os.environ.get('REAL'):
        p.u.mem_write(0x3e80000, p.img[0x1c1cc8:])
        for f in (S['lcd_set_viewport'], S['settings_reset'], 0x3e80d54, S['gui_sync_skin_init'], 0x3e80d68, 0x4d9dc, 0x3e801b8): p.call(f, 0)
    p.call(S['asher_theme_apply_saved']); return p
def snap(p,name):
    def f(p): p.grab() if not hasattr(p,'last') else None; img(np.frombuffer(bytes(p.u.mem_read(pod.FB,153600)),'<u2').reshape(240,320)).save('/tmp/v/%s.png'%name); p.names.append(name)
    return f
def script(p,steps,fn='asher_home',args=(0,0)):
    """steps: ints = buttons, floats = wait seconds, strings = screenshot"""
    p.names=[]; p.acts=[]
    for s in steps:
        if isinstance(s,float): p.acts.append(('wait',int(s*100)))
        elif isinstance(s,str): p.acts.append(snap(p,s))
        else: p.acts.append(s)
    r=p.call(S[fn] if isinstance(fn,str) else fn,*args); return r
def sheet(names,out,cols=3,z=1):
    ims=[Image.open('/tmp/v/%s.png'%n) for n in names]; w,h=ims[0].size; r=-(-len(ims)//cols)
    c=Image.new('RGB',(cols*(w+6),r*(h+6)),(90,90,90))
    for i,m in enumerate(ims): c.paste(m,((i%cols)*(w+6),(i//cols)*(h+6)))
    if z!=1: c=c.resize((int(c.width*z),int(c.height*z)))
    c.save(out)

def song(p,title='Paris',artist='$uicideboy$ & Germ',album='I Want to Die in New Orleans',ln=201000,el=83000):
    b=p.id3; a=b+0x800-0; p.u.mem_write(b,b'\0'*0xb00); st=0x1f04000
    def put(off,t):
        nonlocal st
        d=t.encode()+b'\0'; p.u.mem_write(st,d); p.wt(b+off,st); st+=len(d)
    p.u.mem_write(b,b'/Music/$uicideboy$/Paris.mp3\0'); put(0x104,title); put(0x108,artist); put(0x10c,album); put(0x11c,'2018'); put(0x110,'Rap')
    p.wt(b+0x13c,2018); p.wt(b+0x160,ln); p.wt(b+0x164,el); p.wt(b+0x148,320); p.wt(b+0x14c,44100); p.wt(b+0x15c,8000000); p.playing=True
