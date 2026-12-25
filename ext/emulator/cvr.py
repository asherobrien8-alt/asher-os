"""A song that wasn't in memory: sound first, then its cover."""
src=open('wt.py').read(); exec(src[:src.index("p=mk(); p.q=[(12,7)]; r=go(p); print('no skip'")])
OF=(0xa9c,0xaa0)
def mk2(jpg=True,folder=False):
    p=mk(); p.log=[]; p.info=[70,71,-1,-1,-1,-1,-1,-1,0]; ID3=0x1f30000
    p.u.mem_write(ID3,b'\0'*0xb00); p.u.mem_write(ID3,b'/Music/a.mp3\0'); 
    if jpg: p.u.mem_write(ID3+OF[0],b'\1'); p.u.mem_write(ID3+OF[1],b'\3')
    def tl(o,i,*a): p.u.mem_write(i,struct.pack('<9i',*p.info)); return 1
    p.hook(S['track_list_user_current'],tl); p.hook(S['bufgetid3'],lambda h,*a:ID3 if h==71 else 0)
    def bo(f,o,ty,d,*a): p.log.append(('open',ty,hex(p.r(d+4)-ID3 if p.r(d+4) else 0))); p.t(40) if hasattr(p,'t') else 0; return 90+len(p.log)
    p.hook(S['bufopen'],bo); p.hook(S['find_albumart'],lambda *a:(p.log.append('find'),int(folder))[1])
    p.hook(S['load_album_art_from_path'],lambda pa,d,c,i,*a:(p.log.append(('folder',i)),60+i)[1])
    def sync(i,*a): p.info=list(struct.unpack('<9i',p.u.mem_read(i,36))); p.log.append(('sync',p.info[3:7])); return 1
    p.hook(S['track_info_sync'],sync); p.hook(S['send_track_event'],lambda e,*a:p.log.append(('event',hex(e))) or 0)
    p.u.mem_write(S['albumart_slots'],struct.pack('<hhihhihhihhi',112,112,1,240,240,0,60,60,1,0,0,0))
    p.wt(S['global_settings']+1484,1); p.u.ctl_flush_tb(); return p
sg=lambda x:x-(1<<32) if x>>31 else x
def skip(p): p.call(S['audio_skip'],1); p.wt(SO,0); p.ev=[]
D=0x1f0c000
for kw in ({},{'jpg':False,'folder':True},{'jpg':False}):
    p=mk2(**kw); r=p.call(sy['x_open_cover'],0x1f30000,0,6,D); assert p.log[0][0]=='open'; p.log.clear()   # no skip: as ever
    skip(p); assert sg(p.call(sy['x_open_cover'],0x1f30000,0,6,D))==-6 and p.call(sy['x_find_cover'],0x1f30000,D,260,D)==0 and not p.log
    p.info[3:7]=[-6,-1,-6,-1]
    p.q=[(10,0)]; r=go(p); assert r[0]==10 and not p.log                 # the sound isn't open yet
    p.info[8]=99; p.call(sy['x_codec_go']); p.q=[(10,0)]; go(p); assert not p.log     # something else to do first
    p.call(sy['x_play_start']); go(p); print(kw,p.log); assert p.log[-1]==('event','0x203')
    n=len(p.log); go(p); assert len(p.log)==n                            # once
p=mk2(); skip(p); p.call(sy['x_open_cover'],0x1f30000,0,6,D); p.info[8]=99; p.info[3:7]=[-6,-1,-6,-1]; p.call(sy['x_codec_go'])
p.info[0]=80; go(p); assert not p.log; p.info[0]=70; p.tick+=0; r=go(p); assert p.log; print('back to it later: cover made, waited',r[1])
print('COVER OK')
