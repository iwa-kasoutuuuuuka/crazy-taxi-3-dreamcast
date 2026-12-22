#!/bin/bash
# size, sections and symbols of the snapshot viewer.elf -> build/work_hw/snap/{syms,secs,dis}.txt
cd "/mnt/g/Crazy Taxi 3/build/work_hw/snap"; B=~/dc/sh-elf/bin
$B/sh-elf-size viewer.elf; $B/sh-elf-readelf -lSW viewer.elf > secs.txt; $B/sh-elf-nm -nS viewer.elf > syms.txt; $B/sh-elf-objdump -d viewer.elf > dis.txt; wc -l syms.txt dis.txt; head -45 secs.txt
