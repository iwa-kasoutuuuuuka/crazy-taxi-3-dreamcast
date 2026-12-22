#!/bin/bash
# WSL. build_cdi.sh DIR OUT.iso   DIR from "make_boot.py files" -> data track of a MIL-CD (LBA 11702, scrambled program); then tools/dc/make_cdi.py on Windows
H=~/dc/host; export LD_LIBRARY_PATH="$(dirname "$(find $H -name 'libisofs.so*' | head -1)")"; S=$(find ~/dc/kos/utils/scramble -name scramble -type f | head -1); G=$(find $H -name genisoimage -type f -perm -u+x | head -1)
W=$(mktemp -d ~/dc/cdi.XXXX); cp -r "$1/root" "$1/IP.BIN" "$1/order.txt" $W/ && cd $W || exit 1
mv root/1ST_READ.BIN plain.bin; "$S" plain.bin root/1ST_READ.BIN || exit 1
"$G" -quiet -V CT3DC -C 0,11702 -G IP.BIN -sort order.txt -joliet -rock -l -o o.iso root 2>err.txt || { cat err.txt; exit 1; }
cp o.iso "$2"; ls -la "$2"; cd; rm -rf "$W"
