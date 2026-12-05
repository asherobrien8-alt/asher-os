@echo off
cd /d "%~dp0"
echo Copying your Library to the iPod (the first time takes a while)...
py -X utf8 sync_ipod.py --apply
pause
