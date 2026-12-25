import sys
from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
TT=ROOT+'/.rockbox/asher/theme2.txt'
w=sys.argv[1]; M=[OK,0.7]
def scr(p,nm): img(np.frombuffer(bytes(p.u.mem_read(pod.FB,153600)),'<u2').reshape(240,320)).save('/tmp/v/k_%s.png'%nm)
p=boot(maxframes=100000); song(p); art(p); p.names=[]
if w=='slide': script(p,M+[NEXT]*2+[OK,1.0,NEXT,3.0,'k_sl0',1.5,'k_sl1'])
if w=='queue': script(p,[1.0,'k_q0'],0x20ffc)
if w=='npm': script(p,[0.6,NEXT,NEXT,NEXT,0.2,'k_npm'],S['asher_shuffle_menu'])
if w=='eq': p.wt(0x1f09000,1); script(p,[0.5,'k_eq'],S['do_menu'],(0xbf3c0,0x1f09000,0,0))
if w=='thm': p.wt(0x1f09000,1); script(p,[0.5,'k_thm'],S['do_menu'],(0xbd10c,0x1f09000,0,0))
if w=='set': p.wt(0x1f09000,1); script(p,[0.5,'k_set'],S['do_menu'],(0xbf828,0x1f09000,0,0))
if w=='bt': p.wt(S['asher_boot_mode'],2); p.hook(S['button_get_w_tmo'],lambda *a:(scr(p,'boot'),p.halt(),0)[2]); p.call(S['asher_boot_gate'])
if w=='usb': p.t(16); p.call(S['asher_usbs_draw'],1); scr(p,'usb')
print(w,'ok')
