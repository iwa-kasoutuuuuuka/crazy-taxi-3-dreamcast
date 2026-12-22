"""Makes a viewer that uses citydraw.c from src/dc/viewer/viewer.c (which is not changed).  Stops if a piece of the source is not found.
usage: patch_viewer.py IN.c OUT.c [--old | --indexed] [--bench]
  --old      keep the original drawing (to compare);  --indexed  original drawing, but transform-and-send through the index list without a scratch buffer
  --bench    replaces the drive by fixed cameras along the route; each waits for the disc, then 'BENCH' lines give averages"""
import sys, re
a = sys.argv[1:]; s = open(a[0], encoding="utf-8", newline="").read().replace("\r\n", "\n"); new = "--old" not in a and "--indexed" not in a
def rep(x, y, n=1):
    global s
    assert s.count(x) >= 1 and (n is None or s.count(x) == n), f"{s.count(x)} matches: {x[:70]}"; s = s.replace(x, y)
def cut(x, y, z):
    global s
    i = s.index(x); j = s.index(y, i); s = s[:i] + z + s[j:]
if "--old" not in a:                       # meshes of version 1 packs (driver, other cars ...): transform and send in one pass unless the sphere touches the near plane
    rep("static void draw_mesh(const ctpk_chunk_t *c, const ctpk_mesh_t *m) {", '''static int draw_direct(const ctpk_chunk_t *c, const ctpk_mesh_t *m) {
    float x = m->center[0], y = m->center[1], z = m->center[2], w = 1.0f;
    mat_trans_nodiv(x, y, z, w);
    if(!(w - m->radius * cur_scale > NEAR_W)) return 0;
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index, *end = ix + m->index_count;
    float us = m->u_scale, vs = m->v_scale, zk = 1.0f + m->z_bias * 0.0004f;
    send_header(m); tris += m->triangle_count; sent += m->index_count;
    for(; ix < end; ix++) {
        const ctpk_vertex_t *v = &vb[*ix & CTPK_INDEX_MASK];
        x = v->x; y = v->y; z = v->z; w = 1.0f;
        mat_trans_nodiv(x, y, z, w);
        float q = frsqrt(w * w);
        pvr_vertex_t *o = (pvr_vertex_t *)pvr_dr_target(dr);
        o->flags = (*ix & CTPK_STRIP_END) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX; o->x = x * q; o->y = y * q; o->z = q * zk; o->u = v->u * us; o->v = v->v * vs; o->argb = argb(v);
        pvr_dr_commit(o);
    }
    return 1;
}

static void draw_mesh(const ctpk_chunk_t *c, const ctpk_mesh_t *m) {
    if(draw_direct(c, m)) return;''')
    rep("    mat_load(&m);\n}", "    mat_load(&m);\n    cur_scale = s * fsqrt(dot(rot[0], rot[0]));\n}"); rep("/* world = v * scale * rot + pos (row vectors) */", "static float cur_scale;                                 /* chunk units -> world of the loaded matrix */\n/* world = v * scale * rot + pos (row vectors) */")
if new:
    rep('#include "ctpack.h"\n', '#include "citydraw.h"\n')
    rep("KOS_INIT_FLAGS(INIT_DEFAULT);\n", "KOS_INIT_FLAGS(INIT_DEFAULT);\n\n/* shared with citydraw.c */\n#define sent    cd_stat.sent\n#define dropped cd_stat.dropped\n#define tris    cd_stat.tris\n#define dr      cd_dr\n#define cull_mode cd_cull\n")
    s = re.sub(r"(#define CAP_OP +)\d+", r"\g<1>32000", s); s = re.sub(r"(#define CAP_PT +)\d+", r"\g<1>36000", s); s = re.sub(r"(#define CAP_TR +)\d+", r"\g<1>38500", s)
    rep("static int cull_mode = 3, sent, dropped, tris, failed_reads;", "static int failed_reads;"); rep("static pvr_dr_state_t dr;\n", "")
    s = re.sub(r"typedef struct \{ uint16_t chunk, mesh; \} vis_t;\n", "", s); s = re.sub(r"#define MAX_VIS .*\n", "", s); s = re.sub(r"static vis_t vis.*\nstatic int nvis.*\n", "", s)
    for f in ("static int load_car(", "static int load_city("): i = s.index("CTPK_VERSION", s.index(f)); s = s[:i] + "CTPK2_VERSION" + s[i + 12:]
    rep("((ctpk_chunk_t *)slot[c].data)->magic == CTPK_CHUNK_MAGIC", "cd_fix_chunk(slot[c].data, dir[c].size, tex, txaddr)")
    rep("read_at(cdir[i].offset, cchunk[i], cdir[i].size);", "read_at(cdir[i].offset, cchunk[i], cdir[i].size) && cd_fix_chunk(cchunk[i], cdir[i].size, ctex, ctx);")
    cut("static int sphere_visible(", "static float cur_scale;", "static const void *ready_chunk(int i) { return slot[i].state == 2 ? slot[i].data : NULL; }\n\n")
    cut("        const ctpk_chunk_t *c = (const ctpk_chunk_t *)cchunk[i];\n", "        const float *g = cdir[i].origin;\n", "")
    cut("        load_matrix(rot, p, cdir[i].scale);\n", "    }\n}\n", "        cd_draw_chunk(cchunk[i], l, rot, p, cdir[i].scale, CAP_HARD);\n")
    cut("static void draw_list(int l, int cap) {", "/* ---------------------------------------------------------------- HUD */", "")
    rep("        sent = dropped = tris = 0;\n        collect();\n", "        cd_begin(eye, fwd, rgt, upv, far_dist);\n        cd_collect(dir, hd.chunk_count, ready_chunk);\n")
    s = re.sub(r"\bdraw_list\(", "cd_draw_city(", s)
if "--bench" in a:
    rep("/* ---------------------------------------------------------------- main */\n", '''/* ---------------------------------------------------------------- main */
#ifndef BENCH_SHOTS
#define BENCH_SHOTS 24
#endif
#ifndef BENCH_FRAMES
#define BENCH_FRAMES 60
#endif
''')
    rep("    mode = have_car && load_collision(city[ci]) ? 0 : 1;\n    preload();\n    if(mode == 0) start_car(0, cam);\n", "    mode = 1; (void)load_collision; (void)have_car; int shot = -1, left = 0; uint32_t bmax = 0;\n")
    cut("        if(mode == 0) {\n            float p[3], r[3][3];\n            int st", "        { const float up[3]", '''        if(!left) {
            if(shot >= 0) {
                printf("BENCH %s %d cpu_us %d sent %d tri %d drop %d", city[ci], shot, (int)(cpu / BENCH_FRAMES), sent, tris, dropped);
''' + ('''                printf(" ch %d mesh %d/%d cl %d/%d hdr %d slow %d", cd_stat.chunks, cd_stat.meshes_in, cd_stat.meshes, cd_stat.drawn, cd_stat.clusters, cd_stat.headers, cd_stat.slow);
''' if new else "") + '''                printf(" res %lu\\n", (unsigned long)resident);
                if(cpu / BENCH_FRAMES > bmax) bmax = cpu / BENCH_FRAMES;
            }
            if(++shot == BENCH_SHOTS) { printf("BENCHEND %s max_us %d\\n", city[ci], (int)bmax); pvr_wait_ready(); ci = (ci + 1) % 3; if(ci == 0) for(;;) thd_sleep(1000); if(!load_city(city[ci])) return 1; shot = 0; bmax = 0; }
            int k = (int)((long)shot * (npath - 2) / (BENCH_SHOTS - 1));
            for(int i = 0; i < 3; i++) fwd[i] = path[k + 1][i] - path[k][i];
            norm(fwd);
            for(int i = 0; i < 3; i++) eye[i] = path[k][i] - fwd[i] * 62.0f + (i == 1 ? 27.0f : 0.0f);
            fwd[1] -= 0.14f; norm(fwd);
            for(int i = 0; i < 40000 && (stream() || io_chunk >= 0); i++) { thd_sleep(1); if(i % 300 == 299) printf("wait %d res %lu fail %d io %d\\n", i, (unsigned long)resident, failed_reads, io_chunk); }
            left = BENCH_FRAMES; cpu = 0;
        }
        left--; (void)acc; (void)yaw; (void)stuck; (void)resets; (void)steps; (void)demo; (void)seg; (void)t; (void)frame; (void)posed;
''')
    rep("rep = now; f0 = frame; cpu = 0; worst = 0;", "rep = now; f0 = frame; worst = 0;"); s = re.sub(r'\n            printf\("CT3DC: %s verts %d worst.*?;\n', "\n", s, flags=re.S)
open(a[1], "w", encoding="utf-8", newline="\n").write(s)
