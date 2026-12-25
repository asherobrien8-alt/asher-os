# binpatch: Asher OS 2.11.2 for the iPod Video

The source for Asher OS 2.9.2 to 2.9.13 was lost, so 2.9.14 and later are
built on top of the real 2.9.13 firmware instead of from source.

What it adds:

- Separate sound settings for wired and Bluetooth: volume, volume limit,
  EQ and everything else in Settings > Sound. Each is remembered by itself.
- Settings > Sound > Mode: Auto (goes by the headphone plug), Always Wired
  or Always Bluetooth.
- A pop-up when the mode changes, and once after start-up. It turns the
  screen on so it can be seen.
- Holding fast-forward or rewind moves smoothly: it starts at about 4 seconds
  of song per second and speeds up to at most 25.
- After a seek the time and the time bar go straight to the new place. They
  used to go back to the old one for a moment.
- When the screen wakes, the current screen draws itself before the light
  comes on, so the time is right from the start.
- The volume shows 100% at the volume limit, whatever the limit is.

The iPod can't tell whether a Bluetooth board is switched on or connected.
"Bluetooth" here means that nothing is in the headphone jack.

Files:

- `bt_audio.c` / `stubs.S`: the new code.
- `patch.ld`: puts the new code where Rockbox's debug menu was (Asher OS
  never opens it).
- `syms_video.ld`: where things are inside 2.9.13, found by matching it
  against a build of this source tree with the same compiler.
- `apply.py`: writes the code in, adds the hooks, fixes the checksum.
- `make.sh <2.9.13 rockbox.ipod> <output>`: builds it.
- `test_patch.py <output> patch.elf`: runs the new code in an ARM emulator
  (needs the `unicorn` Python package) and checks what it does.

The source tree itself is being brought back to 2.9.13 piece by piece:
every part that now builds to exactly the same code as 2.9.13 is committed.

2.10.0 also loads an add-on, `../ext`, into 512 KB taken from the front of the
music buffer (`ext_load.c`). New features go there from now on.

## Taylor OS
`TAYLOR=1 TAYLOR_LOGO=logo.raw ./make.sh ...` here and `TAYLOR=1 ./make.sh ...` in `ext/` build Taylor OS 2.0 from the
same code: the Hello Kitty theme (`ext/kitty.c`, first in Settings > Theme), her wallpapers in the list, the wired sound
as the default and 320 KB more memory for the add-on. Her pictures (icons, disc, wallpapers, start-up picture) are not in
this repository. Without `TAYLOR` the build is byte for byte Asher OS.
