from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
from PIL import ImageDraw, ImageFont
rows=[]
for n,t in ((1,'RETRO V2'),(2,'NOCTURNE')):
    names=[]
    def fresh():
        open(ROOT+'/.rockbox/asher/theme2.txt','w').write(str(n)); p=boot(maxframes=100000); song(p); art(p); return p
    p=fresh(); script(p,[0.3,'P%dh'%n]); names+=p.names
    p=fresh(); script(p,[0.2,OK,0.7]+[NEXT]*4+[OK,1.0]+[NEXT]*5+[OK,0.6,'P%da'%n]); names+=p.names
    p=fresh(); script(p,[2.0,'P%dn'%n],0x20ffc,()); names+=p.names
    p=fresh(); script(p,[0.5,'P%ds'%n],0xc810,()); names+=p.names
    p=fresh(); p.call(S['asher_usbs_draw'],1); p.t(33); p.call(S['asher_usbs_draw'],0); img(p.last).save('/tmp/v/P%du.png'%n); names.append('P%du'%n)
    rows.append((t,names))
open(ROOT+'/.rockbox/asher/theme2.txt','w').write('0'); p=boot(maxframes=100000); song(p); art(p); names=[]
script(p,[0.2,OK,0.12,'Pi',0.6]+[NEXT]*4+[OK,1.0]+[NEXT]*5+[OK,0.6,'Pa',0.1]); names+=['Pi','Pa']
p.u.mem_write(0x1f10000,b'LOADING MUSIC\0')
for i in range(24): p.t(4); p.call(S['aui_loading'],0,0x1f10000,0,p.tick,0)
img(np.frombuffer(bytes(p.u.mem_read(pod.FB,153600)),'<u2').reshape(240,320)).save('/tmp/v/Pl.png'); names.append('Pl')
p.call(S['asher_usbs_draw'],1); p.t(33); p.call(S['asher_usbs_draw'],0); img(p.last).save('/tmp/v/Pu.png'); names.append('Pu')
for i in range(0,1001,100): p.call(S['asher_usbs_eject'],i==0,i)
img(p.last).save('/tmp/v/Pe.png'); names.append('Pe')
rows.insert(0,('RETRO (your current theme): opening an icon, artist page, loading, connected, ejected',names)); os.remove(ROOT+'/.rockbox/asher/theme2.txt')
f=ImageFont.truetype('/tmp/f/ChakraPetch-Bold.ttf',26); W=5*330+10; c=Image.new('RGB',(W,3*290+10),(24,24,28)); d=ImageDraw.Draw(c)
for r,(t,ns) in enumerate(rows):
    d.text((12,8+r*290),t,font=f,fill=(255,255,255))
    for i,nm in enumerate(ns): c.paste(Image.open('/tmp/v/%s.png'%nm),(10+i*330,44+r*290))
c.save('/mnt/user-data/outputs/v210/AsherOS_2.10.0_preview.png')
