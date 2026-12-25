#!/usr/bin/env bash
# Builds Asher OS 2.11.0 for the iPod Video from the 2.9.13 rockbox.ipod.
#   ./make.sh /path/to/2.9.13/rockbox.ipod out/rockbox.ipod
# Needs: a configured iPod Video build tree in ../build/v55 (for the headers)
# and the ARM compiler (see ../docs/BUILD.md).
set -euo pipefail
cd "$(dirname "$0")"
CF=$(sed "s#/home/claude/asher-os#$(cd .. && pwd)#g" cflags.txt)
# TAYLOR=1: Taylor OS (needs TAYLOR_LOGO, the start-up picture: 320x240 RGB565)
[ -n "${TAYLOR:-}" ] && CF="$CF -DTAYLOR -DEXT_END=0x9348d0"
arm-elf-eabi-gcc $CF -c bt_audio.c -o bt_audio.o
arm-elf-eabi-gcc $CF -c ext_load.c -o ext_load.o
arm-elf-eabi-gcc -mcpu=arm7tdmi -c stubs.S -o stubs.o
arm-elf-eabi-ld -T patch.ld -o patch.elf stubs.o bt_audio.o ext_load.o
arm-elf-eabi-objcopy -O binary patch.elf patch.bin
python3 apply.py "$1" patch.bin patch.elf "$2"
