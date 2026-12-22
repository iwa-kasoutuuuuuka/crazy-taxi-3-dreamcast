#!/bin/bash
# The PC build of the viewer with the real audio.c, sound.c, voice.c and carsound.c on a model of the AICA.
# usage: sim.sh NAME [DIR with changed files, laid out like src/] ; SRC=other copy of src/, SAN=compiler options; env: CITIES="ac lv sa", SECS=100, SIM_FPS=30, SIM_LATE=ms every SIM_EVERY s, SIM_SEEK, START=text for start.txt
P="/mnt/g/Crazy Taxi 3"; N=${1:-base}; W=~/dc/audiocheck/$N; O="$P/build/work_audio2/sim"; mkdir -p "$W/src" "$W/d" "$O"; cd "$W" || exit 1
B="${SRC:-$P/src}"; rm -rf src/*; cp -r "$B/dc" "$B/reference" "$B/host" src/; [ -n "$2" ] && cp -r "$2"/* src/
python3 - "$W/src" <<'Y'
import re,sys
r=sys.argv[1]
p=r+'/dc/viewer/sound.h'; t=open(p).read(); a=t.index('#ifdef CT3_HOST'); b=t.index('#else',a); t=t[:a]+t[b+5:].replace('#endif\n#endif','#endif',1); open(p,'w').write(t)
import os
p=r+'/dc/viewer/stage_sound.h'
if os.path.exists(p): t=open(p).read(); a=t.index('#ifdef CT3_HOST'); b=t.index('#else',a); t=t[:a]+t[b+5:].replace('#endif\n#endif','#endif',1); open(p,'w').write(t)
p=r+'/host/host.c'; t=open(p).read()
t=t.replace('#define READ_SEEK 0.15','static double READ_SEEK = 0.15, late_t, late_every; static double last_late; void sim_run(double); void sim_finish(void); void sim_picture(void); double sim_clock(void);')
t=t.replace('static void wait_disc(double t) { if(pthread_equal(pthread_self(), mainthr)) clk += t;','double sim_clock(void) { return clk; }\nstatic void wait_disc(double t) { if(late_t > 0 && clk > 30 && clk - last_late > late_every) { last_late = clk; t += late_t; } if(pthread_equal(pthread_self(), mainthr)) { clk += t; sim_run(clk); }')
t=t.replace('void thd_sleep(int ms) { clk += ms / 1000.0; usleep(60); }','void thd_sleep(int ms) { if(!pthread_equal(pthread_self(), mainthr)) { usleep(60); return; } clk += ms / 1000.0; sim_run(clk); usleep(60); }')
t=t.replace('int pvr_wait_ready(void) { clk += 1 / 30.0; usleep(150); return 0; }','int pvr_wait_ready(void) { static double fps; if(!fps) fps = getenv("SIM_FPS") ? atof(getenv("SIM_FPS")) : 30; clk += 1 / fps; sim_run(clk); sim_picture(); usleep(400); return 0; }') if 'usleep(150)' in t else t
t=t.replace('        exit(bad || over);','        sim_finish(); exit(bad || over);')
t=t.replace('mainthr = pthread_self();','mainthr = pthread_self(); if(getenv("SIM_SEEK") && *getenv("SIM_SEEK")) READ_SEEK = atof(getenv("SIM_SEEK")); if(getenv("SIM_LATE") && *getenv("SIM_LATE")) late_t = atof(getenv("SIM_LATE")) / 1000; late_every = getenv("SIM_EVERY") && *getenv("SIM_EVERY") ? atof(getenv("SIM_EVERY")) : 5;')
assert t.count('sim_run(clk)')==3 and 'sim_finish(); exit' in t
open(p,'w').write(t)
p=r+'/host/kos.h'; t=open(p).read().replace('#define thd_pass sched_yield','#define thd_pass() thd_sleep(1)'); i=t.rindex('#endif')
t=t[:i]+'''#define mutex_trylock pthread_mutex_trylock
static inline int irq_disable(void) { return 0; }
static inline void irq_restore(int o) { (void)o; }
uint64_t timer_ms_gettime64(void); int snd_init(void); uint32_t snd_mem_malloc(size_t n); void snd_mem_free(uint32_t a); uint32_t snd_mem_available(void);
int snd_sfx_chn_alloc(void); void snd_sfx_chn_free(int c); int snd_sh4_to_aica(void *p, uint32_t n); void snd_sh4_to_aica_start(void); void snd_sh4_to_aica_stop(void); uint16_t snd_get_pos(unsigned c); void spu_memload_sq(uintptr_t d, void *s, size_t n);
'''+t[i:]; open(p,'w').write(t)
p=r+'/dc/viewer/sound.c'; t=open(p).read(); t=t.replace('engine = bank(fn);','engine = bank(fn); sim_engine = engine;').replace('static file_t music','aud_bank *sim_engine; static file_t music',1); open(p,'w').write(t)
Y
mkdir -p src/host/dc/sound; sed 's/^typedef unsigned long/typedef unsigned int/' ~/dc/kos/kernel/arch/dreamcast/include/dc/sound/aica_comm.h > src/host/dc/sound/aica_comm.h; echo '#include "kos.h"' | tee src/host/dc/sound/sound.h > src/host/dc/sound/sfxmgr.h
I="-Isrc/host -Isrc/dc -Isrc/dc/viewer -Isrc/dc/render_opt -Isrc/reference"; F="-O2 -g $SAN -std=gnu11 -w $I -DCT3_COL2"
for f in dc/options dc/progress dc/save reference/save_ref reference/crazyx_ref reference/replay_ref reference/passenger_ref reference/passenger_voice reference/prp_ground dc/passenger host/fakevmu reference/peds_ref reference/props_ref dc/chars dc/scenery dc/fx reference/game_ref reference/crazyx_rush dc/audio; do echo "gcc $F -c src/$f.c -o $(basename $f).o"; done > jobs
for f in dc/ride dc/rumble dc/bigscreen dc/ending reference/crazyx_obj reference/crazyx_cars; do grep -q "$(basename $f).o" src/dc/viewer/Makefile && echo "gcc $F -DCT3_HOST -c src/$f.c -o $(basename $f).o"; done >> jobs
for f in dc/ui dc/render_opt/citydraw dc/viewer/drive host/host; do echo "gcc $F -DCT3_HOST -c src/$f.c -o $(basename $f).o"; done >> jobs
echo "gcc $F -DCT3_HOST -Dmain=viewer_main -c src/dc/viewer/viewer.c -o viewer.o" >> jobs
for f in dc/voice dc/carsound dc/viewer/sound dc/viewer/stage_sound; do [ -f src/$f.c ] && echo "gcc $F -Daud_play=sim_play -c src/$f.c -o $(basename $f).o"; done >> jobs
cp "$P/tools/audio_check/aica_sim.c" .; echo "gcc $F -c aica_sim.c -o aica_sim.o" >> jobs
rm -f *.o; xargs -P ${JOBS:-1} -I{} sh -c "{}" < jobs || exit 1
[ -f crazyx_cars.o ] && rm -f crazyx_rush.o      # crazyx_cars.c includes it
gcc $SAN *.o -o sim -lm -lpthread || exit 1
D="$P/build/data"; for f in "$D"/fx.pak "$D"/replay/*.rpy "$D"/pass/* "$D"/v2/trafcar.pak "$D"/vq/{peds.pak,ac.prp,lv.prp,sa.prp} "$D"/chars/{ped.mot,chars.map,lite.mot,ride.mot} "$D"/v2/{ac,lv,sa}.pak "$D"/vq/{car??,d??}.pak "$D"/ui/* "$D"/ui2/opt.pak "$D"/*.{cam,cl2,sky,wal,gam,trf} "$P"/build/work_cx/x??.{pak,sky,cl2,wal,prp} "$D"/audio/*.{snd,str,vox} "$P/build/work_audio2/over_$N"/*; do [ -f "$f" ] && ln -sf "$f" d/; done
for c in ${CITIES:-ac lv sa}; do { mkdir -p d_$c; rm -f d_$c/*; ln -s "$PWD"/d/* d_$c/; rm -f d_$c/start.txt; printf "%s" "${START:-$c}" > d_$c/start.txt; SIM_LOG="$O/${N}_$c.txt" SIM_WAV="$O/${N}_$c.wav" timeout 400 ./sim d_$c . $c $(awk "BEGIN{print int(${SECS:-100}*${SIM_FPS:-30})}") 999999 > $c.log 2>&1; echo "exit $?" >> $c.log; } & done; wait
for c in ${CITIES:-ac lv sa}; do echo "== $N $c"; grep "^SIM\|exit\|no sound\|no /cd\|no eng\|sound banks\|kept in RAM\|loop end\|AICA\|stage sounds\|STAGE\|no x0\|RESULT\|rror" $c.log | head -30; done
