"""Status bar pictures for the settings menus, taken from the real drawing code."""
from run import *
from PIL import ImageDraw
import pod
def load(p):
    b=open(p,'rb').read(); mw,h,asc,dep=struct.unpack('<HHHH',b[4:12]); fc,dc,n,nb,no,nw=struct.unpack('<6I',b[12:36]); big=nb>=0xffdb; a=36+nb; a=(a+3)&~3 if big else (a+1)&~1; z=4 if big else 2
    return h,fc,b[36:36+nb],struct.unpack('<%d%s'%(no,'I' if big else 'H'),b[a:a+no*z]),b[a+no*z:a+no*z+nw]
def height(p): return load(p)[0]
def width(p,t): f=load(p); return sum(f[4][ord(c)-f[1]] for c in t)
def text(p,t,x,y,im,col):
    h,fc,bits,off,wd=load(p)
    for c in t:
        i=ord(c)-fc; w=wd[i]
        for k in range(w*h):
            v=bits[off[i]+k//2]; a=(15-(v>>4 if k&1 else v&15))/15; X,Y=x+k%w,y+k//w
            if 0<=X<im.width and 0<=Y<im.height and a: im.putpixel((X,Y),tuple(int(u*(1-a)+v*a) for u,v in zip(im.getpixel((X,Y)),col)))
        x+=w
OUT='/home/claude/asher-os/ext/files/'
for n,d in ((1,'asher_v2'),(2,'asher_noct')):
    open(ROOT+'/.rockbox/asher/theme2.txt','w').write(str(n)); p=boot(maxframes=100000); p.bat=-1
    p.call(S['aui_vgrad'],0,0,320,240,0,0); None
    im=img(np.frombuffer(bytes(p.u.mem_read(S['aui_fb'],153600)),'<u2').reshape(240,320)); im.save(OUT+'wps/%s/back.bmp'%d)
    # the battery: a pill with the number in it, one picture for every percent (pink = see-through; the first is "unknown")
    full,empty,ink,fnt=((255,255,255),(0x8d,0x92,0xa2),(13,14,20),'14-Figtree-SemiBold') if n==1 else ((255,242,230),(0x9c,0x7f,0x6e),(0x24,0x11,0x0a),'13-Archivo-Bold')
    B=Image.new('RGB',(32,15*102),(255,0,255)); q=ImageDraw.Draw(B)
    for k in range(102):
        b=max(0,k-1); y=k*15; c=(255,0xc1,0x4d) if b<=20 else full; f=29 if b>=98 else max(2,b*29//100)
        one=Image.new('RGB',(29,15),empty); one.paste(c,(0,0,f,15)); mk=Image.new('L',(29,15)); ImageDraw.Draw(mk).rounded_rectangle((0,0,28,14),5,fill=255); 
        if k: w=width(OUT+'fonts/%s.fnt'%fnt,str(b)); text(OUT+'fonts/%s.fnt'%fnt,str(b),(30-w)//2,(16-height(OUT+'fonts/%s.fnt'%fnt))//2 if n==1 else 2,one,ink)
        B.paste(one,(0,y),mk.point(lambda v:255 if v>127 else 0)); q.rectangle((30,y+5,31,y+9),fill=c if b>=98 else empty)
    B.save(OUT+'wps/%s/batt.bmp'%d)
    s=Image.open('/home/claude/v2913/.rockbox/wps/asher_dark/playstate.bmp').convert('RGB'); px=s.load(); col=(0xf5,0xf6,0xfb) if n==1 else (0xff,0x9e,0x5c)
    print(s.size,s.getcolors())
    for y in range(s.height):
        for x in range(s.width):
            if px[x,y]!=(255,0,255): px[x,y]=col
    s.save(OUT+'wps/%s/playstate.bmp'%d)
os.remove(ROOT+'/.rockbox/asher/theme2.txt')
