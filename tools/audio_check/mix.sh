#!/bin/bash
# tools/audio_check/mix.sh NAME [SRC]    renders what the console would play in the scenes of mix/*.txt (docs/AUDIOCHECK.md). Nothing in SRC or on the disc is changed.
# env: OUT=dir for NAME/<scene>.{wav,ev,ch,log} (default build/audiocheck/mix), SCENES="ac jam ...", JOBS=2, W=work dir in WSL, DATA_ROOT=project with build/data, DISC="seek=0.15 rate=1e6" (the drive; default 0.03 s, 3 MB/s), FPS=30
P="$(readlink -f "$(dirname "$0")/../..")"; N=${1:?name}; S="$(readlink -f "${2:-$P/src}")"; export DATA_ROOT="${DATA_ROOT:-$P}"; W=${W:-~/dc/mix}/$N; O="${OUT:-$P/build/audiocheck/mix}/$N"; A="$P/tools/audio_check"; mkdir -p "$W/o" "$O"; cd "$W" || exit 1
rm -rf src f h l; mkdir f h l src; cp -r "$S/dc" "$S/reference" src/; cp src/dc/viewer/*.[ch] src/dc/viewer/Makefile src/dc/render_opt/*.[ch] src/dc/*.[ch] src/reference/*.[ch] f/; cp -r "$P"/src/host/* l/; cp "$P"/tools/regress/host/* h/
sed -i 's#"\(\.\./\)*\(reference\|dc\|render_opt\|viewer\)/#"#' f/*.[ch]; python3 "$P/tools/soak/hook.py" f/viewer.c host && python3 "$A/mix_host.py" f h l || exit 1
mkdir -p h/dc/sound; sed 's/^typedef unsigned long/typedef unsigned int/' ~/dc/kos/kernel/arch/dreamcast/include/dc/sound/aica_comm.h > h/dc/sound/aica_comm.h; echo '#include "kos.h"' | tee h/dc/sound/sound.h > h/dc/sound/sfxmgr.h
C="gcc -O2 -g -std=gnu11 -w -fno-omit-frame-pointer -no-pie -DCT3_HOST -DCT3_COL2 -DSOAK -Ih -Il -If"; VO="-Dvo_noise=sim_noise -Dvo_street=sim_street -Dvo_game=sim_game -Dvo_events=sim_events -Dvo_stop=sim_stop"; rm -f o/*.o vh
M=$(sed ':a;/\\$/{N;s/\\\n//;ba}' f/Makefile | sed -n 's/^OBJS *[+:]*= *//p' | tr ' ' '\n' | sed -n 's/\.o$//p')
{ for m in $M; do case $m in crash|gdrom|movie|diag|fastmath) ;; viewer) echo "$C -Dmain=viewer_main $VO -c f/viewer.c -o o/viewer.o";; voice|carsound|sound|stage_sound) echo "$C -Daud_play=sim_play -Daud_vox_load=sim_load -c f/$m.c -o o/$m.o";; *) echo "$C -c f/$m.c -o o/$m.o";; esac; done
  for m in l/fakevmu.c l/movie_stub.c; do echo "$C -c $m -o o/$(basename $m .c).o"; done; echo "$C -c h/host.c -o o/zz_host.o"; echo "gcc -O2 -std=gnu11 -ffp-contract=off -c h/soft.c -o o/zz_soft.o"; echo "gcc -O2 -g -std=gnu11 -w -no-pie -DCT3_HOST -DCT3_COL2 -DSOAK -Il -If -c l/host.c -o o/zz_live.o"
  cp "$A/aica_sim.c" h/; echo "$C -c h/aica_sim.c -o o/zz_sim.o"; } > jobs
xargs -P ${JOBS:-2} -I{} sh -c "{}" < jobs > build.log 2>&1 || { grep -E "error|undefined" build.log | head -20; exit 1; }
objcopy --weaken o/zz_live.o
L=; for w in malloc calloc memalign realloc free mallinfo time usleep sched_yield sem_init sem_wait sem_trywait sem_post pthread_mutex_lock pthread_mutex_unlock drive_step drive_replay_step hud_step menu_step drStep pause_init cx_step2 game_step drive_start game_init cx_init drive_traffic_level prog_pad rumble_on; do L="$L,--wrap=$w"; done
gcc -rdynamic -no-pie o/*.o -Wl$L -o vh -lm -lpthread >> build.log 2>&1 || { grep -E "error|undefined|multiple" build.log | sort | uniq -c | head -20; exit 1; }
D=$(dirname "$W")/data; [ -n "$KEEPDATA" ] || { bash "$P/tools/regress/data.sh" "$D" && ( P="$DATA_ROOT"; shopt -s nullglob; grep -o '"\$P"/build/[^ ]*' "$P/tools/setup/build_disc.sh" | sort -u | while read -r x; do eval "F=($x)"; for f in "${F[@]}"; do case $f in *.vox|*.str|*.snd) ln -sf "$f" "$D/";; esac; done; done ); }
[ -z "$NEWDATA" ] || ln -sf "$NEWDATA"/* "$D/"
one() { s=$1; mkdir -p run/$s; rm -f run/$s/stem*; read -r x a < <(grep "^#! " "$M/$s.txt" | sed 's/^#! /x /'); SIM_WAV="$O/$s.wav" SIM_LOG="$O/$s.ev" SIM_STEM="$W/run/$s/stem" timeout 1500 ./vh "$D" run/$s "$M/$s.txt" fps=${FPS:-30} ram=60e6 $DISC $a > "$O/$s.log" 2>&1; echo "== $s: end $? $(grep -c '^CHECK\|^NOFILE\|no sound' "$O/$s.log") remarks | $(grep '^SIM.*most ch' "$O/$s.log" | cut -c1-170)"; }
export -f one; M="${SCENEDIR:-$A/mix}"; export O A D W M; for s in ${SCENES:-$(ls "$M" | sed -n 's/\.txt$//p')}; do echo $s; done | xargs -P ${JOBS:-2} -I{} bash -c "one {}"
