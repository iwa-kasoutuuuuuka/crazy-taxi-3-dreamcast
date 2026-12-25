#!/bin/bash
# Git Bash: every converted file of the disc from src/, tools/ and extracted/.   usage: [PY=python] [JOBS=4] bash tools/setup/all_data.sh OUTDIR
# OUTDIR gets the same layout as build/ (data/, work_cx/, work_movie/out/ ..., the places build_disc.sh reads), so "all_data.sh build" makes a new project ready for build_disc.sh.
# Nothing else is written: the converters run in a copy of src, tools and extracted in OUTDIR/work_data (about 1.5 GB, logs in work_data/log, may be deleted afterwards).
# EXTRACTED=dir: files of the ISO (default extracted/).   ONLY="name name ...": run only these steps (all = every step) again, in the copy that is there.   Needs gcc and ffmpeg in PATH.
R="$(cd "$(dirname "$0")/../.." && pwd)"; [ -n "$1" ] || { sed -n 2,5p "$0"; exit 1; }; mkdir -p "$1" && O="$(cd "$1" && pwd)" || exit 1; W="$O/work_data"; T="$W/tree"; PY="${PY:-python}"; export JOBS="${JOBS:-4}"
X="${EXTRACTED:-$R/extracted}"; [ -f "$X/default.xbe" ] || { echo "no $X/default.xbe (tools/xiso.py)"; exit 1; }; for q in gcc ffmpeg "$PY"; do command -v "$q" > /dev/null || { echo "missing: $q"; exit 1; }; done
for d in data work_cx work_movie work_end work_end2 work_dest disc/dash.bin; do [ -z "$ONLY" ] && [ -e "$O/$d" ] && { echo "$O/$d exists already: nothing done. Take another folder or move it away."; exit 1; }; done
if [ -z "$ONLY" ]; then [ -e "$W" ] && { echo "$W exists already: move it away"; exit 1; }; mkdir -p "$T" "$W/log" && cp -r "$R/src" "$R/tools" "$T/" && cp -r "$X" "$T/extracted" || exit 1; fi
PY="$(command -v "$PY")"; case "$PY" in [A-Za-z]:*|/*) ;; *) PY="$PWD/$PY";; esac; PATH="$(dirname "$(command -v gcc)"):$PATH"      # the DLLs of Git Bash in front of those of gcc make its linker fail
cd "$T" && mkdir -p build/{data/{audio,chars,pass,replay,v2,vq},disc,work_audio2,work_cx,work_replay,look} || exit 1; export PY PYTHONUTF8=1 OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
"$PY" - "$W/log" <<'P' || { echo "FAILED, see $W/log"; exit 1; }
import os, shutil, subprocess, sys, threading, time
LOG = sys.argv[1]; J = max(1, int(os.environ["JOBS"])); ONLY = os.environ.get("ONLY", "").split(); BASH = os.environ.get("BASH_EXE") or shutil.which("bash")
S = []                                              # name, steps that must be finished, weight in processes, commands ("X.py" at the start of a line = python tools/X.py)
def step(name, after, weight, *cmd): S.append((name, after.split(), min(weight, J), cmd))
C = ("ac", "lv", "sa"); CX = ["x1" + c for c in "abcdefghijkl"] + ["x2" + c for c in "abcdefghij"]; NEW = "x1a x1b x1c x1d x1e x1g x1h x1k x2a x2c x2f".split(); D = "build/data"; K = "build/look"
# ---- cities and stages. Slow ones first
for c in C: step("city_" + c, "path", 4, f"look/convert_fix.py {c} {K} --jobs {J}", f"bash tools/look/pack_fix.sh \"$PY\" {K} {c}", f"mv {K}/{c}.pak {K}/{c}_full.pak", *{"ac": [f"light2/halve_detail.py {K}/ac_full.pak {K}/ac_half.pak", f"gpu/double_fence.py {K}/ac_half.pak {K}/ac_fence.pak", f"gpu/trim_clear.py {K}/ac_fence.pak {D}/v2/ac.pak TREES=-8000,-500,0,4500"], "lv": [f"gpu/trim_clear.py {K}/lv_full.pak {D}/v2/lv.pak TREES=-7600,-4600,7600,10400"], "sa": []}[c])
step("lv_dark", "path", 4, f"mkdir -p {K}/dark", f"CT3_SKIP_ZONE=lv:14 \"$PY\" tools/look/convert_fix.py lv {K}/dark --jobs {J}", f"bash tools/look/pack_fix.sh \"$PY\" {K}/dark lv")
step("lv_lit", "lv_dark city_lv", 1, f"look/mall_light.py {D}/v2/lv.pak {K}/lv_full.pak {K}/dark/lv.pak {D}/lv.lit")
step("sa_light", "city_sa", 4, f"look/city_light.py sa {K}/sa_full.pak {K}/sa_lit.pak --jobs {J}", f"gpu/trim_clear.py {K}/sa_lit.pak {D}/v2/sa.pak TREES=-1500,-750,7200,8060,.1")       # what the light does to every vertex, docs/LOOK2.md 8: found by comparing with the original models, so before anything is trimmed
step("zones", "city_ac city_lv sa_light", 1, f"dc/convert_zones.py {D}")
more = lambda c: [f"[ ! -f {D}/{c}.pvs ] || \"$PY\" tools/dc/{a}" for a in (f"pvs_more.py {c} {D}/{c}.pvs {D}/{c}.pvs", f"pvs_more.py again {c} {D}/{c}.pvs {D}/{c}.pvs", *(f"pvs_seen.py {c} {D}/{c}.pvs {60 if c == 'lv' else 45} seed={n} fix={D}/{c}.pvs" for n in (202, 909, 5151, 6161, 7171, 8181))) if c != "ac"]      # squares without a list; all once more; what is still lost. docs/SPEED.md, last chapter. 3 to 5 hours
for c in "ac", "sa": step("hidden_" + c, "zones col_" + c, 1, f"dc/convert_pvs.py {c} {D}/{c}.pvs", *(f"[ ! -f {D}/{c}.pvs ] || \"$PY\" tools/dc/pvs_heights.py {c} {D}/{c}.pvs {D}/{c}.pvs {n}" for n in ("400", "600 12", "1200 13 edge")), *more(c))      # needs a graphics card, 15 to 55 minutes each; without the file everything is drawn
step("hidden_lv", "zones col_lv lv_lit", 1, f"dc/convert_pvs.py lv {D}/lv.pvs {K}/lv_whole.npz", f"[ ! -f {K}/lv_whole.npz ] || {{ mv {D}/v2/lv.pak {K}/lv_whole.pak && \"$PY\" tools/gpu/split_meshes.py make {K}/lv_whole.pak {K}/lv.split {K}/lv_whole.npz && "
     f"\"$PY\" tools/gpu/split_meshes.py {K}/lv_whole.pak {D}/v2/lv.pak {K}/lv.split {D}/lv.lit {D}/lv.lit {K}/lv_whole.npz {K}/lv_parts.npz && \"$PY\" tools/dc/convert_pvs.py lv {D}/lv.pvs {K}/lv_parts.npz; }}", *(f"[ ! -f {D}/lv.pvs ] || \"$PY\" tools/dc/pvs_heights.py lv {D}/lv.pvs {D}/lv.pvs {n}" for n in ("400", "600 12", "1200 13 edge")), *more("lv"), f"gpu/bake_floor.py {D}/v2/lv.pak {D}/v2/lv.pak")      # docs/GPU.md 12
step("cx_ground", "", 1, "dc/convert_crazyx.py all --only col,wal"); step("cx2_ground", "", 1, "dc/convert_cx2.py all --only col,wal"); step("cx_things", "", 1, "dc/convert_cxobj.py")
for c in CX: step(c, "cx2_ground" if c in NEW else "cx_ground", 1, f"look/convert_fix.py {c} {K}/cx --jobs 1 {'--no-layers' if c == 'x2h' else ''}")      # 2-H: with the layers the clouds take too long to draw
step("cx_light", " ".join(CX) + " cx_things", 4, f"mkdir -p {K}/t", f"cp {K}/cx/x??.pak {K}/cx/x??.sky build/work_cx/", f"cp build/work_cx/x1h.prp {K}/t/", f"dc/thin_leaves.py {K}/cx/x2i.pak {K}/t/x2i.pak",      # docs/GPU.md 6
     f"gpu/to_vq.py {K}/cx/x1h.pak {K}/t/x1h.pak 38", f"gpu/trim_clear.py {K}/t/x1h.pak build/work_cx/x1h.pak", f"gpu/to_vq.py {K}/t/x1h.prp build/work_cx/x1h.prp all --add", f"gpu/glass_sum.py {K}/cx/x2h.pak {K}/t/x2h.pak", f"gpu/solid_faces.py {K}/t/x2h.pak build/work_cx/x2h.pak",
     f"gpu/solid_faces.py {K}/cx/x2b.pak build/work_cx/x2b.pak", f"gpu/leaf_cells.py {K}/t/x2i.pak {K}/t/x2i_c.pak {K}/t/x2i_c.pvs", f"gpu/leaf_bands.py {K}/t/x2i.pak {K}/t/x2i_c.pak {K}/t/x2i_b.pak {K}/t/x2i_b.pvs", f"gpu/leaf_cores.py {K}/t/x2i_b.pak {K}/t/x2i_b.pvs build/work_cx/x2i.pak build/work_cx/x2i.pvs", f"gpu/lattice.py {K}/cx/x1a.sky build/work_cx/x1a.sky build/work_cx/x1a.pak")
step("cx_table", "", 1, "dc/convert_crazyx.py all --only tab", "dc/convert_cx2.py all --only tab", "dc/convert_cxcars.py")      # headers in src only
MORE = {"x1c.pak": "split_long.py IN OUT", "x1h.pak": "few_codes.py IN OUT 38:40,36:24,3:64,4:64,5:64,6:64,8:64,11:64,12:64,13:64,16:64,20:64,22:64,23:64,28:64,31:64,33:64", "x1h.sky": "few_codes.py IN OUT 0:64,1:64,2:64,4:64,7:64,8:64,9:64,11:64,14:64,20:64", "x1h.prp": "trim_flames.py IN OUT 7 1", "x1a.pak": "few_codes.py IN OUT 29:96", "x1a.sky": "few_codes.py IN OUT 5:64,8:64,9:96", "x2e.pak": "few_codes.py IN OUT 0:96"}      # docs/GPU.md 15 16
S = [s if s[0] != "cx_light" else (*s[:3], s[3] + tuple(c for x, t in MORE.items() for c in (f"mv build/work_cx/{x} {K}/t/{x}.in", "gpu/" + t.replace("IN", f"{K}/t/{x}.in").replace("OUT", f"build/work_cx/{x}")))) for s in S]      # the end of the step cx_light
# ---- small files of the cities
for c in C: step("col_" + c, "", 1, f"dc/convert_col.py {c}", f"dc/convert_col2.py {c}"); step("sky_" + c, "", 1, f"dc/convert_scenery.py {c} --jobs 1", *([f"gpu/fountain.py {D}/sa.sky {D}/sa.sky"] if c == "sa" else [])); step("prp_" + c, "", 1, f"dc/convert_props.py {c}")
step("path", "", 1, "dc/make_path.py"); step("walls", "", 1, "dc/convert_walls.py"); step("game", "", 1, "dc/convert_game.py"); step("fx", "", 1, "dc/convert_fx.py"); step("lines", "", 1, "dc/convert_traffic.py trf")
# ---- people, cars
step("chars", "", 4, f"dc/convert_chars.py all --jobs {J}", f"dc/convert_chars.py subset {D}/chars/ped.mot --tags ped")
step("cars", "", 4, "dc/convert_cars.py"); step("cars12", "", 2, "dc/convert_cars12.py", f"cp build/work_cars12/out/v2/car1?.pak {D}/v2/", f"cp build/work_cars12/out/ride.mot {D}/chars/"); step("traffic", "", 1, "dc/convert_traffic.py pak")
step("small", "chars cars cars12 traffic prp_ac prp_lv prp_sa", 4, f"dc/small_vq.py trafcar.pak ac.prp lv.prp sa.prp chars/peds.pak $(cd {D}; ls v2/car??.pak chars/d??.pak)", "dc/convert_parts2.py")
step("passengers", "game", 1, "dc/convert_passenger.py"); step("pass", "chars passengers", 4, "dc/convert_pass.py"); step("tour", "chars", 1, "dc/convert_tour.py")
step("hold", "pass", 1, "dc/convert_hold.py"); step("gesture", "pass audio", 1, "dc/convert_gesture.py --vox")
# ---- screens
for f in ("ui", "ui2", "dest"): step(f, "", 1, f"dc/convert_{f}.py")
step("ja", "", 1, f"dc/convert_ja.py {D}/ja", f"mv {D}/ja/ja_data.h src/dc/"); step("window", "", 1, "dc/window_ref.py", "dc/convert_window.py", "dc/convert_cabbie.py"); step("msg", "", 1, "dc/convert_msg.py"); step("tape", "", 1, "dc/convert_tape.py"); step("ending", "audio", 1, "dc/convert_ending.py")
# ---- sound, films
step("audio", "", 4, f"dc/convert_audio.py all --procs {J}"); step("audio_check", "audio", 4, "audio_check/check_conv.py voice")
step("audio_fix", "audio_check ending gesture", 1, "dc/convert_audio_fix.py", f"cp build/work_audio2/out/* {D}/audio/", "dc/convert_sound2.py build/work_snd2", f"mv build/work_snd2/say.vox build/work_end/out/", f"cp build/work_snd2/*.snd {D}/audio/")
step("movie", "", 4, f"dc/convert_movie.py all --rate 600 --procs {J}")
step("rail", "audio", 1, f"dc/convert_rail.py {D}/rail", f"dc/convert_rail.py sounds {D}/audio")      # trams, trains, helicopters, plane
# ---- replays, scripted drive (the port's own input for tests: steering, gas, brake, buttons for each 1/60 s)
step("replay", "", 4, "dc/convert_replay.py trace", "gcc -std=c99 -O2 -shared -DRPY_ENC=0 -o build/work_replay/replay.dll src/reference/replay_ref.c src/reference/replay_act.c -lm", "dc/convert_replay.py pack build/work_replay/replay.dll", f"for f in build/work_replay/*.rpy; do n=${{f##*/}}; cp $f {D}/replay/${{n,,}}; done")
step("dash", "", 1, "\"$PY\" -c \"import sys; exec(sys.argv[1])\" 'R = [(60,\"80000000\"),(3,\"80000001\"),(337,\"80ff0001\"),(5,\"80ff0000\"),(3,\"dcff0001\"),(62,\"dcff0002\"),(130,\"80ff0000\"),(8,\"80ff0004\"),(292,\"80ff0000\")]; open(\"build/disc/dash.bin\", \"wb\").write(b\"\".join(bytes.fromhex(h) * n for n, h in R))'")
names = {s[0] for s in S}; assert all(a in names for s in S for a in s[1]) and set(ONLY) - {"all"} <= names, "unknown step"
if ONLY != ["all"] and ONLY: S = [s for s in S if s[0] in ONLY]
left = list(S); todo = {s[0] for s in S}; done = set(); failed = []; free = J; L = threading.Condition(); t0 = time.time()
def run(name, w, cmd):
    global free
    t = time.time(); r = 0
    with open(os.path.join(LOG, name + ".log"), "w", encoding="utf-8") as f:
        for c in cmd:
            if c.split(" ")[0].endswith(".py"): c = '"$PY" tools/' + c
            f.write("$ " + c + "\n"); f.flush(); r = subprocess.run([BASH, "-c", c], stdout=f, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL).returncode
            if r: break
    with L:
        free += w; failed.append(name) if r else done.add(name); print("%6.0f s  %-12s %s %.0f s" % (time.time() - t0, name, "FAILED" if r else "ok", time.time() - t), flush=True); L.notify()
while left or free < J:
    with L:
        s = next((s for s in left if s[2] <= free and all(a in done or a not in todo for a in s[1])), None)
        if s: left.remove(s); free -= s[2]; threading.Thread(target=run, args=(s[0], s[2], s[3])).start(); continue
        if free == J: break
        L.wait()
sys.exit(1 if failed or left else 0)
P
B="$T/build"; mkdir -p "$O"/{data,disc,work_cx,work_movie/out,work_end/out,work_end2/out,work_dest/out}; cp -r "$B/data/." "$O/data/"; rm -f "$O"/data/chars/log*.txt; cp "$B/disc/dash.bin" "$O/disc/"; cp "$B"/work_cx/x??.* "$O/work_cx/"
for d in work_movie work_end work_end2 work_dest; do cp "$B/$d/out/"*.* "$O/$d/out/"; done
# the disc's list of files must be complete, and the headers made together with the packs must be the ones in src
shopt -s nullglob; n=0; bad=0; while read -r x; do eval "F=($x)"; for f in "${F[@]}"; do case $f in */viewer.elf) continue;; esac; n=$((n + 1)); [ -f "$f" ] || { echo "missing for the disc: $f"; bad=1; }; done; done <<< "$(grep '^rm -f root' "$R/tools/setup/build_disc.sh" | grep -o '"\$P"/build/[^ ]*' | sed "s|\"\$P\"/build|\"\$O\"|")"
echo "$n names of the disc's list looked for"; diff -rq "$R/src" "$T/src" && echo "headers: same as in src" || echo "A header differs from src: the program must be built with the ones in $T/src (copy them), or its packs will be refused."
exit $bad
