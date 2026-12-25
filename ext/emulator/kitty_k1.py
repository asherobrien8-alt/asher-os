import sys
from run import *
w=sys.argv[1]; p=boot(maxframes=100000); p.names=[]
if w=='h': 
    song(p); script(p,[0.3,'kh0',NEXT,0.2,'kh1',NEXT,0.2,'kh2',NEXT,0.2,'kh3'])
if w=='i':
    song(p); script(p,[0.3,NEXT,NEXT,0.1,OK,0.6,'ki0'])
if w=='n':
    song(p); script(p,[0.5,'kn0',0.5,'kn1',1.3,'kn2'],'asher_nowplaying')
if w=='m':
    script(p,[0.3,OK,0.6,'km0',NEXT,NEXT,0.3,'km1',OK,1.0,'km2',NEXT,0.3,'km3'])
print(p.names)
