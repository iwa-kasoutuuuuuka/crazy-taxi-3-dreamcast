"""src/reference/{physics,hit,camera}_ref.c -> src/dc/viewer/{physics_col2,hit_gen,camera_gen}.c: the same code reading the Dreamcast files (.cl2, .wal).
Run after changing any of the three. Changes that only the Dreamcast version has (hooks, moving floor, river) belong in the lists below, never in the generated files.
usage: gen_physics_col2.py            compare only: prints what would change, exit 1 if anything does
       gen_physics_col2.py --write    write the three files"""
import difflib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from col2_test import PATCH, R
NORMAL = [("API int groundAt(const World *w, Vec3 p, float tol, float *yOut) {", "static Vec3 groundN;     /* normal of the face groundAt() returned last */\n/* what lies under one x, z: up to two faces in the order of the cell, the same for every height.  groundAt() fills it in when it is asked to (drive.c, moveGround) */\ntypedef struct { union { float f[2]; uint32_t b[2]; } at; uint8_t full, n, attr[2]; float y[2]; Vec3 nor[2]; } GroundNote;\nstatic GroundNote *groundNote;\nstatic void groundKeep(int n, const float *y, const int *at, const int *gi, const Face *fc) {\n    GroundNote *g = groundNote; int i; g->full = n <= 2; if (n > 2) return;\n    g->n = (uint8_t)n; for (i = 0; i < n; i++) { g->y[i] = y[i]; g->attr[i] = (uint8_t)at[i]; g->nor[i] = fc[gi[i]].n; }\n}\nAPI int groundAt(const World *w, Vec3 p, float tol, float *yOut) {\n    static int gi[160];"),
          ("/* 0x2A0E0 + 0x29AA0: ", "/* (int)floorf(x) without the call: ground and wall searches ask for it some 200 times in a step */\nstatic inline int floorInt(float x) { int i = (int)x; return (float)i > x ? i - 1 : i; }\n/* 0x2A0E0 + 0x29AA0: "),
          ("cx = (int)floorf(p.x / w->size); cz = (int)floorf(p.z / w->size);", "cx = floorInt(p.x / w->size); cz = floorInt(p.z / w->size);"),
          ("ex = (int)floorf((p.x + d.x) / w->size); ez = (int)floorf((p.z + d.z) / w->size);", "ex = floorInt((p.x + d.x) / w->size); ez = floorInt((p.z + d.z) / w->size);"),
          ("int idx = (int)floorf(p.x / w->size) - w->x0 + w->nx * ((int)floorf(p.z / w->size) - w->z0), i,", "int idx = floorInt(p.x / w->size) - w->x0 + w->nx * (floorInt(p.z / w->size) - w->z0), i,"),
          ("    if (!n) return -1;\n    if (yb < lo) cur = best;", "    if (groundNote) groundKeep(n, ys, at, gi, fc);\n    if (!n) return -1;\n    if (n == 1) { *yOut = ys[0]; groundN = fc[gi[0]].n; return at[0]; }     /* the usual case: nothing above it to step up to */\n    if (yb < lo) cur = best;"),
          ("ys[n] = y; at[n++] = f->attr;", "ys[n] = y; gi[n] = i; at[n++] = f->attr;"), ("*yOut = ys[cur]; return at[cur];", "*yOut = ys[cur]; groundN = fc[gi[cur]].n; return at[cur];")]
# a lifted wheel (negative load) without any force on it: -x / 0 * 0 is not a number, and car and camera with it. Every other case stays as it is
HOOK = [("            if (F > w->gripMax) {\n", "            if (F > w->gripMax && F > 0) {      /* F = 0: 0/0 */\n"),
        ("int respawn = recover(c, t, w);", "int respawn = recover(c, t, w);\n    if (respawn) afterFall(c);"),
        ("    /* 0x22A10: 他車・物との衝突結果(hitFlags, colPos, disp)の反映。未移植 */", "    hitApply(c, &hitStuck);     /* 0x22A10 */"),
        ("API int carFrame(", "static int32_t hitStuck;\nstatic void hitApply(Car *c, int32_t *stuck);\nstatic void afterFall(Car *c);\nAPI int carFrame(")]
# LV's river and the moving floors (docs/RAIL.md): drive_rail.h and drive_floor() of drive.c
FLOOR = [("typedef struct { float x, y, z; } Vec3;\n", "typedef struct { float x, y, z; } Vec3;\nstatic int river;       /* 1 = LV: 属性25は流れる水で、地面として扱う(car_3EC と4輪の印に毎フレーム2を書く 0x23876)。drive_rail.h */\n"),
         ("return floorMode == 2 && floorOn[0]", "return river || (floorMode == 2 && floorOn[0]"), ("floorOn[3] == 2; }", "floorOn[3] == 2); }"),
         ("static void afterFall(Car *c);\nAPI int carFrame(", "static void afterFall(Car *c);\nstatic float floorPush[4][2];     /* drive_floor() */\nstatic void riverMove(Car *c);  /* drive_rail.h */\n"
          "static void floorMove(Car *c) { riverMove(c); if (floorMode != 2) return; for (int i = 0; i < 4; i++) { if (floorOn[i] == 2 && c->w[i].attr == 25) { c->pos.x += floorPush[i][0]; c->pos.z += floorPush[i][1]; } floorOn[i] = 0; } floorMode = 0; }\nAPI int carFrame("),
         ("    c->colPos = c->pos;             /* この後に動く床の移動量(car_3EC)が入る */\n", "    c->colPos = c->pos;\n    floorMove(c);                   /* 動く床の移動量(car_3EC) 0x23df3 */\n")]
WALL = [('#include "physics_ref.c"\n', ""), ("API void hitApply(", "static void hitApply("),
        ("typedef struct { int32_t minx, minz, nx, count; float size; const uint8_t *file; } Ikenai;\n", ""),
        ("typedef struct { float pad[2], x, z, r, top, bottom; } IkPole;\n", "typedef struct { float pad[2], x, z, r, top, bottom; } IkPole;\ntypedef struct { int32_t minx, minz, nx, count; float size; const IkWall *wall; const IkPole *pole; const uint16_t *grid, *list; } Ikenai;\n"),
        ("static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }\nstatic int rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }\n", ""),
        ("(off = rd32(k->file + rd32(k->file) + 4*idx)) == -1) return 0;", "(off = k->grid[idx]) == 0xffff) return 0;"),
        ("c = k->file + off; nw = rd16(c); np = rd16(c + 2); c += 4;", "c = k->list + 2*off; nw = c[0]; np = c[1]; c += 2;"),
        ("const uint8_t *c; const IkWall *list[16]", "const uint16_t *c; const IkWall *list[16]"),
        ("(const IkWall *)(const void *)(k->file + rd32(c + 4*i))", "k->wall + c[i]"), ("(const IkPole *)(const void *)(k->file + rd32(c + 4*(nw + i)))", "k->pole + c[nw + i]")]
def gen(src, dst, patch):
    s = open(os.path.join(R, "src/reference", src), encoding="utf-8").read()
    for a, b in patch: assert s.count(a) == 1, a; s = s.replace(a, b)
    s = f"/* GENERATED by tools/dc/gen_physics_col2.py from src/reference/{src} - do not edit */\n" + s
    p = os.path.join(R, "src/dc/viewer", dst); old = open(p, encoding="utf-8", newline="").read().replace("\r\n", "\n") if os.path.exists(p) else ""
    if s == old: print(dst, "is up to date"); return 0
    sys.stdout.writelines(difflib.unified_diff(old.splitlines(True), s.splitlines(True), dst + " now", dst + " generated", n=1))
    if WRITE: open(p, "w", encoding="utf-8", newline="\n").write(s); print(dst, "written")
    return 1
if sys.argv[1:] not in ([], ["--write"]): sys.exit(__doc__)
WRITE = sys.argv[1:] == ["--write"]; sys.stdout.reconfigure(encoding="utf-8")
n = gen("physics_ref.c", "physics_col2.c", PATCH + NORMAL + HOOK + FLOOR) + gen("hit_ref.c", "hit_gen.c", WALL) + gen("camera_ref.c", "camera_gen.c", WALL[:1])
if n and not WRITE: sys.exit("nothing written. A line with - that is missing in the generated text is a hand edit: move it into the lists of this script first, then --write")
