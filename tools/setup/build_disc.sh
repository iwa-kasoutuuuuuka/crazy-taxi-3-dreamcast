#!/bin/bash
# viewer.elf + city packs -> build/disc/ct3dc.iso (bootable layout: IP.BIN + ISO9660, 1ST_READ.BIN)
P="/mnt/g/Crazy Taxi 3"; . ~/dc/kos/environ.sh; H=~/dc/host
# x2i.pvs counts the meshes of one x2i.pak only: with another one leaves are missing. leaf_bands.py writes the sums of both
( cd "$P/build/work_cx" && [ "$(grep -c '  x2i\.p[av][ks]$' x2i.pvs.md5)" = 2 ] && md5sum --status -c x2i.pvs.md5 ) || { echo "STOPPED: build/work_cx/x2i.pak and x2i.pvs do not belong together (x2i.pvs.md5): run tools/gpu/leaf_bands.py and leaf_cores.py again"; exit 1; }
L=$(dirname "$(find $H -name 'libpng*.so*' | head -1)"); I=$(dirname "$(find $H -name png.h | head -1)")
export LD_LIBRARY_PATH="$L:$(dirname "$(find $H -name 'libisofs.so*' | head -1)")"
cd ~/dc/kos/utils/makeip/src && { [ -x ../makeip ] || make CFLAGS="-O2 -DMAKEIP_VERSION=\\\"2.0.0\\\" -I$I" LDFLAGS="-L$L -lpng -lz -lm" 2>&1 | tail -5; }
M=$(find ~/dc/kos/utils/makeip -name makeip -type f | head -1); S=$(find ~/dc/kos/utils/scramble -name scramble -type f | head -1)
echo "makeip=$M scramble=$S"; [ -x "$M" ] && [ -x "$S" ] || exit 1
G=$(find $H -name genisoimage -type f -perm -u+x | head -1); [ -x "$G" ] || { echo "no genisoimage"; exit 1; }
W=~/dc/disc; mkdir -p $W/root; cd $W
sh-elf-objcopy -O binary "$P/build/disc/viewer.elf" v.bin 2>/dev/null || ~/dc/sh-elf/bin/sh-elf-objcopy -O binary "$P/build/disc/viewer.elf" v.bin
"$S" v.bin root/1ST_READ.BIN || exit 1
rm -f root/*.col root/car.pak; cp "$P"/build/data/{ac,lv,sa}.{cam,cl2,sky,wal,gam,trf,zon} "$P"/build/data/lv.lit "$P"/build/data/{ac,lv,sa}.pvs "$P"/build/data/rail/{ac,lv,sa}.ral "$P"/build/data/rail/x??.run "$P"/build/data/fx.pak "$P"/build/data/replay/*.rpy "$P"/build/data/pass/* "$P"/build/data/audio/drv_*.vox "$P"/build/work_movie/out/{ac,lv,sa,scr_lv,scr_sa,load,ac1,ac2,ac3,lv1,lv2,lv3,sa1,sa2,sa3}.ctm "$P"/build/disc/dash.bin "$P"/build/work_movie/out/logo.ctm "$P"/build/data/ui2/opt.pak "$P"/build/work_end2/out/{pause,map,tape,cabbie}.pak "$P"/build/work_dest/out/dest.pak "$P"/build/work_end/out/{note0.pak,note1.pak,note2.pak,note3.pak,note0.snd,note1.snd,note2.snd,note3.snd,roll.pak,stage.pak,say.vox} "$P"/build/data/audio/x0101{005b,0069,006a,006b,006c,006d,006e,0072,0073,0074,0081,008d,008e,008f}.str "$P"/build/work_cx/x??.{pak,sky,cl2,wal,prp} "$P"/build/work_cx/x2i.pvs "$P"/build/data/v2/trafcar.pak "$P"/build/data/vq/{peds.pak,ac.prp,lv.prp,sa.prp} "$P"/build/data/chars/ped.mot "$P"/build/data/v2/{ac,lv,sa}.pak "$P"/build/data/vq/{car??,d??}.pak "$P"/build/data/ui/* "$P"/build/data/ja/*.pak "$P"/build/data/chars/{chars.map,lite.mot,ride.mot,menu.mot} "$P"/build/data/audio/{drive.snd,hud.snd,traf.snd,crazyx.snd,crazy1d.snd,result.snd,ride.snd,railac.snd,raillv.snd,railsa.snd,x03010000.str,x03020000.str,x0304000{0,1,2,3,4}.str,eng_{angel,bixbite,venus,zax,slash,iceman,cinnamon,hotd,axel,bdjoe,gena,gus,bicycle,babycar,horse}.snd,bgm{00,01,06,11}.str,bgm{02,03,04,05,07,08,09,10,12,13,14,15}.str} root/ || exit 1
"$M" -h 2>&1 | head -20
"$M" -g "CT3 DC VIEWER" -c "HOMEBREW" -b 1ST_READ.BIN -f IP.BIN || exit 1
mv root/dash.bin root/pad.bin; printf -- '--START-MARK----' > root/start.txt            # build_gdi.sh writes the start letters over the mark
# GD-ROM: everything in track 3 (45000...), the plain program instead of the scrambled one
rm -rf gd; mkdir gd; ln root/* gd/
# start.lz: what is read ahead, packed, in the order it is wanted (docs/LOAD.md). Always made new from the files of this disc: 20 s
gcc -O2 -o pack "$P/tools/load/pack.c" -lpthread && ./pack root gd/start.lz ${JOBS:-4} || exit 1
bash "$P/tools/load/order.sh" gd > order.txt; rm gd/1ST_READ.BIN; cp v.bin gd/1ST_READ.BIN
"$G" -quiet -V CT3DC -C 0,45000 -G IP.BIN -sort order.txt -joliet -rock -l -o gd.iso gd 2>/dev/null || exit 1
rm -rf low; mkdir low; echo "Dreamcast GD-ROM image, data in track 3" > low/readme.txt; "$G" -quiet -V CT3LOW -joliet -rock -l -o track01.iso low; head -c $((2352*300)) /dev/zero > track02.raw
rm -f ct3dc.iso; cp IP.BIN "$P/build/disc/"; ls -la "$P/build/disc"; cd root; md5sum * | head
