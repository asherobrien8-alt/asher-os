import sys
from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
M=[OK,0.7]
T={'np':([1.0],0x20ffc,()),'npart':([1.0],0x20ffc,()),'bright':([0.5],'brightness_screen',(0,)),'wp':([0.5],0xa210,()),'about':([0.5],0x23518,()),
 'srch':(M+[NEXT]*3+[OK,1.0,OK,0.3],'asher_home',(0,0)),'alb':(M+[NEXT]*5+[OK,1.0],'asher_home',(0,0)),'m6':(M+[NEXT]*6+[OK,1.0],'asher_home',(0,0)),
 'art':(M+[NEXT]*4+[OK,1.0,NEXT,0.2],'asher_home',(0,0)),'artp':(M+[NEXT]*4+[OK,1.0,NEXT,NEXT,NEXT,OK,1.0],'asher_home',(0,0)),'pl':(M+[OK,1.0],'asher_home',(0,0)),'quick':([14,0.6],'asher_home',(0,0)),
 'songh':(M+[NEXT]*2+[OK,1.0,NEXT,CONTEXT,0.6],'asher_home',(0,0)),'npm':([0.6,NEXT,0.2],S['asher_shuffle_menu'],()),'npctx':([1.0,CONTEXT,0.8],0x20ffc,()),'npsel':([1.0,OK,0.8],0x20ffc,())}
w=sys.argv[1]; p=boot(maxframes=100000); song(p); p.names=[]
def scr(nm): img(np.frombuffer(bytes(p.u.mem_read(pod.FB,153600)),'<u2').reshape(240,320)).save('/tmp/v/k_%s.png'%nm)
if w in T:
    if w!='np': art(p)
    st,f,a=T[w]; script(p,[0.2]+st+['k_'+w],f,a)
elif w=='usb':
    p.t(16); p.call(S['asher_usbs_draw'],1); scr('usb'); p.call(S['asher_usbs_eject'],1,500); scr('ej'); p.call(S['asher_usbs_eject'],1,1000); scr('safe')
elif w=='pop':
    script(p,[0.3]);
    for i,s in enumerate((b'Added A Child Is Born to MY FAVORITES',b"Couldn't read the file",b"That theme's files aren't on the iPod",b'Charging paused')):
        p.u.mem_write(0x1f10000,s+b'\0'); p.call(S['asher_toast'],0x1f10000,250,0); scr('pop%d'%i); p.t(900); script(p,[0.3])
elif w=='ld':
    script(p,[0.3,OK,0.6]); p.t(300); p.u.mem_write(0x1f10000,b'x\0')
    p.t(70); p.call(S['aui_loading'],0,0x1f10000,0,0,0); scr('ld')
elif w=='boot':
    p.wt(S['asher_boot_mode'],2)
    def g(*a): scr('boot'); p.halt(); return 0
    p.hook(S['button_get_w_tmo'],g); p.call(S['asher_boot_gate'])
print(w,'ok')
