"""src の写しに、動く物の明かりと霧を入れる。usage: patch_src.py SRC(写し)。light.c/.h と light_ref.h は先に置く"""
import sys
S = sys.argv[1]
def edit(f, *p):
    s = open(S + "/dc/" + f, encoding="utf-8", newline="").read(); crlf = "\r\n" in s; s = s.replace("\r\n", "\n")
    for a, b in p:
        a, b = (a, b) if isinstance(a, tuple) else ((a,), (b,)); k = [i for i, x in enumerate(a) if s.count(x) == 1]     # several forms: before and after the faster loops of the vertex work
        assert len(k) == 1, (f, a[0][:90], [s.count(x) for x in a]); s = s.replace(a[k[0]], b[k[0]])
    open(S + "/dc/" + f, "w", encoding="utf-8", newline="").write(s.replace("\n", "\r\n") if crlf else s)
TA = "h[4] = h[5] = h[6] = h[7] = 0;"
MIX = ("static uint32_t mixc(uint32_t a, uint32_t b, float t) {\n    uint32_t r = 0;\n", "static uint32_t mixc(uint32_t a, uint32_t b, float t) {\n    uint32_t r = 0;\n    if(lit) { float x, y; memcpy(&x, &a, 4); memcpy(&y, &b, 4); x += (y - x) * t; memcpy(&r, &x, 4); return r; }\n")
edit("render_opt/ctpack2.h",
  ("typedef struct {                        /* 32 B = one cache line */", "#define CTPK2_LIT       16u             /* moving things: the light of the place acts on it. In the file only a mark */\n#define CTPK2_HUE       32u             /* set by cd_light_chunk(): argb of the vertices is a float brightness, the colour is tri_ratio << 16 | reserved */\ntypedef struct {                        /* 32 B = one cache line */"))
edit("ctpack.h", ("#define CTPK_MESH_TWO_SIDED 1u ", "#define CTPK_MESH_LIT 2u                /* moving things: the light of the place acts on it (light.h) */\n#define CTPK_MESH_TWO_SIDED 1u "), ("    uint32_t flags, reserved;\n} ctpk_mesh_t;", "    uint32_t flags, reserved;           /* flags 1 two-sided, 2 lit; reserved: colour of a lit mesh, set by cd_ready_chunk() */\n} ctpk_mesh_t;"))
edit("render_opt/citydraw.h", ("/* per frame: camera (unit vectors", "/* once, after cd_fix_chunk(), for things that move: meshes marked CTPK2_LIT get the light of the place (light.h) */\nvoid cd_light_chunk(void *chunk);\nextern float cd_detail_far;                             /* second textures (blend 2 * layer * picture) are drawn up to here, < 0 = none */\n\n/* per frame: camera (unit vectors"))
edit("render_opt/citydraw.c",
  ('#include "citydraw.h"\n', '#include "citydraw.h"\n#include "light.h"\n'),
  ("static uint32_t last_hdr[3];\n", "static uint32_t last_hdr[4];\nstatic int lit, odd;                     /* the vertices of this mesh have a brightness instead of a colour; or many hues: the light is multiplied into every vertex */\n"),
  ("void cd_begin(const float e[3]", """void cd_light_chunk(void *chunk) {
    ctpk2_chunk_t *c = chunk;
    ctpk2_mesh_t *m = (ctpk2_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++) if((m->flags & (CTPK2_LIT | CTPK2_HUE)) == CTPK2_LIT) {
        const ctpk2_cluster_t *k = (const ctpk2_cluster_t *)((const uint8_t *)c + c->cluster_offset) + m->first_cluster;
        ctpk2_vertex_t *v = (ctpk2_vertex_t *)((uint8_t *)c + c->vertex_offset) + m->first_vertex;
        int n = 0;
        for(int j = 0; j < m->cluster_count; j++) n += k[j].vertex_count;
        uint32_t hue = li_convert(&v->argb, n, sizeof(*v));
        if(hue) { m->tri_ratio = hue >> 16; m->reserved = hue; m->flags |= CTPK2_HUE; }
    }
}

void cd_begin(const float e[3]"""),
  ("    if(last_hdr[0] == isp && last_hdr[1] == m->tsp && last_hdr[2] == tcw) return;\n    last_hdr[0] = isp; last_hdr[1] = m->tsp; last_hdr[2] = tcw;\n",
   "    uint32_t hue = m->flags & CTPK2_HUE ? (uint32_t)m->tri_ratio << 16 | m->reserved : 0;\n    lit = hue != 0; odd = li_on && (m->flags & (CTPK2_LIT | CTPK2_HUE)) == CTPK2_LIT;\n    if(last_hdr[0] == isp && last_hdr[1] == m->tsp && last_hdr[2] == tcw && last_hdr[3] == hue) return;\n    last_hdr[0] = isp; last_hdr[1] = m->tsp; last_hdr[2] = tcw; last_hdr[3] = hue;\n"),
  ("h[2] = m->tsp; h[3] = tcw;\n    " + TA, "h[2] = li_tsp(m->tsp); h[3] = tcw;\n    if(hue) { h[0] |= 0x20; li_face(h, hue, NULL); } else " + TA),
  (("cd_stat.tris += (int)(((uint32_t)(cd_stat.sent - sent0) * m->tri_ratio) >> 16);", "ntri += (int)(((uint32_t)(sent - sent0) * m->tri_ratio) >> 16);"),
   ("cd_stat.tris += (int)(((uint32_t)(cd_stat.sent - sent0) * (lit ? 0xa000u : m->tri_ratio)) >> 16);", "ntri += (int)(((uint32_t)(sent - sent0) * (lit ? 0xa000u : m->tri_ratio)) >> 16);")),
  ("#define MAX_CHUNKS 1024\n", "#define MAX_CHUNKS 1024\n#define DETAIL     (2u << 3 | 2u)        /* both blend factors \"other colour\" = 2 * layer * picture: second textures (tools/look/convert_fix.py), neutral on average, so only drawn near by */\nfloat cd_detail_far = 900.0f;                           /* viewer.c makes it shorter while the graphics chip is busy */\n"),
  ("classify(m->center, m->radius, s, small, far_dist), sent0", "classify(m->center, m->radius, s, small, (m->tsp >> 26) == DETAIL && far_dist > cd_detail_far ? (cd_detail_far < 0 ? -1e6f : cd_detail_far) : far_dist), sent0"),
  ("t[k].c = p->argb;", "t[k].c = odd ? li_mul(p->argb) : p->argb;"),
  (("            if(g == NEAR) slow(", "            if(g == NEAR) { cd_stat.sent = sent; slow("), ("            if(g == NEAR || odd) slow(", "            if(g == NEAR || odd) { cd_stat.sent = sent; slow(")),
  ("    c->magic = CTPK_READY_MAGIC;\n", """    v -= c->vertex_count;
    ctpk_mesh_t *m = (ctpk_mesh_t *)(c + 1);
    for(int i = 0; i < c->mesh_count; i++, m++) m->reserved = m->flags & CTPK_MESH_LIT ? li_convert(&v[m->first_vertex].alpha, m->vertex_count, sizeof(*v)) : 0;
    c->magic = CTPK_READY_MAGIC;
"""), MIX)
edit("scenery.c", ('#include "scenery.h"\n', '#include "scenery.h"\n#include "light.h"\n'), ("    h[2] = tsp; h[3] = h3;", "    h[2] = back ? tsp : li_tsp(tsp); h[3] = h3;"))
edit("viewer/viewer.c",
  ("static uint32_t last_head[3];", "static uint32_t last_head[4];"),
  ("ttcw[i] = cd_tcw(&ttex[i], ttx[i]);\n", "ttcw[i] = cd_tcw(&ttex[i], ttx[i]);\n            for(int i = 0; ok && i < ntcar; i++) cd_light_chunk((uint8_t *)tcar + tdir[i].offset);\n"),
  ('#include "scenery.h"\n', '#include "scenery.h"\n#include "light.h"\n'),
  (" && cd_fix_chunk(cchunk[i], cdir[i].size, ctex, ctx);", " && cd_fix_chunk(cchunk[i], cdir[i].size, ctex, ctx);\n        for(int i = 0; ok && i < ncar; i++) cd_light_chunk(cchunk[i]);"),
  ("static uint32_t argbx(const ctpk_vertex_t *v) {\n    uint32_t c = argb(v);\n    if(!mul_on) return c;", "static int lit, odd;                                    /* this mesh has a brightness instead of a colour, or many hues: light.h */\nstatic uint32_t argbx(const ctpk_vertex_t *v) {\n    uint32_t c = argb(v);\n    if(odd) c = li_mul(c);\n    if(!mul_on || lit) return c;"),
  MIX,
  ("    if(last_head[0] == h1 && last_head[1] == tsp && last_head[2] == h3) return;\n    last_head[0] = h1;", "    lit = m->reserved != 0;\n    if(last_head[0] == h1 && last_head[1] == tsp && last_head[2] == h3 && last_head[3] == m->reserved && !(lit && mul_on)) return;\n    last_head[0] = lit && mul_on ? 0 : h1; last_head[3] = m->reserved;"),
  ("    h[0] = 0x80840000u | lists[m->list] << 24 | (t ? 8 : 0) | 2; h[1] = h1; h[2] = tsp; h[3] = h3;\n    " + TA, "    h[0] = 0x80840000u | lists[m->list] << 24 | (t ? 8 : 0) | 2; h[1] = h1; h[2] = li_tsp(tsp); h[3] = h3;\n    if(lit) { h[0] |= 0x20; li_face(h, m->reserved, mul_on ? mul_c : NULL); } else " + TA),
  ("    if(!mul_on && draw_direct(c, m)) return;", "    odd = li_on && (m->flags & CTPK_MESH_LIT) && !m->reserved;\n    if((!mul_on || m->reserved) && !odd && draw_direct(c, m)) return;"),
  ("        int pend = stream();\n", """        {                                               /* second textures only while the chip has time for them: at the measured 13.5 ms they get less room, below 12 more again.  Below 0 = none at all, for 5 s: large meshes always reach the camera */
            pvr_stats_t st;
            pvr_get_stats(&st);
            if(st.rnd_last_time > 13500000u) cd_detail_far = cd_detail_far > 60.0f ? cd_detail_far - 60.0f : -1200.0f; else if(st.rnd_last_time < 12000000u && cd_detail_far < 900.0f) cd_detail_far += 4.0f;
        }
        if(mode == 0 && !cx_own()) {                    /* how far to look. In the outer part of LV the original sees further than in town (0x2C100, docs/LOOK.md) */
            static float room = 6000.0f;                /* gets smaller while the vertex buffer is nearly full, so that nothing is left out */
            float want = hd.draw_distance;
            if(ci == 1) {
                float dx = eye[0] + 165.0f, dz = eye[2] + 3015.0f, d = fsqrt(dx * dx + dz * dz);
                want = d < 5000.0f ? 4000.0f : d < 7000.0f ? d - 1000.0f : 6000.0f;
            }
            if(sent > 29500) { room = (room < want ? room : want) - 150.0f; if(room < 3000.0f) room = 3000.0f; } else if(sent < 26500 && room < 6000.0f) room += 15.0f;
            far_dist = room < want ? room : want;
        }
        int pend = stream();
"""),
  ("have_game = 1; night = 0; }", "have_game = 1; night = 0x1803990u >> cx_stage(cx_now)->stage & 1; }     /* head lamps burn in 1-E 1-H 1-I 1-L 2-A 2-B 3-B S-S: 0x1C2350, 0x1C2354 + 48 * stage */"),
  ("    PVR_SET(0x11c, hd.pt_alpha_ref);\n", "    PVR_SET(0x11c, hd.pt_alpha_ref);\n    li_open(cx_own() ? cx_stage(cx_now)->file : name);\n"),
  ("        cd_begin(eye, fwd, rgt, upv, far_dist);\n        cd_collect(dir, hd.chunk_count, ready_chunk);\n        if(mode == 0 && play.ride)", "        cd_begin(eye, fwd, rgt, upv, far_dist);\n        cd_collect(dir, hd.chunk_count, ready_chunk);\n        { float tp[3], tr[3][3]; if(mode == 0) { drive_pose(tp, tr); li_at(tp); } else li_at(eye); }\n        if(mode == 0 && play.ride)"))
edit("viewer/Makefile", ("citydraw.o drive.o", "citydraw.o light.o drive.o"), ("chars.o: chars.h ctpack.h\n", "chars.o: chars.h ctpack.h\nlight.o citydraw.o viewer.o scenery.o: light.h\nlight.o: light_ref.h\n"))
print("ok")
