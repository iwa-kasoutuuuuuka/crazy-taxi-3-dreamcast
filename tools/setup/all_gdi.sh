#!/bin/bash
# program + disc files + emulator images. TAGS="ac x0 r1 ..." = only these
#   gdi title | ac lv sa self-driving, aca..acl with car a..l | dash scripted input | menu, menux menus by themselves | x0..xa Crazy X stages | r0..r5 replays, r9 records a drive and shows it
S="/mnt/g/Crazy Taxi 3/tools/setup"; for t in $TAGS; do rm -f "$S/../../build/disc/$t/ct3dc.gdi"; done      # a build that fails must not leave the image of before for the tests
bash "$S/build_viewer.sh" && bash "$S/build_disc.sh" > /dev/null || { echo "BUILD FAILED, no images"; exit 1; }
for t in ${TAGS:-gdi ac lv sa dash menu menux x0 x1 x2 x3 x4 x5 x6 x7 x8 x9 xa xb xc xd xe xf xg xh xi xj xk xl xm xn xo r0 r1 r2 r3 r4 r5 r9}; do
case $t in gdi) l=;; dash) l=acP;; menu) l=mq;; menux) l=mx;; *) l=$t;; esac; bash "$S/build_gdi.sh" $t "$l" || exit 1; done
