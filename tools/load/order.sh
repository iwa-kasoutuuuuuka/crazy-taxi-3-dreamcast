#!/bin/bash
# tools/load/order.sh DIR : list for genisoimage -sort. The files lie in the order viewer.c reads them ahead (docs/LOAD.md); the rest follows as before
D=$1; w=30000
put() { for f in "$@"; do [ -e "$D/$f" ] && { echo "$D/$f $w"; w=$((w-1)); }; done; }
# start.lz (pack.c) holds nearly all of what is read ahead; the files themselves are only read from while driving, by replays, or if it is missing
# start.txt to start.lz: readahead.c boot_run() reads them with one command
put 1ST_READ.BIN start.txt pad.bin pause.pak fx.pak start.lz say.vox logo.ctm drive.snd hud.snd traf.snd title.pak menu.pak ja_menu.pak map.pak load.ctm dest.pak ja_card.pak bgm00.str select.pak menu.mot ride.snd bgm01.str bgm06.str bgm11.str hud.pak cabbie.pak tape.pak ja_hud.pak over.pak result.pak result.snd x0101{0069,006a,006b,006c,006d,006e,0081,008d,008e,008f}.str opt.pak
put ja_load.pak pass.vox trafcar.pak peds.pak chars.map man.mot lite.mot ped.mot pw.mot
for c in ac lv sa; do put $c.{sky,cam,zon,wal,cl2,gam,trf,prp,ral} rail$c.snd scr_$c.ctm $c.lit $c.pvs $c.pak; done
E=(angel bixbite venus zax slash iceman cinnamon hotd axel bdjoe gena gus bicycle babycar horse)
for i in {0..14}; do n=$(printf %02d $i); put car$n.pak d$n.pak eng_${E[i]}.snd drv_${E[i]}.vox; done; put ride.mot ps.mot pg.mot
put stage.pak crazyx.snd crazy1d.snd x0304000{0,1,2,3,4}.str x03020000.str x03010000.str roll.pak note{0,1,2,3}.pak note{0,1,2,3}.snd
put ac1.ctm ac2.ctm ac3.ctm lv1.ctm lv2.ctm lv3.ctm sa1.ctm sa2.ctm sa3.ctm
for f in "$D"/x??.pak; do s=$(basename "$f" .pak); put $s.{sky,pvs,wal,cl2,prp,run,pak}; done
for f in "$D"/g*.mot "$D"/c[0-9]*.pak "$D"/land_*.bin "$D"/bgm*.str; do put "$(basename "$f")"; done
