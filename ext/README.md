# ext: the Asher OS add-on (from 2.10.0)

`ext.bin` goes in `/.rockbox/asher/`. The firmware (see `../binpatch`) loads it
at start-up. If it's missing, damaged or made for another version, or if << is
held while the iPod starts, the iPod runs without it.

- `artists.c`: songs by "A, B & C" go under each artist; Shuffle Songs and
  Play in Order at the top of an artist's page.
- `loader.c`: loading screens. Main screen icons open with the Stats animation at
  its own speed; anything else shows a small panel over the screen.
- `themes.c`: Retro V2 and Nocturne, the Connected screens, the Theme menu.
- `charge.c`: Settings > Charge Limit, which stops charging at 80 to 95 percent.
- `ext.c`: puts it all in place, plus the "CMF Buds + Rap" EQ preset.
- `files/`: fonts, colours and status bars the two themes need.
- `gen.py` makes `gen.h` (icons); `mksyms.py` makes `syms.ld` (addresses).
- `make.sh` builds `ext.bin`. `emulator/` is for testing.

Fonts: Chakra Petch, Orbitron and Nunito Sans, all under the SIL Open Font License.
