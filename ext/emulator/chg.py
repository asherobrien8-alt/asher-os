"""The charge limit against a pretend battery."""
from run import *
import subprocess
sy={q[2]:int(q[0],16) for q in (l.split() for l in subprocess.run(['arm-none-eabi-nm','/home/claude/asher-os/ext/obj/ext.elf'],capture_output=True,text=True).stdout.splitlines()) if len(q)==3}
F=ROOT+'/.rockbox/asher/charge.txt'
def make(txt=None):
    if os.path.exists(F): os.remove(F)
    if txt: open(F,'w').write(txt)
    p=boot(maxframes=1<<30); p.soc=70.0; p.plug=True; p.pc=False; p.dead=False; p.fakepull=False
    p.isc=lambda: p.u.mem_read(sy['cut'],1)[0]
    cutreal=lambda: p.isc() and not p.dead
    p.hook(S['charging_state'],lambda *a:int(p.plug and not cutreal() and p.soc<100))
    p.hook(S['power_input_status'],lambda *a:0x22 if p.plug and not(p.isc() and p.fakepull) else 0)
    p.hook(S['usb_exclusive_storage'],lambda *a:int(p.pc))
    p.hook(S['battery_level'],lambda *a:int(max(0,min(99 if p.plug and not cutreal() else 100,p.soc+(8 if p.plug and not cutreal() else 0)))))
    p.hour=lambda h,out=None: run(p,h)
    p.cr=cutreal; return p
def run(p,h):
    ev=[]; last=None
    for i in range(int(h*3600)):
        p.t(100); p.soc+= (-15/3600 if p.cr() or not p.plug else 35/3600) ; p.soc=min(100,p.soc)
        p.call(sy['x_power_inputs']); st=p.r(sy['st'])&0xff
        if st==4 or last==4 and st==0: last=st; continue
        if st!=last: ev.append('%dm %s %.0f%%'%(i//60,['charge','rest','HOLD','try','look'][st],p.soc)); last=st
    return ev
p=make(); print('wall, first time :',run(p,3),'works',p.r(sy['works'])); 
p.plug=False; print('unplugged        :',run(p,0.1),'cut',p.isc()); p.plug=True; print('back in          :',run(p,1))
p.u.mem_write(sy['limit'],struct.pack('<i',95)); 
p=make('95:1'); print('95 on a computer :',(setattr(p,'pc',True),run(p,2))[1])
p=make('100:1'); print('no limit         :',run(p,1.5),round(p.soc))
p=make(); p.pc=True; print('drive in use, untried:',run(p,2),'works',p.r(sy['works']),'cut',p.isc())
p=make(); p.soc=100.; print('full already     :',run(p,3),'works',p.r(sy['works']))
p=make(); a=run(p,0.0006); p.pc=True; print('plugged into computer:',a,run(p,3),'works',p.r(sy['works']))
p=make(); p.soc=100.; p.dead=True; print('full, pin dead   :',run(p,1),'works',p.r(sy['works']))
p=make(); p.soc=100.; run(p,0.01); print('news',[p.call(sy['charge_news'])&255 for _ in range(3)]); p.plug=False; run(p,.01); p.plug=True; run(p,.01); print('again',[p.call(sy['charge_news'])&255 for _ in range(2)])
p=make(); p.dead=True; print('pin does nothing :',run(p,1),'works',p.r(sy['works']),'cut',p.isc())
p=make(); p.fakepull=True; print('looks like a pull:',run(p,1)[:8],'works',p.r(sy['works']),'cut',p.isc())
# the pin itself
p=make('80:1'); w=[]; p.u.hook_add(UC_HOOK_MEM_WRITE,lambda u,t,a,s,v,d:w.append((hex(a),hex(v))) if 0x6000d000<=a<0x6000e000 else None); p.u.ctl_flush_tb()
p.soc=90; run(p,0.01); print('cut  :',w); w.clear(); p.call(S['usb_charging_maxcurrent_change'],500); print('usb asks for 500 while held:',w); w.clear(); p.plug=False; run(p,0.01); print('again:',w)
p.call(sy['charge_save']); print('saved', open(F).read())
os.remove(F)
