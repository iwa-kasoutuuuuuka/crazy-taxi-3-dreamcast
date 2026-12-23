#!/bin/bash
# tools/regress/selftest.sh [NUMBER...]   proof that run.sh finds faults: puts known ones into copies of the reference's sources, one after the other (WSL, about 6 minutes for all). The live tree is not touched
R="$(dirname "$(readlink -f "$0")")"; P="$(readlink -f "$R/../..")"; T=~/dc/regress/fault; V=dc/viewer/viewer.c; ok=0; n=0
try() { # NAME RUNS EXPECTED_EXIT EXPECTED_TEXT FILE OLD NEW
  n=$((n + 1)); [ -n "$ONLY" ] && ! grep -qw $n <<< "$ONLY" && return
  rm -rf $T; mkdir -p $T; cp -r "$P/build/regress/ref/src" $T/
  python3 - "$T/src/$5" "$6" "$7" <<'Y' || { echo "$n $1: the place in the source is gone, adapt selftest.sh"; return; }
import sys; f, a, b = sys.argv[1:]; s = open(f, encoding="utf8", newline="").read(); assert a in s; open(f, "w", encoding="utf8", newline="").write(s.replace(a, b, 1))
Y
  o=$(RUNS="$2" NODC=$([[ "$2" = *none* ]] || echo 1) NAME=selftest DATA=~/dc/regress/refdata bash "$R/run.sh" $T/src 2>&1); e=$?
  if { [[ $e = $3 ]] && grep -qi -- "$4" <<< "$o"; }; then ok=$((ok + 1)); echo "$n found   $1"; else echo "$n MISSED  $1 (exit $e)"; fi; grep "^FAULT\|^CHANGE\|^OK" <<< "$o" | head -${LINES_:-4} | cut -c1-230 | sed 's/^/      /'; }
ONLY="$*"
try "unchanged sources" "ac menus" 0 "^OK" $V "" ""
try "wrong texture on the player's car" "ac" "[12]" "pictures differ" $V "for(int i = 0; ok && i < ncar; i++) ok = (cchunk[i] =" "if(ok) ctx[1] = ctx[0]; for(int i = 0; ok && i < ncar; i++) ok = (cchunk[i] ="
try "car body missing" "ac car05" 1 "pictures differ" $V "for(int i = 0; i < ncar; i++) if(cdir[i].id == id) {" "for(int i = 0; i < ncar; i++) if(cdir[i].id == id && id != car_body) {"
try "vertex buffer too small" "ac" 2 "overflow" $V "(1280 * 1024)" "(1100 * 1024)"
try "RAM leak when a city is left" "menus" 2 "leak" $V "free(tex); free(path);" "free(tex);"
try "VRAM leak when a city is left" "menus" 2 "leak" $V "if(txaddr[i]) pvr_mem_free(txaddr[i]);
    free(colbuf)" "if(txaddr[i] && i != 7) pvr_mem_free(txaddr[i]);
    free(colbuf)"
try "steering off by 1/128 after 5 s" "ac drive" 1 "car path" $V "int fell = drive_step(st," "int fell = drive_step(st + (steps >= 300),"
try "write behind a buffer" "ac" 2 "ASan" $V "by_pos = malloc(hd.chunk_count * 2)" "by_pos = malloc(hd.chunk_count * 2 - 2)"
try "texture freed while the last picture is drawn" "menus" 2 "pvr_wait_ready" $V "static void drop_city(void) {" "static void drop_city(void) { ui_free(UI_SET_TITLE); ui_free(UI_SET_HUD);"
try "help line of the menus 2 pixels lower" "menus" 1 "pictures differ" dc/ui.c "spr(S_HELP_END, 520, 405, WHITE); text_i(F_15, 110, 410," "spr(S_HELP_END, 520, 405, WHITE); text_i(F_15, 110, 412,"
try "endless loop" "ac" 2 "hang\|crash" $V "static void preload(void) {" "static void preload(void) { while(cx_now < 0) thd_pass();"
try "error only the Dreamcast compiler sees" "none" 2 "Dreamcast compiler" $V "static uint32_t pvr_late;" "static uint32_t pvr_late;
#ifndef CT3_HOST
int broken = undeclared_name;
#endif"
try "new warning" "none" 1 "new compiler warnings" $V "static uint32_t pvr_late;" "static uint32_t pvr_late; static int nobody_uses_this;"
try "12 MB of tables" "car05 none" 2 "exceed 16 MB" $V "land_buf[UI_LAND_SIZE]" "land_buf[UI_LAND_SIZE + (12 << 20)]"
echo "$ok found as expected"; rm -rf $T
