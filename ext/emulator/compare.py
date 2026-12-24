"""Retro on the new version against 2.9.16: every screen must look the same (apart from what was asked for)."""
from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
import run
M=[OK,0.7]
T=[('home',[],'asher_home',(0,0)),('home2',[NEXT],'asher_home',(0,0)),('music',M,'asher_home',(0,0)),('all',M+[NEXT]*2+[OK,1.0,NEXT,NEXT,0.3],'asher_home',(0,0)),
 ('srch',M+[NEXT]*3+[OK,1.0,OK,0.3],'asher_home',(0,0)),('alb',M+[NEXT]*5+[OK,1.0],'asher_home',(0,0)),('m6',M+[NEXT]*6+[OK,1.0],'asher_home',(0,0)),('quick',[14,0.6],'asher_home',(0,0)),
 ('np',[1.0],0x20ffc,()),('stats',[1.0],0xc810,()),('bright',[0.5],'brightness_screen',(0,)),('wp',[0.5],0xa210,()),('about',[0.5],0x23518,())]
for lay in (0,1,2,3,4):
    out=[]
    for nm,st,fn,a in T:
        r=[]
        for fw in ('/tmp/r2916.ipod','/tmp/r210.ipod'):
            run.FW=fw; open(ROOT+'/.rockbox/asher/state.txt','w').write('%d:%s:biker'%(lay,{0:'biker',1:'biker',2:'biker',3:'sunbeach',4:'moonnight'}[lay])); p=boot(maxframes=100000); song(p); art(p)
            try: script(p,[0.2]+st+['cmp'],fn,a); r.append(np.asarray(Image.open('/tmp/v/cmp.png')).astype(int))
            except BaseException as e: r.append(None); print(nm,lay,fw,repr(e)[:60])
        if r[0] is None or r[1] is None: continue
        d=(np.abs(r[0]-r[1]).max(-1)>8); out.append('%s:%d'%(nm,d.sum()))
        if d.sum(): ys,xs=np.where(d); out[-1]+='[%d-%d,%d-%d]'%(xs.min(),xs.max(),ys.min(),ys.max())
    print(lay,' '.join(out))
open(ROOT+'/.rockbox/asher/state.txt','w').write('0:biker:biker')
