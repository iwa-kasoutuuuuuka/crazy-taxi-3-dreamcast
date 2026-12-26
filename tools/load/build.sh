#!/bin/bash
# WSL: tools/load/build.sh SRC_TREE NAME DRIVE LETTERS   (SRC_TREE holds src/ ; DRIVE see trace.c, "off" = without trace.c ; LETTERS of start.txt)
# QUICK=1: the self-running menu (letters mq, mx) presses its button after 0.35 s instead of 3.3 s.  WORK=dir OUT=dir: other places than the two below
# LAG=n: every n-th command of the drive 1.5 s longer
# NOLZ=1: a disc without start.lz
# FAULT=n:k[:place,place...]: the drive fails (fault.c); 8: no room for the large files; 9: X held (both only on the branch boot-fast)
# SPEED=n: flies along the route with n units (0.1 m) a second and somebody talks all the time
# compiles in ~/dc/load/NAME, writes build/disc/load_NAME/ct3dc.gdi. The first call collects the files of the disc in ~/dc/load/root. SORT=1: files in the order of order.sh
P="/mnt/g/Crazy Taxi 3"; T=$1; N=$2; D=$3; L=$4; . ~/dc/kos/environ.sh; W=${WORK:-~/dc/load}; H0="$(cd "$(dirname "$0")" && pwd)"; mkdir -p $W; V=$W/$N; rm -rf $V; mkdir -p $V
S=$T/src; cp "$S"/dc/viewer/* "$S"/dc/*.[ch] "$S"/dc/render_opt/{citydraw.c,citydraw.h,ctpack2.h} "$S"/reference/*.[ch] $V/
sed -i 's#"../reference/#"#; s#"render_opt/#"#' $V/{passenger,voice,light,scenery,chars}.[ch]; cd $V
if [ "$D" != off ]; then cp "$H0/trace.c" .; sed -i 's/^OBJS = /OBJS = trace.o /; s/^KOS_CFLAGS += /KOS_CFLAGS += -DDRIVE='$D' '"${LAG:+-DLAG=$LAG }"'/; s/-Wl,--wrap=cdrom_read_toc/-Wl,--wrap=cdrom_read_toc,--wrap=crash_stage/' Makefile; sed -i 's/__real_cdrom_read_sectors_ex(buf, sector/trace_read(buf, sector/; s/= __real_fs_open(/= trace_open(/; s/^file_t __real_fs_open(.*/&\nfile_t trace_open(const char *fn, int mode); int trace_read(void *buf, int sector, int n, int mode);/' gdrom.c
  sed -i 's/^static int stream(void) {/void trace_near(float d, float ahead);\n&/; s/^        if(slot\[i\].state == 0) {$/        if(slot[i].state != 2) trace_near(chunk_dist(i), (dir[i].origin[0] - eye[0]) * fwd[0] + (dir[i].origin[2] - eye[2]) * fwd[2] + dir[i].radius);\n&/' viewer.c; [ $(grep -c 'trace_near(' viewer.c) = 2 ] || { echo "build.sh: stream() of viewer.c looks different, nothing would be measured"; exit 1; }
  sed -i 's/if(k & RPY_CUT) { cut = 1;/if(k \& RPY_CUT) { trace_cut(0); cut = 1;/; s/if(cut) { fill(1500.0f, 200);/& trace_cut(1);/; s/^void trace_near(float d, float ahead);/& void trace_cut(int end);/' viewer.c
  if [ -n "$QUICK" ]; then sed -i "s/if(m.frame == 200) p |=/if(m.frame == 20) p |=/; s/if(m.frame % 40 == 39) p |=/if(m.frame % 4 == 3 \&\& m.frame < 18) p |=/" viewer.c; grep -c "m.frame == 20)" viewer.c; fi
  if [ -n "$LID" ]; then sed -i 's/-DDRIVE=/-DLID=1 &/' Makefile; sed -i '/^int __real/!s/__real_cdrom_/lid_/g; s/^int __real_cdrom_reinit(void);/&\nint lid_get_status(int *s, int *t), lid_reinit(void), lid_read_sectors_ex(void *b, int s, int n, int mode);/' disc.c; fi
  if [ -n "$SPEED" ]; then sed -i "s/mode = have_car \&\& have_col ? 0 : 1;/mode = 1;/; s/t += 300.0f \* dt/t += $SPEED.0f * dt/" viewer.c; sed -i 's/-DDRIVE=/-DVOICE=1 &/' Makefile; fi; fi
case $FAULT in 8) sed -i 's/!(hall = memalign(32, hall_size))/1/' readahead.c; FAULT=;; 9) sed -i 's/^    if(x_held()) {/    if(1 || x_held()) {/' gdrom.c; FAULT=;; esac
if [ -n "$FAULT" ]; then IFS=: read f k at <<< "$FAULT"; [ "$D" != off ] || { echo "build.sh: FAULT needs trace.c"; exit 1; }
  { echo "#define CT3_FAULT_PLACE \"$at\""; cat "$H0/fault.c"; } > fault.c; W2=,--wrap=syscall_gdrom_abort_command,--wrap=syscall_gdrom_reset
  if grep -q '__real_syscall_gdrom_check' gdrom.c; then sed -i 's/__real_syscall_gdrom_send_command/fault_send/g; s/__real_syscall_gdrom_check_command/fault_check/g' gdrom.c; A=; else A=-DALONE; W2=$W2,--wrap=syscall_gdrom_send_command,--wrap=syscall_gdrom_check_command; fi
  sed -i "s/^OBJS = /OBJS = fault.o /; s/^KOS_CFLAGS += /KOS_CFLAGS += $A -DCT3_FAULT=$f -DCT3_FAULT_AT=${k:-1} /; s/-Wl,--wrap=cdrom_read_toc/&$W2/" Makefile; fi
make 2>&1 | grep -v '^kos-cc' ; [ -f viewer.elf ] || exit 1
H=~/dc/host; export LD_LIBRARY_PATH="$(dirname "$(find $H -name 'libisofs.so*' | head -1)")"; G=$(find $H -name genisoimage -type f -perm -u+x | head -1)
R=$W/root; if [ ! -d $R ]; then mkdir -p $R.x; eval "$(grep '^rm -f root' "$P/tools/setup/build_disc.sh" | sed 's/^rm -f [^;]*; //; s# root/ || exit 1# '$R.x/' || exit 1#')"; mv $R.x/dash.bin $R.x/pad.bin; mv $R.x $R; fi
rm -rf $V/gd; mkdir $V/gd; ln $R/* $V/gd/; M=--START-MARK----; printf -- '%s' "$L${M:${#L}}" > $V/gd/start.txt; sh-elf-objcopy -O binary viewer.elf $V/gd/1ST_READ.BIN
if [ -z "$NOLZ" ]; then gcc -O2 -o $W/pack "$H0/pack.c" -lpthread || exit 1; [ $W/start.lz -nt $W/pack.c ] && cat "$H0/pack.c" "$H0/lz.h" | cmp -s - $W/pack.key && [ -z "$(find $R/ -type f -newer $W/start.lz | head -1)" ] || { touch $W/pack.c; cat "$H0/pack.c" "$H0/lz.h" > $W/pack.key; $W/pack $R $W/start.lz ${JOBS:-4} || exit 1; }; ln $W/start.lz $V/gd/start.lz; fi
bash "$H0/order.sh" gd > order.txt
"$G" -quiet -V CT3DC -C 0,45000 -G "$P/build/disc/IP.BIN" ${SORT:+-sort order.txt} -joliet -rock -l -o gd.iso gd || exit 1
O="${OUT:-$P/build/disc}/load_$N"; mkdir -p "$O"; cp gd.iso "$O/track03.iso"; echo x > low.txt; head -c 614400 /dev/zero > "$O/track01.iso"; head -c 705600 /dev/zero > "$O/track02.raw"
printf '3\n1 0 4 2048 track01.iso 0\n2 42000 0 2352 track02.raw 0\n3 45000 4 2048 track03.iso 0\n' > "$O/ct3dc.gdi"; rm gd.iso; ls -la "$O/track03.iso"
