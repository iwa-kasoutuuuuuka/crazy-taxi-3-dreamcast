#!/bin/bash
# build the library of tools/hud_check.py with the gcc of MSYS2.  usage: hud_build.sh OUT_DIR   (needs an existing or new folder outside the sources)
T="$1"; P="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$T/inc" || exit 1
sed 's/#define PVR_SET(r, v) ((void)(v))/void host_set(uint32_t, uint32_t);\n#define PVR_SET(r, v) host_set(r, v)\n#undef O_RDONLY\n#define O_RDONLY 0x8000\n#define memalign(a, n) _aligned_malloc(n, 32)\n#define malloc(n) _aligned_malloc(n, 32)\n#define calloc(a, b) memset(_aligned_malloc((a) * (b), 32), 0, (a) * (b))\n#define free _aligned_free/' "$P/src/host/kos.h" > "$T/inc/kos.h"
{ cat "$P/src/dc/ui.c"; echo "int hud_pan(float *x, float *y) { *x = H.pan_x; *y = H.swap; return H.pan; }"; echo "void hud_cu(float *x, float *y) { *x = H.cu_x; *y = H.cu_y; }"; } > "$T/inc/ui_open.c"      # ui.c with a look at the panel of the photos
gcc -shared -O1 -std=gnu11 -w -I"$T/inc" -I"$P/src/dc" -I"$P/src/reference" -o "$T/hud.dll" "$P"/src/dc/{ja,tape,fx}.c "$T/inc/ui_open.c" "$P/src/reference/game_ref.c" "$P"/tools/dc/ui_host.c "$P/tools/hud_host.c" -lm
