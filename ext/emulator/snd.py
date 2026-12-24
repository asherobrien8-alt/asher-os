"""The sound during a skip: old song out at once, new one at full volume, also when skips overlap or go wrong."""
exec(open('skp.py').read().split("def see(")[0])
def mk(paused=False,xf=0):
    p=make(True); p.ext=True; p.am=[]; p.b=[]; p.hook(S['mixer_channel_set_amplitude'],lambda c,a,*r:p.am.append((p.tick,a))); p.hook(S['cpu_boost'],lambda o,*a:p.b.append((p.tick,o)))
    p.hook(sy['t_playstop'],lambda *a:0); p.hook(sy['t_playstart'],lambda *a:0); p.hook(sy['t_halt'],lambda *a:0); p.hook(sy['t_codecgo'],lambda *a:0)
    p.hook(S['audio_status'],lambda *a:3 if paused else 1); p.u.ctl_flush_tb(); return p
SK=S['audio_skip']
def rel(p,t0): return [(t-t0,round(a/65536,2)) for t,a in p.am],[(t-t0,o) for t,o in p.b]
p=mk(); t=p.tick; p.call(SK,1); p.t(8); p.wt(SO,0); p.call(sy['x_halt'],1); p.t(20); p.call(sy['x_play_stop']); p.t(2); p.call(sy['x_codec_go']); p.t(30); p.call(sy['x_play_start']); p.t(150); p.call(sy['skip_settle']); print('one skip  ',rel(p,t))
p.t(400); L='disk/.rockbox/asher/skiptime.txt'; p.call(sy['skip_log']); print(open(L).read()); os.remove(L)
p=mk(); t=p.tick; p.call(SK,1); p.t(8); p.wt(SO,0); p.t(10); p.call(SK,1); p.call(sy['x_play_stop']); print('overlap   ',rel(p,t),'still quiet',p.u.mem_read(sy['quiet'],1)[0]); p.wt(SO,0); p.call(sy['x_play_stop']); print('  then    ',p.am[-1][1]/65536)
p=mk(); t=p.tick; p.call(SK,1); p.t(310); p.call(sy['skip_settle']); print('never done',rel(p,t))
p=mk(True); p.call(SK,1); print('paused    ',p.am)
