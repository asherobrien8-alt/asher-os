"""The player's thread: getting later songs ready waits for skips and for the new song."""
exec(open('skp.py').read().split("def see(")[0])
def mk(cur_ready=True,nxt=True,sk=True):
    p=make(True); p.q=[]; p.posted=[]; p.got=[]
    def wait(q,ev,*a):
        i,d=p.q.pop(0) if p.q else (0x7fffffff,0); p.wt(ev,i); p.wt(ev+4,d); return 0
    for n in('queue_wait','queue_wait_w_tmo'): p.hook(S[n],wait)
    p.hook(S['queue_empty'],lambda *a:int(not p.q))
    p.hook(S['audio_queue_post'],lambda i,d,*a:(p.q.append((i,d)),p.posted.append(i)) and 0)
    def tl(o,info,*a):
        o=o-(1<<32) if o>>31 else o; p.u.mem_write(info,b'\0'*36); p.wt(info+32,0x55 if (nxt if o==1 else sk) else 0xffffffff); return 1
    p.hook(S['track_list_user_current'],tl)
    for n in('t_playstop','t_playstart','t_halt','t_codecgo'): p.hook(sy[n],lambda *a:0)
    p.bo=[]; p.hook(S['boost_codec_thread'],lambda f,*a:p.bo.append(f)); p.u.ctl_flush_tb(); return p
EV=0x1f0a000
def go(p): t=p.tick; p.call(sy['x_wait'],0x1f0b000,EV); return p.r(EV),p.tick-t
p=mk(); p.q=[(12,7)]; r=go(p); print('no skip',r); assert r==(12,0)
p=mk(); p.call(S['audio_skip'],1); p.ev=[]; p.wt(SO,1); p.q=[(12,7),(4,0)]; r=go(p); print('skip pending, song in memory',r,p.q); assert r==(4,0) and p.q==[(12,7)]
p=mk(nxt=False); p.call(S['audio_skip'],1); p.ev=[]; p.wt(SO,1); p.q=[(12,7),(4,0)]; r=go(p); print('skip pending, that song not ready',r); assert r==(12,0)
p=mk(); p.call(S['audio_skip'],1); p.wt(SO,0); p.q=[(12,7)]; r=go(p); print('codec not started',r); assert r==(12,0)
p=mk(); p.call(S['audio_skip'],1); p.wt(SO,0); p.call(sy['x_codec_go']); p.q=[(12,7)]; r=go(p); print('playing the new song',r,'boost',p.bo); assert r[0]==12 and 100<r[1]<=151 and p.bo==[0]
p=mk(nxt=False); p.call(S['audio_skip'],1); p.wt(SO,0); p.call(sy['x_codec_go']); p.q=[(12,7)]; r=go(p); print('next one not ready',r); assert r==(12,0)
p=mk(); p.call(S['audio_skip'],1); p.wt(SO,0); p.call(sy['x_codec_go']); p.q=[(12,7),(13,1)]; r=go(p); print('other message',r); assert r[0]==13 and p.q==[(12,7)]
p=mk(); p.call(S['audio_skip'],1); p.ev=[]; p.wt(SO,1); p.q=[(12,7)]; r=go(p); print('skip never comes',r); assert r[0]==12 and r[1]<=301
print('WAIT OK')
