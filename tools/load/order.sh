#!/bin/bash
# tools/load/order.sh DIR : list for genisoimage -sort. The files lie in the order viewer.c reads them ahead (docs/LOAD.md); the rest follows as before
D=$1; w=30000
put() { for f in "$@"; do [ -e "$D/$f" ] && { echo "$D/$f $w"; w=$((w-1)); }; done; }
put 1ST_READ.BIN start.txt pad.bin fx.pak logo.ctm drive.snd hud.snd title.pak menu.pak select.pak bgm01.str hud.pak over.pak result.pak opt.pak
put pass.vox trafcar.pak peds.pak chars.map lite.mot ped.mot pw.mot
for c in ac lv sa; do put $c.{sky,cam,wal,cl2,gam,trf,prp} scr_$c.ctm $c.pak; done
E=(angel bixbite venus zax slash iceman cinnamon hotd axel bdjoe gena gus bicycle babycar horse)
for i in {0..14}; do n=$(printf %02d $i); put car$n.pak d$n.pak eng_${E[i]}.snd drv_${E[i]}.vox; done; put ride.mot ps.mot pg.mot
for f in "$D"/x??.pak; do s=$(basename "$f" .pak); put $s.{sky,wal,cl2,prp,pak}; done
for f in "$D"/g*.mot "$D"/c[0-9]*.pak "$D"/land_*.bin "$D"/bgm*.str; do put "$(basename "$f")"; done
