Runs the real iPod Video firmware in an ARM emulator (Python + unicorn) and
saves what it draws, so a change can be looked at before it goes on an iPod.
`pod.py` is the machine, `run.py` presses buttons and takes pictures,
`compare.py` checks a new version against the last one screen by screen.
It needs a copy of an iPod's `.rockbox` folder in `disk/` (not included).
The paths at the top of the scripts are from the computer this was made on.
