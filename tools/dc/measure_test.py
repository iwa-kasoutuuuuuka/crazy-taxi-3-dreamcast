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
MAIN = r"""
int main(int c, char **v) {
    int full = c > 1 && atoi(v[1]) == 1, empty = c > 1 && atoi(v[1]) == 2;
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
        tile_scan(v, 0, 64, 3, &a); if(a.tile != 1 || a.tris != 9 || a.pcs != 3) { fprintf(stderr, "tile_scan %d %d %d\n", a.tile, a.tris, a.pcs); return 1; }
    }
    m_collect(); fprintf(stderr, "%d letters, %d squares\n", m_len, qr_make(m_code, m_len, 13)); return 0;
}
"""
c = STUB + "typedef struct { struct { uint64_t total; } cpu_time; } kthread_t;\n#define irq_disable_scoped()\n" + part("#define PVR_AT 12", "static int played;") + part("#define T_STEPS", "static int t_at[M_TRIES]") + "static int t_at[M_TRIES], m_vbuf, m_opb;\n" + part("static __attribute__((noinline)) void tile_scan", "int diag_pvr_err") + part("#define DISC_ROWS", "void diag_disc") + part("static int pvr_nth(int k)", "/* ----") + "#define M_STEPS 110\n#define M_SETTLE 20\n" + part("#define M_OVERS", "/* After the places of some") + part("/* Bits, packed:", "static void m_page(void)") + MAIN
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
    for k in "012":
        r = subprocess.run([d + "/t", k], capture_output=True, text=True, check=True); assert "runtime error" not in r.stderr, r.stderr
        out[k] = re.search(r"CT3M\w+", r.stdout)[0]; print("way", k, len(out[k]), "letters", r.stderr.strip())
        if k != "2": assert r.stderr.strip().endswith(" 69 squares"), "no longer version 13"
    tested, ident, legs, _ = M.table(); a = M.decode(out["0"], legs, tested)
    assert a["id"] == ident and [s[4] - 1 for l in a["spots"] for s in l] == [i % 4 for i in range(sum(l[1] for l in legs))]
    assert a["pvr"] == [63, 0, 0, 0, 0, 0] and a["false"] == 6016 and a["left"] == 11 and a["us"] == 7 and a["real3"] == [0, 1, 0, 77] and a["vbuf"] == 880 << 10 and a["opb"] == 43 << 10
    assert a["at"] == [(0, 5, 0, 5, 12, 0, 0, 3, 0, 0, 0), (4, 2, 2, 40, 1020, 16000, -16000, 20, 299, 511, 255), (0, 1, 19, 18, 40, -3200, 6400, 18, 150, 190, 167)], a["at"]
    assert a["over"] == [[3, 4, 3, 2.5], [2, 2, 1.5, 2.5]], a["over"]
    assert [p[1:] for p in a["play"]] == [(0, 0), (2944, 1), (5888, 2), (8960, 3)], a["play"]
    assert a["tries"] == [] and "isp" not in a and a["rows"] == [(1, 2, 45100, 1, 0), (7, 3, 548245, 64, 4)], a["rows"]
    names = re.findall(r'"([^"]*)"', part("static const char *const ERR_STAGE[]", ";")); assert len(names) == len(M.STAGE)
    q = report(out["0"], M.DATA); assert "0200 の試験" not in q and "| ほかで一番多い所 | 7 | そのほか(3) | 548245 | 64 | 0.8〜1.6 ms |" in q and "| 初めの所 | 1 | ディスクが替わった(2) | 45100 | 1 |" in q and "| 10、7 | 190 | 167 |" in q and "2-D" in q and "| 3 枚 |" in q; report(out["1"], M.DATA); report(out["2"], M.DATA)
    if "-v" in sys.argv: print(q)
    # old photos: the letters in the documents, the table of their version
    for doc, rev, want in (("CONSOLE10.md", None, ("SA 1", "14.74", "93 秒")), ("CONSOLE13.md", "487f598", ("15.30", "0〜8%", "6016 前後", "入れ替えると CPU -0.04 ms", "何も描かない | 0.45")), ("CONSOLE14.md", "31e5d37", ("14.40", "消えた", "408", "54(0.62%)")), ("CONSOLE15.md", "console-test-15", ("14.33", "207", "ディスク 7", "タイル全体の四角(1つ = 三角形2枚) | 192 | 20 |")), ("CONSOLE16.md", "console-test-16", ("14.40", "195", "描画 488", "約 312"))):
        t = max(re.findall(r"CT3M[0-9A-Z]{60,}", open(os.path.join(ROOT, "docs", doc), encoding="utf-8").read()), key=len); ok = 0
        for r in [rev] if rev else ["701bd06", "97f9a8e", "1ae3222"]:
            s = old_table(r); open(d + "/h", "w", encoding="utf-8").write(s)
            try: q = report(t, d + "/h")
            except (AssertionError, ValueError): continue
            if "予測の表が" not in q: ok = 1; break
        assert ok and all(w in q for w in want), (doc, [w for w in want if w not in q]); open(d + "/" + doc, "w").write(q); print(doc, "read with the table of", r)
        if "--keep" in sys.argv: open(sys.argv[sys.argv.index("--keep") + 1] + "/" + doc + ".txt", "w", encoding="utf-8").write(q)
print("OK")
