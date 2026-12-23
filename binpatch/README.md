# binpatch: Asher OS 2.9.14 for the iPod Video

The source for Asher OS 2.9.2 to 2.9.13 was lost, so 2.9.14 is built on top
of the real 2.9.13 firmware instead of from source:

- `bt_audio.c` / `stubs.S`: the new code (Bluetooth and wired sound modes,
  with their own volume, a lower maximum for Bluetooth, and a pop-up when
  the mode changes).
- `patch.ld`: puts the new code where Rockbox's debug menu was (Asher OS
  never opens it).
- `syms_video.ld`: where things are inside 2.9.13, found by matching it
  against a build of this source tree with the same compiler.
- `apply.py`: writes the code in, hooks the headphone plug/unplug events
  and start-up, fixes the checksum.

The source tree itself is being brought back to 2.9.13 piece by piece:
every part that now builds to exactly the same code as 2.9.13 is committed.
