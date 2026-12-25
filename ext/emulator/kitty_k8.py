from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
p=boot(maxframes=100000); song(p,title='A really long song name that will not fit'); art(p); p.names=[]; script(p,[1.0],0x20ffc); b=0x1f0c000
def st(nm,seek=0,step=0,**k):
    p.u.mem_write(b,b'\0'*256); d={5:1,6:p.id3,7:123000,8:201000,21:5}; d.update({int(a[1:]):v for a,v in k.items()})
    for o,v in d.items(): p.wt(b+4*o,v)
    p.u.mem_write(b+180,bytes([seek])); p.wt(b+188,step); p.t(300); p.call(sy['kit_np'],b,1); scr(nm)
def scr(nm): img(np.frombuffer(bytes(p.u.mem_read(pod.FB,153600)),'<u2').reshape(240,320)).save('/tmp/v/k_%s.png'%nm)
p.hook(S['audio_status'],lambda *a:1)
st('a1',_12=1); st('a2',_21=-5); st('a3',_23=1); st('a4',seek=1,step=-1); p.hook(S['charger_inserted'],lambda *a:1); st('a5',seek=1,step=1); st('a6',_5=0,_6=0)
p.t(100); cost(p,'np second',sy['kit_np'],b,1)
p.wt(b+4*7,125000); p.wt(b+20,1); p.wt(b+24,p.id3); p.call(sy['kit_np'],b,1); p.wt(b+4*7,126000); p.t(100); cost(p,'np second',sy['kit_np'],b,1)
