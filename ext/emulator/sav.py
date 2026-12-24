"""Saving the place in the playlist: put off during a skip, never lost."""
exec(open('snd.py').read().split("SK=S[")[0]); SK=S['audio_skip']
p=mk(); L=[]; p.disk=0
p.hook(S['playlist_update_resume_info'],lambda i,*a:L.append(p.cs(i) if i else 'STOP')); p.hook(S['ata_disk_is_active'],lambda *a:p.disk); p.hook(S['mixer_get_frequency'],lambda *a:44100)
p.hook(S['audio_begin_track_change'],lambda *a:p.call_in if 0 else 0); p.hook(S['usb_exclusive_storage'],lambda *a:0); p.u.ctl_flush_tb()
id3=p.ids['/Music/B.mp3']; f=lambda n,*a:p.call(sy[n],*a)
f('x_resume_info',id3); print('song ends by itself: saved',L); L.clear()
p.call(SK,1); f('x_skip_halt',1); f('x_resume_info',id3); f('x_resume_info',id3); print('during a skip      : saved',L,'| needs',f('x_enough'),'of 44100'); f('x_begin_change',1,0)
p.t(100); p.disk=1; f('skip_save'); print('1 s later          :',L); p.t(150); p.disk=0; f('skip_save'); print('card asleep        :',L)
for i in range(60): p.step(); p.t(5)
p.disk=1; f('skip_save'); f('skip_save'); print('card awake         :',L); L.clear()
p.call(SK,1); f('x_skip_halt',1); f('x_resume_info',id3); f('x_begin_change',1,0); f('x_resume_info',id3); print('stop / switch off  :',L); L.clear()
p.call(SK,1); f('x_skip_halt',1); f('x_resume_info',0); f('x_resume_info',id3); print('end of the playlist:',L); p.t(300); print('later needs',f('x_enough'))
