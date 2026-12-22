#!/bin/bash
# hello.elf as a GD-ROM image -> build/disc/hgdi (separates disc boot problems from viewer problems)
P="/mnt/g/Crazy Taxi 3"; W=~/dc/disc; O="$P/build/disc/hgdi"; mkdir -p "$O" $W/hroot; cd $W
~/dc/sh-elf/bin/sh-elf-objcopy -O binary "$P/build/disc/hello.elf" hroot/1ST_READ.BIN
G=$(find ~/dc/host -name genisoimage -type f -perm -u+x | head -1)
"$G" -quiet -C 0,45000 -V HELLO -G IP.BIN -joliet -rock -l -o h.iso hroot 2>/dev/null; cp h.iso "$O/track03.iso"; cp "$P"/build/disc/gdi/{track01.iso,track02.raw,ct3dc.gdi} "$O/"
