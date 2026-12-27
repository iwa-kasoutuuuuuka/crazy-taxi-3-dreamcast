"""measure_test.py   (WSL: python3, gcc)   the code of the measuring run: the C that writes it (cut out of src/dc/diag.c, with numbers of this test) against measure.py that reads it, and all old photos.
Needs the git history for the tables of the old versions. Prints OK or stops."""
import os, re, subprocess, sys, tempfile, io, contextlib, random
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..", ".."); sys.path.insert(0, HERE); import measure as M
src = open(os.path.join(ROOT, "src/dc/diag.c"), encoding="utf-8").read()
def part(a, b): i = src.index(a); return src[i:src.index(b, i)]
STUB = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define CT3_HOST
#include "diag.h"
#undef diag_test_disc
#include "measure_data.h"
#include "qr.h"
#define DIAG_PLACES 4
typedef struct { int late, dropped, failed, held; } sec_t; static sec_t cur = { 3, 0, 1, 2 };
static struct { int frames, slow; } sums[DIAG_PLACES];
static struct { int ms; } boot[1] = { { 1100 } }; static int nboot = 1, seq_speed = 3401, seek_ms = 15, seek_max = 16, m_ram = 2192 << 10, m_vram = 260 << 10;
static struct { int load, kb, longest; } m_leg[M_LEGS];
static struct { int n, late, cpumax, gpumax, err; uint32_t cpu, gpu; } m_got[M_SPOTS];
static int m_state = 3, m_cards = 1, m_blocks = 123, m_packs, m_secs = 130, m_burst[2] = { 203, 257 }, m_sound = 1023, m_jump, disc_errors, bad_files, no_mem;
volatile uint32_t pvr_kind[6]; static const char build[] = "Dec 25 2026 18:58:15";
static int vid_check_cable(void) { return 0; } static int flash_region = 1; static int ja_on(void) { return 1; } static void disc_fit(int *a, int *b, int *c) { *a = 3459; *b = 18; *c = 44; }
static int pvr_low, pvr_false, pvr_us; static struct { int n, low, soon, full, kb; } pvr_real;
"""
CHIP = r"""
/* a graphics chip for cache_test(): sorts every pixel, says 0x0200 above 170 triangles in a tile; way 1 also loses those above, way 3 never ends the 20th picture, way 4 cannot be read back */
enum { PVR_CMD_VERTEX, PVR_CMD_VERTEX_EOL, PVR_LIST_OP_POLY, PVR_LIST_TR_POLY = 2, PVR_LIST_PT_POLY = 4, PVR_CULLING_NONE = 0, PVR_CULLING_SMALL, PVR_CULLING_CW = 3, PVR_FB_ADDR = 0, PVR_OBJECT_CLIP };
typedef int pvr_dr_state_t; typedef struct { int flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t; typedef struct { uint32_t w[8]; } pvr_poly_hdr_t; typedef struct { struct { int culling; } gen; } pvr_poly_cxt_t; typedef struct { uint64_t rnd_last_time; } pvr_stats_t;
static uint16_t screen[2][640 * 480]; static int on_show, way, list_now, npic, nv_, nt; static pvr_vertex_t slot, vs[40000]; static struct { int a, tile, ok; } ts[40000]; static uint64_t clock_;
static struct { void (*gpu_idle)(void); } cb; static volatile int probing, probed;
static uint16_t *m_frame(void) { return screen[on_show]; } static uint32_t PVR_GET(int r) { return r ? 0x3f800000 : on_show; } static int cull_now; static uint64_t now_us(void) { return clock_ += 1000; } static void thd_pass(void) { } static void thd_sleep(int ms) { }
static void pvr_scene_begin(void) { nv_ = nt = 0; } static void pvr_dr_init(pvr_dr_state_t *d) { } static void pvr_list_begin(int l) { list_now = l; } static void pvr_list_finish(void) { } static void pvr_poly_cxt_col(pvr_poly_cxt_t *c, int l) { } static void pvr_poly_compile(void *h, pvr_poly_cxt_t *c) { cull_now = c->gen.culling; }
#define pvr_dr_target(d) ((void *)&slot)
static int strip_, nper[8]; static int pvr_get_stats(pvr_stats_t *p) { p->rnd_last_time = 4000000 + nt * 1000; return 0; }
static void pvr_dr_commit(void *p) {
    if(list_now != PVR_LIST_TR_POLY || slot.z < 1 || slot.z > 4) return;
    vs[nv_] = slot; strip_++; nv_++;
    if(strip_ > 2 && cull_now) { const pvr_vertex_t *a = vs + nv_ - 3; float d = (a[1].x - a->x) * (a[2].y - a->y) - (a[1].y - a->y) * (a[2].x - a->x); if(cull_now == 1 && d >= 1 || cull_now == 3 && d <= 0) { fprintf(stderr, "not culled\\n"); exit(1); } if(way == 1) probed++; }
    else if(strip_ > 2) { ts[nt].a = nv_ - 3; ts[nt].ok = 1; nt++; }
    if(slot.flags == PVR_CMD_VERTEX_EOL) strip_ = 0;
    slot.z = 0;
}
static void pvr_scene_finish(void) {
    uint16_t *o = screen[!on_show]; memset(nper, 0, sizeof(nper));
    if(++npic == 20 && way == 3) return;
    for(int i = 0; i < nt; i++) { const pvr_vertex_t *v = vs + ts[i].a; int t = ts[i].tile = ((int)v->x - 256) / 32 + ((int)v->y - 192) / 32 * 4;
        for(int j = 0; j < 3; j++) if(((int)v[j].x - 256) >> 4 != ((int)v->x - 256) >> 4 || ((int)v[j].y - 192) >> 4 != ((int)v->y - 192) >> 4) { fprintf(stderr, "a triangle leaves its quarter\n"); exit(1); }
        if(++nper[t] == 171) probed++; ts[i].ok = way != 1 || nper[t] <= 170; }
    for(int y = 192; y < 256; y++) for(int x = 256; x < 384; x++) {
        int L[600], n = 0; float c[3] = { 64, 96, 128 };
        for(int i = 0; i < nt; i++) if(ts[i].ok && ts[i].tile == (x - 256) / 32 + (y - 192) / 32 * 4) {
            const pvr_vertex_t *v = vs + ts[i].a; int s = 0;
            for(int j = 0; j < 3; j++) { const pvr_vertex_t *a = v + j, *b = v + (j + 1) % 3; float e = (b->x - a->x) * (y + .5f - a->y) - (b->y - a->y) * (x + .5f - a->x); s += e > 0 ? 1 : -1; }
            if(s == 3 || s == -3) { int k = n++; while(k && vs[ts[L[k - 1]].a].z > v->z) { L[k] = L[k - 1]; k--; } L[k] = i; }
        }
        for(int k = 0; k < n; k++) { uint32_t q = vs[ts[L[k]].a].argb; float a = (q >> 24) / 255.f; for(int j = 0; j < 3; j++) c[j] += ((q >> (16 - 8 * j) & 255) - c[j]) * a; }
        o[y * 640 + x] = way == 4 ? 0 : (int)c[0] >> 3 << 11 | (int)c[1] >> 2 << 5 | (int)c[2] >> 3;
    }
    on_show ^= 1;
}
"""
MAIN = r"""
int main(int c, char **v) {
    int full = c > 1 && atoi(v[1]) == 1, empty = c > 1 && atoi(v[1]) == 2;
    way = c > 1 ? atoi(v[1]) : 0; if(!empty) cache_test();
    pvr_kind[0] = 63; if(m_pvr_bad() != (way == 1 || way == 3)) { fprintf(stderr, "the red line, way %d\n", way); return 1; }        /* 0x0200 alone is no error, a wrong or unfinished picture is */
    pvr_kind[2] = 1; if(!m_pvr_bad()) return 1; pvr_kind[0] = pvr_kind[2] = 0;
    if(empty) { m_state = 2; m_collect(); return 0; }
    for(int i = 0; i < M_SPOTS; i++) { m_got[i].n = 90; m_got[i].late = full ? 90 : i % 4; m_got[i].cpu = 90 * 12000 + i * 9000; m_got[i].gpu = 90 * 11000; m_got[i].cpumax = full ? 99999 : 13000 + i * 100; m_got[i].gpumax = full ? 99999 : 12000; m_got[i].err = full ? 9999 : i == 7 ? 9 : 0; }
    for(int i = 0; i < M_LEGS; i++) { m_leg[i].load = 2520; m_leg[i].kb = 6688; m_leg[i].longest = 40; }
    for(int i = 0; i < M_TRIES; i++) for(int k = 0; k < T_COUNT; k++) { try_t *t = &t_got[i][k]; t->n = T_STEPS - T_SETTLE; t->gpu = t->n * 10900; t->gone = full ? 9999 : k == 2 ? 0 : t->n / 2; }
    pvr_kind[0] = 63; pvr_false = full ? 1 << 20 : 6016; pvr_low = pvr_false + 3; pvr_us = 7; m_vbuf = 880 << 10; m_opb = 43 << 10; pvr_real.n = 1; pvr_real.soon = 1; pvr_real.kb = 77;
    if(full) for(int i = 0; i < 6; i++) pvr_kind[i] = 2000000000;
    for(int i = 0; i < DIAG_PLACES; i++) { sums[i].frames = 3000 * i; sums[i].slow = i; }
    pvr_at[0] = (pvr_at_t){ "menu", 0, 0, 5, 12, 13, 2, 0, 0, 3, 0, 0, 0, 0 }; pvr_at[1] = (pvr_at_t){ "drive", 'x' | '2' << 8 | 'd' << 16, 0, 18, 40, 41, 2, -3200, 6400, 18, 0, 150, 190, 167 }; pvr_at[2] = (pvr_at_t){ "demo", 'l' | 'v' << 8, 4, 40, 1200, 1210, 9, 16000, -16000, 20, 0, 299, 600, 300 };
    for(int s = 0; s < 3; s++) { for(int i = 0; i < 90; i++) { ov_one[i].cpu = 12000 + s * 100; ov_one[i].disc = 100; ov_one[i].step = 2000; } if(s) { ov_one[89 * (s - 1)].cpu += 2000 * s + 90; ov_one[89 * (s - 1)].disc = 1500 * s; ov_one[89 * (s - 1)].step = 2500; } m_got[s].cpu = 90 * (12000 + s * 100); m_overs(s, 90); }
    if(full) for(int i = 0; i < 60; i++) disc_failed(0xffffff - i / 30, 300, 4000000000u, 7);
    else {                                          /* once; 7 times the same; 2 times a third; good ones between */
        disc_failed(45100, 1, 50, 2); disc_row[DISC_ROWS].cnt = 0;
        for(int i = 0; i < 7; i++) disc_failed(548245, 64, i == 3 ? 900 : 200, 3);
        disc_row[DISC_ROWS].cnt = 0; for(int i = 0; i < 2; i++) disc_failed(100000, 16, 70000, 6);
    }
    {   /* the lists of three tiles, blocks of 16 words: strips of 2 and 6 triangles, a link; single triangles 3 in one word; nothing */
        static uint32_t v[128]; pvr_at_t a = { 0 }; for(int i = 0; i < 128; i++) v[i] = 0xf0000000; v[16] = 0x3u << 25 | 5; v[17] = 0x3fu << 25 | 9; v[18] = 0xe0000000 | 100 << 2; v[100] = 1u << 25; v[32] = 4u << 29 | 2u << 25;
        tile_scan(v, NULL, 1, 0, 64, 3, &a); if(a.tile != 1 || a.tris != 9 || a.pcs != 3) { fprintf(stderr, "tile_scan %d %d %d\n", a.tile, a.tris, a.pcs); return 1; }
        /* the same with the triangles: a strip of 6 of two words a vertex more than x y z, culled one way; the first tile has 2 small ones that count and 1 that does not */
        static uint32_t p[400]; static const float X[8][2] = { { 0, 0 }, { 9, 0 }, { 0, 9 }, { 9, 9 }, { 0, 18 }, { 9, 18 }, { 0, 27 }, { 9, 27 } };
        for(int c = 0; c < 4; c++) { p[100] = p[200] = c << 27; for(int i = 0; i < 8; i++) for(int k = 0; k < 2; k++) { float f = X[i][k], g = f * .1f; memcpy(p + 103 + 5 * i + k, &f, 4); memcpy(p + 203 + 5 * i + k, &g, 4); }
            const int big = tile_kept(p + 100, 0x3fu << 25 | 2 << 21, 1), one = tile_kept(p + 100, 0x10u << 25 | 2 << 21, 1), tiny = tile_kept(p + 200, 0x3fu << 25 | 2 << 21, 1);
            if(big != (c == 3 ? 0 : 6) || one != (c != 3) || tiny != (c ? 0 : 6)) { fprintf(stderr, "tile_kept cull %d: %d %d %d\n", c, big, one, tiny); return 1; } }
        for(int i = 0; i < 128; i++) v[i] = 0xf0000000; v[0] = 0x3fu << 25 | 2 << 21 | 200; v[1] = 0x30u << 25 | 2 << 21 | 100; v[16] = 0x38u << 25 | 2 << 21 | 100; p[100] = p[200] = 1 << 27; memset(&a, 0, sizeof a);
        tile_scan(v, p, 1, 0, 64, 2, &a); if(a.tile != 1 || a.tris != 3 || a.pcs != 1) { fprintf(stderr, "tile_scan, culled ones: %d %d %d\n", a.tile, a.tris, a.pcs); return 1; }
        /* who fills a tile: the strip of 100 begins at byte 400, that of 200 at 800; the later mark of two at one place counts; what stands before every mark is unknown */
        p[100] = p[200] = 0; marks_t m = { 1, { ~0u, 300, ~0u, 400, 400, 500, ~0u, ~0u, ~0u, 900 }, 5000, -3000 }; int n[TILE_KINDS] = { 0 }; tile_who(v, p, 1, 0, &m, n);
        if(n[4] != 2 || n[5] != 6 || n[1] || n[0] || n[9]) { fprintf(stderr, "tile_who %d %d %d %d\\n", n[0], n[1], n[4], n[5]); return 1; }
        m.from[1] = m.from[3] = m.from[4] = m.from[5] = 700; memset(n, 0, sizeof n); tile_who(v, p, 1, 0, &m, n); if(n[0] != 2 || n[5] != 6) return 1;
        if(!full) { int c1[TILE_KINDS] = { 0, 0, 0, 0, 0, 120, 0, 8, 60 }, c2[TILE_KINDS] = { 0, 0, 0, 0, 0, 10, 0, 252 }; const uint32_t ac = 'a' | 'c' << 8;
            site_add(c2, ac, 10700, 11900); site_add(c1, ac, 8200, -7400); c1[5] = 160; site_add(c1, ac, 8000, -7300); c1[5] = 100; site_add(c1, ac, 8300, -7300); site_add(c1, 'l' | 'v' << 8, 8300, -7300);
            if(nsite != 3 || site[1].secs != 3 || site[1].n != 160 || site[1].x != 8000) return 1; }
        else for(int i = 0; i < 40; i++) { int c1[TILE_KINDS] = { 0 }; c1[i % 10] = 9999; site_add(c1, 'l' | 'v' << 8, 99999, -99999); }
    }
    m_collect(); fprintf(stderr, "%d letters, %d squares\n", m_len, qr_make(m_code, m_len, 13)); return 0;
}
"""
c = STUB + "typedef struct { struct { uint64_t total; } cpu_time; } kthread_t;\n#define irq_disable_scoped()\n" + part("#define PVR_AT 12", "static int played;") + part("#define T_STEPS", "static int t_at[M_TRIES]") + "static int t_at[M_TRIES], m_vbuf, m_opb;\n" + part("enum { TILE_KINDS", "static struct { uint32_t at; int n, low, full; } sw;") + part("static int tile_kept(", "void diag_mark_car(") + part("/* the triangles of one tile that the chip keeps, by kind", "static volatile int probing") + part("#define DISC_ROWS", "void diag_disc") + part("static int pvr_nth(int k)", "/* ----") + "#define M_STEPS 110\n#define M_SETTLE 20\n" + part("#define M_OVERS", "/* After the places of some") + CHIP + part("#define C_KINDS 3", "static int m_say(") + part("/* Bits, packed:", "static void m_page(void)") + MAIN
def old_table(rev):                          # a worktree made by git for Windows is known only to that one
    w = subprocess.run(["wslpath", "-w", ROOT], capture_output=True, text=True).stdout.strip()
    for g in (["git.exe", "-C", w], ["git", "-c", "safe.directory=*", "-C", ROOT]):
        try: return subprocess.run(g + ["show", rev + ":src/dc/measure_data.h"], capture_output=True, encoding="utf-8", check=True).stdout
        except (OSError, subprocess.CalledProcessError): pass
    sys.exit("no git history for " + rev)
def report(t, table):
    o = io.StringIO()
    with contextlib.redirect_stdout(o): M.report(t, table)
    return o.getvalue()
with tempfile.TemporaryDirectory() as d:
    open(d + "/t.c", "w").write(c); inc = os.path.join(ROOT, "src/dc")
    subprocess.run(["gcc", "-O1", "-w", "-fsanitize=undefined,address", "-I" + inc, d + "/t.c", inc + "/qr.c", "-lm", "-o", d + "/t"], check=True)
    out = {}
    for k in "01234":
        r = subprocess.run([d + "/t", k], capture_output=True, text=True, check=True); assert "runtime error" not in r.stderr, r.stderr
        out[k] = re.search(r"CT3M\w+", r.stdout)[0]; print("way", k, len(out[k]), "letters", r.stderr.strip())
        if k != "2": assert r.stderr.strip().endswith(" 69 squares"), "no longer version 13"
    tested, ident, legs, _ = M.table(); a = M.decode(out["0"], legs, tested)
    assert a["id"] == ident and [s[4] - 1 for l in a["spots"] for s in l] == [i % 4 for i in range(sum(l[1] for l in legs))]
    assert a["pvr"] == [63, 0, 0, 0, 0, 0] and a["false"] == 6016 and a["left"] == 11 and a["us"] == 7 and a["real3"] == [0, 1, 0, 77] and a["vbuf"] == 880 << 10 and a["opb"] == 43 << 10
    assert a["at"] == [(0, 5, 0, 5, 12, 0, 0, 3, 0, 0, 0), (4, 2, 2, 40, 1020, 16000, -16000, 20, 299, 511, 255), (0, 1, 19, 18, 40, -3200, 6400, 18, 150, 190, 167)], a["at"]
    assert a["over"] == [[3, 4, 3, 2.5], [2, 2, 1.5, 2.5]], a["over"]
    assert [M.decode(out[k], legs, tested)["verdict"] for k in "01234"] == [2, 5, 0, 1, 4]
    assert a["sites"] == [[3, 5, 160, 8, 228, 1, 7936, -7424], [1, 7, 252, 5, 260, 1, 10496, 11776], [1, 5, 100, 8, 168, 2, 8192, -7424]], a["sites"]; assert len(M.decode(out["1"], legs, tested)["sites"]) == M.SITES and M.decode(out["2"], legs, tested)["sites"] == []
    for k, say in (("0", "| **街(木の葉、ガラス、柵など)** | 約 160 | 煙と炎 | 約 228 | AC | 7936、-7424 | 3 |"), ("2", "記録なし"), ("0", "絵は1画素も変わらない"), ("1", "0200 が出た絵は、正しくない"), ("2", "試験はしていない"), ("3", "絵が 0.3 秒で終わらず"), ("4", "判定できない。**")): assert say in report(out[k], M.DATA), k
    assert [p[1:] for p in a["play"]] == [(0, 0), (2944, 1), (5888, 2), (8960, 3)], a["play"]
    assert a["tries"] == [] and "isp" not in a and a["rows"] == [(1, 2, 45100, 1, 0), (7, 3, 548245, 64, 4)], a["rows"]
    names = re.findall(r'"([^"]*)"', part("static const char *const ERR_STAGE[]", ";")); assert len(names) == len(M.STAGE)
    q = report(out["0"], M.DATA); assert "0200 の試験" not in q and "| ほかで一番多い所 | 7 | そのほか(3) | 548245 | 64 | 0.8〜1.6 ms |" in q and "| 初めの所 | 1 | ディスクが替わった(2) | 45100 | 1 |" in q and "| 10、7 | 190 | 167 |" in q and "2-D" in q and "| 3 枚 |" in q; report(out["1"], M.DATA); report(out["2"], M.DATA)
    if "-v" in sys.argv: print(q)
    # old photos: the letters in the documents, the table of their version
    for doc, rev, want in (("CONSOLE10.md", None, ("SA 1", "14.74", "93 秒")), ("CONSOLE13.md", "487f598", ("15.30", "0〜8%", "6016 前後", "入れ替えると CPU -0.04 ms", "何も描かない | 0.45")), ("CONSOLE14.md", "31e5d37", ("14.40", "消えた", "408", "54(0.62%)")), ("CONSOLE15.md", "console-test-15", ("14.33", "207", "ディスク 7", "タイル全体の四角(1つ = 三角形2枚) | 176 | 21 |")), ("CONSOLE16.md", "console-test-16", ("14.40", "195", "描画 488", "約 312")), ("CONSOLE17.md", "console-test-17", ("14.33", "1画素も変わらない", "描画 2", "171")), ("CONSOLE18.md", "console-test-18", ("14.43", "1画素も変わらない", "描画 5", "街(木の葉", "4864、-3840"))):
        t = max(re.findall(r"CT3M[0-9A-Z]{60,}", open(os.path.join(ROOT, "docs", doc), encoding="utf-8").read()), key=len); ok = 0
        for r in [rev] if rev else ["701bd06", "97f9a8e", "1ae3222"]:
            s = old_table(r); open(d + "/h", "w", encoding="utf-8").write(s)
            try: q = report(t, d + "/h")
            except (AssertionError, ValueError): continue
            if "予測の表が" not in q: ok = 1; break
        assert ok and all(w in q for w in want), (doc, [w for w in want if w not in q]); open(d + "/" + doc, "w").write(q); print(doc, "read with the table of", r)
        if "--keep" in sys.argv: open(sys.argv[sys.argv.index("--keep") + 1] + "/" + doc + ".txt", "w", encoding="utf-8").write(q)
print("OK")
