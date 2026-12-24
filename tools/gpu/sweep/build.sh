#!/bin/bash
# build.sh SRC NAME [CFLAGS] : the PC viewer without checks, with the GPU model inside -> ~/dc/gpusweep/NAME/vh   (docs/GPU.md, chapter 9)
R="$(dirname "$(readlink -f "$0")")"; T="${TREE:-$(readlink -f "$R/../../..")}"; W=~/dc/gpusweep/$2; S="$(readlink -f "$1")"; X="$3"; rm -rf $W; mkdir -p $W/{f,h,l,o}; cd $W || exit 1
cp "$S"/dc/viewer/*.[ch] "$S"/dc/viewer/Makefile "$S"/dc/render_opt/*.[ch] "$S"/dc/*.[ch] "$S"/reference/*.[ch] f/; cp -r "$T"/src/host/* l/; cp "$T"/tools/regress/host/* h/; cp "$T"/tools/hw/pvrmodel.[ch] h/; cp "$R"/gpusweep.h h/
sed -i 's#"\(\.\./\)*\(reference\|dc\|render_opt\|viewer\)/#"#' f/*.[ch]
python3 "$R/patch.py" f/viewer.c h/host.c h/steps.h h/kos.h || exit 1
D="-DCT3_HOST -DCT3_COL2 $X"; I="-Ih -Il -If"; C="gcc -O2 -g -std=gnu11 -w -no-pie $D $I"
{ for m in $(sed ':a;/\\$/{N;s/\\\n//;ba}' f/Makefile | sed -n 's/^OBJS *[+:]*= *//p' | tr ' ' '\n' | sed -n 's/\.o$//p'); do case $m in crash|audio|sound|stage_sound|gdrom|movie|diag|fastmath) ;; viewer) echo "$C -Dmain=viewer_main -c f/viewer.c -o o/viewer.o";; *) echo "$C -c f/$m.c -o o/$m.o";; esac; done
  for m in l/fake*.c l/movie_stub.c; do echo "$C -c $m -o o/$(basename $m .c).o"; done; echo "$C -c h/host.c -o o/zz_host.o"; echo "gcc -O2 -std=gnu11 -ffp-contract=off -c h/soft.c -o o/zz_soft.o"; echo "gcc -O3 -march=native -w -include stdlib.h -Drealloc=__real_realloc -c h/pvrmodel.c -o o/zz_model.o"
  echo "gcc -O2 -g -std=gnu11 -w -no-pie $D -Il -If -c l/host.c -o o/zz_live.o"; } | xargs -P 5 -I{} bash -c '{} || echo "FAILED {}"' 2>&1 | grep -E "error|FAILED" 
objcopy --weaken o/zz_live.o; objcopy --weaken o/fakeaud.o
L=; for w in malloc calloc memalign realloc free mallinfo time usleep sched_yield sem_init sem_wait sem_trywait sem_post pthread_mutex_lock pthread_mutex_unlock drive_step drive_replay_step hud_step menu_step drStep pause_init cx_step2 game_step drive_start; do L="$L,--wrap=$w"; done
gcc -rdynamic -no-pie o/*.o -Wl$L -o vh -lm -lpthread && ls -la vh
