import sys
from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
p=boot(maxframes=100000); song(p); art(p); p.names=[]
st=0x1f0e000; p.u.mem_write(st,b'\0'*256); p.hook(S['tagcache_get_stat'],lambda *a:st)
def s(n=0,step=0,delayed=0): p.u.mem_write(st+81,b'\1\1\1\0'+bytes([delayed])); p.wt(st+92,step); p.wt(st+108,n)
use=[1]; mus=[1]; th=[1]; ev=[]
p.hook(S['tagcache_is_usable'],lambda *a:use[0]); p.hook(S['audio_status'],lambda *a:mus[0]); p.hook(S['thread_self'],lambda *a:th[0])
p.hook(S['tagcache_update'],lambda *a:ev.append('update') or 1); p.hook(S['tagcache_rebuild'],lambda *a:ev.append('REBUILD') or 1)
p.hook(0x73778,lambda *a:ev.append('checked') or 1); p.hook(S['piezo_play_for_tick'],lambda *a:ev.append('buzz') or 0); p.hook(S['lib_free'],lambda *a:ev.append('lib_free') or 0)
p.hook(0x14f48,lambda *a:0); p.hook(S['rbfs_remove'],lambda *a:ev.append('remove idx') or 0)
def tick(): th[0]=2; p.call(sy['x_alert_tick']); th[0]=1
def shot(n): img(np.frombuffer(bytes(p.u.mem_read(pod.FB,153600)),'<u2').reshape(240,320)).save('/tmp/v/%s.png'%n)
s(0); script(p,[0.3]); tick(); assert not ev,ev
r=p.call(0x1dac0); assert ev==['update'],ev; shot('kc_start')
s(812); p.t(500); script(p,[0.5,'kc_again',MENU],0x1dac0,()); assert ev==['update'],ev            # pressed again: the page, Menu leaves
script(p,[0.3,'kc_home']); tick(); assert ev==['update']                                            # the rest works on
# song lists while it scans: straight through; while saving: the page, then on
real=[]; import types
s(2401,5); p.acts=[('wait',50),snap(p,'kc_save'),lambda q:s(2401,0)]; print('acts ok')
try:
    script(p,[0.6,'kc_save',MENU],sy['x_search'],(0x1f0f000,4)); print('left the saving page with Menu')
except BaseException as e: print('ERR',e); raise
s(2401,0,1); tick(); print(ev); shot('kc_wait'); s(2401)
p.t(600); th[0]=3; p.call(sy['x_update_done'],1); th[0]=1; tick(); shot('kc_done'); print(ev)
n=len(ev); tick(); assert len(ev)==n
p.hook(0x1cef8,lambda *a:1); p.call(sy['lib_fresh']); assert ev[-2:]==['lib_free','remove idx'],ev; p.call(sy['lib_fresh']); assert len(ev)==n+2
use[0]=0; print('BACKGROUND OK')
