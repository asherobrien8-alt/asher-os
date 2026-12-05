@echo off
cd /d "%~dp0"
py -m pip install --upgrade syncedlyrics faster-whisper mutagen
echo Asking more lyric sites, then listening to songs that still have none (can take hours)...
py -X utf8 more_lyrics.py --whisper
echo Copying to the iPod...
py -X utf8 sync_ipod.py --apply
pause
