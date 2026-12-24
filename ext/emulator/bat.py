"""The battery percentage against a pretend 2000 mAh battery: internal resistance, slow settling, 4.2 V ceiling."""
exec(open('chg.py').read().split("def make(")[0]); import random; random.seed(3)
T=[3600,3720,3750,3780,3810,3840,3880,3950,4020,4100,4180]
def ocv(s): s=max(0,min(100,s)); i=min(9,int(s//10)); return T[i]+(T[i+1]-T[i])*(s-i*10)/10
def old(mv,chg): 
    if mv<=T[0]: return 0
    if mv>=T[10]: return 99 if chg else 100
    i=0
    while T[i+1]<mv: i+=1
    r=i*10+int((mv-T[i])*10/(T[i+1]-T[i])); return min(r,99) if chg else r
def make(txt,soc,plug):
    if os.path.exists(F): os.remove(F)
    open(F,'w').write(txt); p=boot(maxframes=1<<30); p.soc=soc; p.plug=plug; p.pol=0.; p.I=0.; p.avg=None
    try: p.u.hook_del(p.hooks[S['battery_level']])
    except KeyError: pass
    cut=lambda: p.u.mem_read(sy['cut'],1)[0]
    def tick():
        fed=p.plug and not cut()
        lim=(4200-ocv(p.soc)-p.pol)/.2                           # mA the 4.2 V ceiling lets in
        p.I=max(0,min(400,lim)) if fed else -90
        if fed and p.I<40: p.I=0
        p.soc=max(0,min(100,p.soc+p.I/2000/36)); p.pol+=((30 if p.I>0 else 0)*max(0,p.I)/400-p.pol)/300
        p.mv=ocv(p.soc)+p.pol+p.I*.2+random.uniform(-6,6)-(12 if random.random()<.1 else 0); p.avg=p.mv if p.avg is None else p.avg+(p.mv-p.avg)/64
    p.tick1=tick; tick()
    p.hook(S['_battery_voltage'],lambda *a:int(p.mv)//6*6); p.hook(S['charging_state'],lambda *a:int(p.I>0)); p.hook(S['power_input_status'],lambda *a:0x22 if p.plug else 0); p.hook(S['usb_exclusive_storage'],lambda *a:0); p.hook(S['charger_inserted'],lambda *a:int(p.plug))
    p.u.ctl_flush_tb(); return p
def go(p,mins,name):
    out=[]; worst=0; jump=0; last=None; oj=0; ol=None; ow=0
    for i in range(int(mins*60)):
        p.t(100); p.tick1(); p.call(sy['x_power_inputs']); v=p.call(S['battery_level']); o=old(p.avg,p.I>0)
        if i>240: worst=max(worst,abs(v-p.soc)); ow=max(ow,abs(o-p.soc))
        if last is not None: jump=max(jump,abs(v-last)); 
        last=v
        if i%(int(mins*60)//6)==0: out.append('%dm real %.0f shows %d (old %d)'%(i//60,p.soc,v,o))
    print('%-22s worst error %.0f, old %.0f; biggest step %d | '%(name,worst,ow,jump)+'; '.join(out)+' | st',p.r(sy['st'])&255)
p=make('80:1',55,False); go(p,10,'on battery'); p.plug=True; go(p,90,'charging, limit 80'); go(p,60,'held'); p.plug=False; go(p,60,'unplugged')
p=make('100:1',60,False); go(p,5,'on battery'); p.plug=True; go(p,260,'charging, no limit'); p.plug=False; go(p,60,'unplugged')
p=make('100:-1',60,True); go(p,200,'no looks possible')
p=make('80:1',30,True); go(p,60,'switched on plugged in')
os.remove(F)
