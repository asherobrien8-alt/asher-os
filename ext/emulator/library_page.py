import sys
from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
tag=sys.argv[1]; cfg=sys.argv[2]
TT=ROOT+'/.rockbox/asher/theme2.txt'; ST=ROOT+'/.rockbox/asher/state.txt'
lay,x,wp=cfg.split(','); old=open(ST).read(); had=open(TT).read() if os.path.exists(TT) else None
open(TT,'w').write(x); open(ST,'w').write('%s:%s:%s'%(lay,wp,wp)); p=boot(maxframes=100000); open(ST,'w').write(old)
if had is None: os.remove(TT)
else: open(TT,'w').write(had)
song(p); art(p); p.names=[]
st=0x1f0e000; p.u.mem_write(st,b'\0'*256); p.hook(S['tagcache_get_stat'],lambda *a:st)
def s(n=0,step=0,delayed=0): p.u.mem_write(st+81,b'\1\1\0\0'+bytes([delayed])); p.wt(st+92,step); p.wt(st+108,n)
use=[0]; mus=[1]; stop=[0]
p.hook(S['tagcache_is_usable'],lambda *a:use[0]); p.hook(S['audio_status'],lambda *a:mus[0]); p.hook(S['tagcache_rebuild'],lambda *a:1)
def st0(*a): stop[0]+=1; mus[0]=0; return 0
p.hook(S['audio_stop'],st0)
s(1234); script(p,[0.6,tag+'_a',14,0.6,tag+'_m',31,0.5,tag+'_b'],0x1cef8,())
s(2401,4); script(p,[0.5,tag+'_c'],0x1cef8,())
s(2401,0,1); script(p,[0.5,tag+'_d',OK,0.5,tag+'_e'],0x1cef8,()); print('music stopped by center:',stop[0])
