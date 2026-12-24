from run import *
import subprocess
sy={p[2]:int(p[0],16) for p in (l.split() for l in subprocess.run(['arm-none-eabi-nm','/home/claude/asher-os/ext/obj/ext.elf'],capture_output=True,text=True).stdout.splitlines()) if len(p)==3}
def art(p):
    a=Image.open('/tmp/v/art.png').convert('RGB').resize((112,112)); q=np.asarray(a).astype(int); v=((q[...,0]>>3)<<11|(q[...,1]>>2)<<5|q[...,2]>>3).astype('<u2')
    p.u.mem_write(0x1f20000,v.tobytes()); p.u.mem_write(0x1f1ff00,struct.pack('<6I',112,112,0,0,0,0x1f20000))
    p.hook(S['playback_current_aa_hid'],lambda *a:5); p.hook(S['bufgetdata'],lambda h,n,d,*a:(p.wt(d,0x1f1ff00),50000)[1])
from PIL import ImageDraw
im=Image.new('RGB',(112,112)); d=ImageDraw.Draw(im)
for y in range(112): d.line((0,y,112,y),fill=(30+y,40+y//3,140+y//2))
d.ellipse((30,20,82,72),fill=(240,190,120)); im.save('/tmp/v/art.png')
def cost(p,what,f,*a):
    p.u.ctl_flush_tb(); c=[0]; h=p.u.hook_add(UC_HOOK_BLOCK,lambda u,ad,sz,_:c.__setitem__(0,c[0]+sz//4)); p.call(f,*a); p.u.hook_del(h); print('%-28s %8d instr  ~%d ms at 80 MHz'%(what,c[0],c[0]*2.2/80000))
names=[]
for n in (0,1,2):
    open(ROOT+'/.rockbox/asher/theme2.txt','w').write(str(n)); p=boot(maxframes=1000000); song(p); art(p)
    print('theme',n)
    script(p,[0.3,'k%d'%n]); names+=p.names
    cost(p,'usb full',S['asher_usbs_draw'],1); p.t(9); cost(p,'usb moving part',S['asher_usbs_draw'],0)
    if n: cost(p,'home',sy['x_home_draw'],0); cost(p,'stats',sy['x_stats'],0)
    p.wt(sy['list_run']if 0 else 0x1f0a000,0)
    p.u.mem_write(0x1f10000,b'LOADING\0')
    cost(p,'loader frame',sy['panel'],0x1f10000,0) if 'panel' in sy else None
    script(p,[0.1,2.0,'n%d'%n],0x20ffc); names+=p.names
    script(p,[0.5,'st%d'%n],0xc810); names+=p.names
sheet(names,'/tmp/v/art_s.png'); os.remove(ROOT+'/.rockbox/asher/theme2.txt')
