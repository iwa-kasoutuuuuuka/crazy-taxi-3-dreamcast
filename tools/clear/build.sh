#!/bin/bash
# tools/clear/build.sh [SRC_DIR]   WSL. Builds ~/dc/NAME/cs, the search for pad inputs that clear a stage of Crazy X (search.c, docs/CRAZYX2.md 11). O=NAME (default clear)
H="$(readlink -f "$(dirname "$0")")"; P="$(readlink -f "$H/../..")"; S="$(readlink -f "${1:-$P/src}")"; W=~/dc/${O:-clear}; mkdir -p $W/o; cd $W || exit 1
rm -rf f h l o/*; mkdir f h l; cp "$S"/dc/viewer/*.[ch] "$S"/dc/viewer/Makefile "$S"/dc/render_opt/*.[ch] "$S"/dc/*.[ch] "$S"/reference/*.[ch] f/; cp -r "$S"/host/* l/; cp "$P"/tools/regress/host/* h/; cp "$H"/*.c f/
sed -i 's#"\(\.\./\)*\(reference\|dc\|render_opt\|viewer\)/#"#' f/*.[ch]; python3 -I "$H/hook.py" f/viewer.c h/host.c || exit 1
sed -i 's/^int host_printf(const char \*f, \.\.\.) {/&\n    { extern int cs_quiet; if(cs_quiet) return 0; }/' h/script.h
sed -i 's#^int drive_step(#int cs_pin(int i, float *o) { for (int k = 0; k < PROP_SLOTS; k++) { Prop *q = \&props.prop[k]; if (q->type == 17 \&\& q->variant == i \&\& q->state != -1) { memcpy(o, \&q->hit.pos, 12); return 1; } } return 0; }\n&#' f/drive.c      # where a pin of 2-F stands
cat >> f/drive.c <<< 'const void *cs_car(int k) { return k ? (const void *)&hitStuck : (const void *)&C; }'
mods() { sed ':a;/\\$/{N;s/\\\n//;ba}' f/Makefile | sed -n 's/^OBJS *[+:]*= *//p' | tr ' ' '\n' | sed -n 's/\.o$//p'; }
C="gcc -O2 -g -std=gnu11 -w -no-pie -fno-pie -DCT3_HOST -DCT3_COL2 $XD -Ih -Il -If"
{ for m in $(mods); do case $m in crash|audio|sound|stage_sound|gdrom|movie|diag|fastmath) ;; viewer) echo "$C -Dmain=viewer_main -c f/viewer.c -o o/viewer.o";; *) echo "$C -c f/$m.c -o o/$m.o";; esac; done
  for m in l/fake*.c l/movie_stub.c; do echo "$C -c $m -o o/$(basename $m .c).o"; done; echo "$C -c h/host.c -o o/zz_host.o"; echo "$C -c f/nav.c -o o/zz_nav.o"; echo "gcc -O2 -std=gnu11 -ffp-contract=off -c h/soft.c -o o/zz_soft.o"; echo "$C -c l/host.c -o o/zz_live.o"; } > jobs
xargs -P ${JOBS:-4} -I{} bash -c '{} || { echo "FAILED {}"; exit 1; }' < jobs || exit 1
objcopy --weaken o/zz_live.o; objcopy --weaken o/fakeaud.o
WR=; for w in malloc calloc memalign realloc free mallinfo time usleep sched_yield sem_init sem_wait sem_trywait sem_post pthread_mutex_lock pthread_mutex_unlock drive_step drive_replay_step hud_step menu_step drStep pause_init cx_step2 game_step drive_start; do WR="$WR,--wrap=$w"; done
gcc -static -no-pie o/*.o -Wl$WR -o cs -lm -lpthread && echo built $W/cs
