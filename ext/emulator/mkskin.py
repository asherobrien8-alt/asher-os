"""Status bar pictures for the settings menus, taken from the real drawing code."""
from run import *
from PIL import ImageDraw
import pod
OUT='/home/claude/asher-os/ext/files/'
for n,d in ((1,'asher_v2'),(2,'asher_noct')):
    open(ROOT+'/.rockbox/asher/theme2.txt','w').write(str(n)); p=boot(maxframes=100000); p.bat=-1
    p.call(S['aui_vgrad'],0,0,320,240,0,0); p.call(S['aui_topbar']) if n==2 else None
    im=img(np.frombuffer(bytes(p.u.mem_read(S['aui_fb'],153600)),'<u2').reshape(240,320)); im.save(OUT+'wps/%s/back.bmp'%d)
    if n==1:                                   # the battery: its outline (pink = see-through) and what fills it
        o=Image.new('RGB',(34,13),(255,0,255)); q=ImageDraw.Draw(o)
        q.rounded_rectangle((0,0,30,12),4,fill=(0x0a,0x12,0x07),outline=(0x9f,0xb0,0x94)); q.rectangle((32,4,33,8),fill=(0x9f,0xb0,0x94)); o.save(OUT+'wps/asher_v2/batt.bmp')
        f=Image.new('RGB',(27,9))
        for y in range(9): f.paste(tuple(u+(v-u)*y//8 for u,v in zip((0xc4,0xff,0x4e),(0x6f,0xc0,0x18))),(0,y,27,y+1))
        f.save(OUT+'wps/asher_v2/fill.bmp')
    s=Image.open('/home/claude/v2913/.rockbox/wps/asher_dark/playstate.bmp').convert('RGB'); px=s.load(); col=(0xa8,0xf0,0x2a) if n==1 else (0xff,0x9e,0x5c)
    print(s.size,s.getcolors())
    for y in range(s.height):
        for x in range(s.width):
            if px[x,y]!=(255,0,255): px[x,y]=col
    s.save(OUT+'wps/%s/playstate.bmp'%d)
os.remove(ROOT+'/.rockbox/asher/theme2.txt')
