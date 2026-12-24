# ext: the Asher OS add-on (from 2.10.0)

`ext.bin` goes in `/.rockbox/asher/`. The firmware (see `../binpatch`) loads it
at start-up. If it's missing, damaged or made for another version, or if << is
held while the iPod starts, the iPod runs without it.

- `artists.c`: songs by "A, B & C" go under each artist; Shuffle Songs and
  Play in Order at the top of an artist's page.
- `loader.c`: loading screens. Nothing for the first third of a second, then a
  small panel. Main screen icons open with the Stats animation.
- `themes.c`: Retro V2 and Nocturne, the Connected screens, the Theme menu.
- `ext.c`: puts it all in place, plus the "CMF Buds + Rap" EQ preset.
- `files/`: fonts, colours and status bars the two themes need.
- `gen.py` makes `gen.h` (icons); `mksyms.py` makes `syms.ld` (addresses).
- `make.sh` builds `ext.bin`. `emulator/` is for testing.

Fonts: Chakra Petch, Orbitron and Nunito Sans, all under the SIL Open Font License.
