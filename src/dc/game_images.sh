#!/bin/bash
# OLD WAY, other order of files than the images tried on the console: use tools/setup/build_cd.sh. Kept for PACK_DIR and EDGE_MB
# current viewer (build/disc/viewer.elf + the files collected by tools/setup/build_disc.sh) -> build/work_disc/ct3cd.iso, then make_cdi.py -> build/disc/ct3cd/ct3cd.cdi
# usage: game_images.sh [PACK_DIR]     PACK_DIR relative to the project, e.g. build/work_disc for the reordered packs.   EDGE_MB=n as in disc_images.sh
P="/mnt/g/Crazy Taxi 3"; W=~/dc/work_disc/gameroot; rm -rf $W; mkdir -p $W; cp ~/dc/disc/root/* $W/ && rm -f $W/1ST_READ.BIN $W/start.txt $W/pad.bin || exit 1
# the .gdi of the whole game is build/disc/gdi (tools/setup/build_gdi.sh, data in track 3); this script only adds the CD-R image
export MOVIES=1
[ -n "$1" ] && { cp "$P/$1"/{ac,lv,sa}.pak $W/ || exit 1; }
bash "$P/src/dc/disc_images.sh" ct3cd "$P/build/disc/viewer.elf" $W "CRAZY TAXI 3 DC"
