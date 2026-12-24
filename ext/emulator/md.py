from run import *
exec(open('t12.py').read().split("names=[]")[0].split("from run import *")[1])
T=ROOT+'/.rockbox/asher/theme2.txt'; ST=ROOT+'/.rockbox/asher/state.txt'; names=[]
for a,b in ((0,0),(1,0),(2,0),(0,1),(0,2),(0,3),(0,4)):
    open(T,'w').write(str(a)); w={3:'sunbeach',4:'moonnight'}.get(b,'biker'); open(ST,'w').write('%d:%s:biker'%(b,w)); p=boot(maxframes=100000); song(p); art(p)
    script(p,[0.3,NEXT,0.2,NEXT,0.2,NEXT,0.3,'m%d%d'%(a,b)]+([OK,0.3,'m%d%db'%(a,b)] if (a,b) in((0,0),(1,0)) else [])+[MENU],S['asher_shuffle_menu'],())
os.remove(T); open(ST,'w').write('0:biker:biker')
sheet([n for n in ("m00","m00b","m10","m10b","m20","m01","m02","m03","m04")],"/tmp/v/md.png",3)
