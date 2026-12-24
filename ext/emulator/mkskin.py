"""Status bar pictures for the settings menus, taken from the real drawing code."""
from run import *
import pod
OUT='/home/claude/asher-os/ext/files/'
for n,d in ((1,'asher_v2'),(2,'asher_noct')):
    open(ROOT+'/.rockbox/asher/theme2.txt','w').write(str(n)); p=boot(maxframes=100000); p.bat=-1
    p.call(S['aui_vgrad'],0,0,320,240,0,0); p.call(S['aui_topbar'])
    im=img(np.frombuffer(bytes(p.u.mem_read(S['aui_fb'],153600)),'<u2').reshape(240,320)); im.save(OUT+'wps/%s/back.bmp'%d)
    if n==1:
        c=Image.new('RGB',(33,12),im.getpixel((279,14)))
        for i in range(5): c.paste((0x35,0xe6,0xff),(i*7,0,i*7+5,12))
        c.save(OUT+'wps/asher_v2/cells.bmp')
    s=Image.open('/home/claude/v2913/.rockbox/wps/asher_dark/playstate.bmp').convert('RGB'); px=s.load(); col=(0xf6,0xff,0x3c) if n==1 else (0xff,0x9e,0x5c)
    print(s.size,s.getcolors())
    for y in range(s.height):
        for x in range(s.width):
            if px[x,y]!=(255,0,255): px[x,y]=col
    s.save(OUT+'wps/%s/playstate.bmp'%d)
os.remove(ROOT+'/.rockbox/asher/theme2.txt')
