#!/bin/sh

# Builds everything and the SD card image (tools/make_sdcard.sh, from
# sdcard/card_files.txt), then starts the emulator with that card.
# Another -m <image> on the command line is used instead.

GFXENABLED=0

cmake  -B build -S . -DGFXENABLED="$GFXENABLED" && cmake --build build --target clean && cmake --build build && tools/make_sdcard.sh && ./build/emuse -r build/bios.bin -m build/sdcard.img $@
