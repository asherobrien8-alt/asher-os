@echo off
cd /d "%~dp0"
py -m pip install --upgrade mutagen
echo Getting lyrics from LRCLIB...
py -X utf8 get_lyrics.py
echo Copying to the iPod...
py -X utf8 sync_ipod.py --apply
pause
