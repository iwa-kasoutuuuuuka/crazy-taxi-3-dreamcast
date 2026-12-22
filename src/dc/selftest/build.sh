#!/bin/bash
# self test -> build/disc/selftest/{ct3dc.gdi + tracks, selftest.cdi}   usage: build.sh [CRASHDIGIT] : also build/disc/selftest_cN with /cd/crash.txt (GDI only)
P="/mnt/g/Crazy Taxi 3"; . ~/dc/kos/environ.sh; W=~/dc/work_disc/selftest; mkdir -p $W/src $W/root $W/boot; cd $W/src || exit 1
cp "$P"/src/dc/selftest/{selftest.c,Makefile} "$P"/src/dc/crash.[ch] .; rm -f selftest.elf; make 2>&1 | grep -v "^kos-cc"; [ -s selftest.elf ] || exit 1
cp selftest.elf "$P/build/work_disc/"
cd $W; [ -s root/speed.bin ] || python3 -c "
import struct,random
random.seed(1); body=random.randbytes(2044)
open('root/speed.bin','wb').write(b''.join(struct.pack('<I',i^0x5EC7071D)+body for i in range(20480)))"
rm -f root/crash.txt; bash "$P/src/dc/disc_images.sh" selftest src/selftest.elf root "CT3 SELFTEST" "${1:+gdi}" "$1"
