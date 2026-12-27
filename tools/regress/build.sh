#!/bin/bash
# build.sh DIR   DIR/src = copy of the sources. Leaves DIR/vh (PC) and DIR/dc/viewer.elf, DIR/host.log, DIR/dc.log. Called by run.sh
{   # read as a whole before it starts: the file may be replaced while it runs
R="$(dirname "$(readlink -f "$0")")"; cd "$1" || exit 1; export CACHE=~/dc/regress/cache; mkdir -p $CACHE bin o; J=${JOBS:-4}
# one flat folder with every module, the way build_viewer.sh does it: f = game, h = this check's PC machine, l = the live stand-in for KallistiOS
rm -rf f h l dc o/*; mkdir f h l dc; cp src/dc/viewer/*.[ch] src/dc/viewer/Makefile $(ls src/dc/viewer/places*.ld 2>/dev/null) src/dc/render_opt/*.[ch] src/dc/*.[ch] src/reference/*.[ch] f/; cp -r src/host/* l/; cp "$R"/host/* h/
sed -i 's#"\(\.\./\)*\(reference\|dc\|render_opt\|viewer\)/#"#' f/*.[ch]; cp f/* dc/; cp "$R/cached.sh" bin/cached.sh
printf '#!/bin/bash\nexec bash "%s/bin/cached.sh" "%s" "$@"\n' "$PWD" "$(bash -c '. ~/dc/kos/environ.sh; which kos-cc')" > bin/kos-cc; chmod +x bin/*
[ -z "$HOOK" ] || python3 "$HOOK" f/viewer.c host || exit 1
mods() { sed ':a;/\\$/{N;s/\\\n//;ba}' f/Makefile | sed -n 's/^OBJS *[+:]*= *//p' | tr ' ' '\n' | sed -n 's/\.o$//p'; }
host() {
  D="-DCT3_HOST -DCT3_COL2 $XD"; I="-Ih -Il -If"; C="gcc -O2 -g -std=gnu11 -w -fno-omit-frame-pointer -no-pie -fsanitize=address,undefined $D $I"
  { for m in $(mods); do case $m in crash|audio|sound|stage_sound|gdrom|movie|diag|fastmath) ;; viewer) echo "$C -Dmain=viewer_main -c f/viewer.c -o o/viewer.o";; *) echo "$C -c f/$m.c -o o/$m.o";; esac; done
    for m in l/fake*.c l/movie_stub.c; do echo "$C -c $m -o o/$(basename $m .c).o"; done; echo "$C -c h/host.c -o o/zz_host.o"; [ -z "$HOOK" ] || echo "$C -c h/stagesnd.c -o o/zz_stagesnd.o"; echo "gcc -O2 -std=gnu11 -ffp-contract=off -c h/soft.c -o o/zz_soft.o"
    echo "gcc -O2 -g -std=gnu11 -w -no-pie $D -Il -If -c l/host.c -o o/zz_live.o"; } > jobs
  xargs -P $([ -n "$NODC" ] && echo $J || echo $((J / 2 > 0 ? J / 2 : 1))) -I{} bash -c 'bash bin/cached.sh {} || { echo "FAILED {}"; exit 1; }' < jobs || return 1
  objcopy --weaken o/zz_live.o; objcopy --weaken o/fakeaud.o                          # only what host.c does not have itself
  W=; for w in malloc calloc memalign realloc free mallinfo time usleep sched_yield sem_init sem_wait sem_trywait sem_post pthread_mutex_lock pthread_mutex_unlock drive_step drive_replay_step hud_step menu_step drStep pause_init cx_step2 game_step drive_start prog_notice $([ -z "$HOOK" ] || echo game_init cx_init drive_traffic_level prog_pad rumble_on); do W="$W,--wrap=$w"; done
  gcc -rdynamic -no-pie -fsanitize=address,undefined o/*.o -Wl$W -o vh -lm -lpthread; }
target() { . ~/dc/kos/environ.sh; export PATH="$PWD/bin:$PATH"; cd dc; rm -f *.o viewer.elf; make -j $((J - J / 2)); }
rm -f vh dc/viewer.elf; ( host ) > host.log 2>&1 & a=$!; [ -z "$NODC" ] && { ( target ) > dc.log 2>&1 & b=$!; }
wait $a; ra=$?; rb=0; [ -n "$b" ] && { wait $b; rb=$?; }
[ -f dc/viewer.elf ] && ~/dc/sh-elf/bin/sh-elf-size dc/viewer.elf | tail -1 > dc.size
echo "host $ra dc $rb"; [ $ra = 0 ]
exit
}
