#!/usr/bin/env bash
# Builds ext.bin, the Asher OS add-on.   ./make.sh [out/ext.bin]
# Needs the ARM compiler and a configured iPod Video build tree in ../build/v55 (docs/BUILD.md).
set -euo pipefail
cd "$(dirname "$0")"
CF="$(sed "s#/home/claude/asher-os#$(cd .. && pwd)#g" ../binpatch/cflags.txt) -O2 -Wno-unused-parameter -Wno-missing-field-initializers"
M="ext artists loader themes charge popup skip battery mode library remote"
END=0x8e48d0
# TAYLOR=1 builds Taylor OS's: the Hello Kitty theme too, with room for its pictures
[ -n "${TAYLOR:-}" ] && { CF="$CF -DTAYLOR"; M="$M kitty"; END=0x9348d0; }
mkdir -p obj
for f in $M; do arm-elf-eabi-gcc $CF -c $f.c -o obj/$f.o; done
arm-elf-eabi-gcc -mcpu=arm7tdmi ${TAYLOR:+-DTAYLOR} -c stubs.S -o obj/stubs.o
arm-elf-eabi-ld --defsym=END=$END -T ext.ld -o obj/ext.elf $(for f in $M; do echo obj/$f.o; done) obj/stubs.o
arm-elf-eabi-objcopy -O binary -j .ext obj/ext.elf obj/ext.raw
python3 - "${1:-ext.bin}" <<'P'
import struct, subprocess, sys, zlib
s = {p[2]: int(p[0], 16) for p in (l.split() for l in subprocess.run(['arm-elf-eabi-nm', 'obj/ext.elf'], capture_output=True, text=True).stdout.splitlines()) if len(p) == 3}
d = open('obj/ext.raw', 'rb').read()
assert len(d) == s['filesize'], (len(d), s['filesize'])
h = struct.pack('<4s5I', b'AXT1', s['BASE'], len(d), s['memsize'], sum(d) & 0xffffffff, s['ext_main'])
open(sys.argv[1], 'wb').write(h + d)
print('%s: %d bytes, %d in memory' % (sys.argv[1], len(h + d), s['memsize']))
P
