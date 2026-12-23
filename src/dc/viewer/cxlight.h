/* cxlight.h - the flickering point light in the ring of fire of 1-H (0x330A0, 0x333A0; docs/CRAZYX2.md).  Included by viewer.c only.
 * Added to the vertex colours of the course, as the original's lighting per vertex does: 435 vertices within 400 units, constant attenuation. */
#include "cxlight_tab.h"
#define CXL_ROWS ((int)(sizeof(cxl_row) / sizeof(cxl_row[0])))
static struct { uint32_t seed; int t, n; float amb[3], dif[3]; uint32_t base[CXL_ROWS], last[CXL_ROWS]; } cxl;
static int cxl_rnd(void) { cxl.seed = cxl.seed * 214013u + 2531011u; return (int)(cxl.seed >> 16 & 0x7fff); }

static void cxl_start(uint32_t seed) {                  /* once per round; the colour differs a little every time */
    static const float a[3] = { .08f, .04f, .01f }, ar[3] = { .02f, .02f, .01f }, d[3] = { .8f, .4f, .1f }, vary[3] = { .2f, .2f, .1f };
    cxl.seed = seed; cxl.t = 0; cxl.n = cxl_rnd() % 15 + 15;
    for(int i = 0; i < 3; i++) cxl.amb[i] = (float)cxl_rnd() * (1.0f / 32768.0f) * ar[i] + a[i];
    for(int i = 0; i < 3; i++) cxl.dif[i] = (float)cxl_rnd() * (1.0f / 32768.0f) * vary[i] + d[i];
    memset(cxl.last, 0, sizeof(cxl.last));
}

/* once per drawn frame, before the course is drawn; steps = game steps since the last call */
static void cxl_frame(int steps) {
    while(steps-- > 0) if(++cxl.t > cxl.n) { cxl.t = 0; cxl.n = cxl_rnd() % 15 + 15; }
    float k = 1.0f / (1.2f + 0.3f * fsin((float)cxl.t / (float)cxl.n * 6.2831853f));
    for(unsigned c = 0; c < sizeof(cxl_chunk) / sizeof(cxl_chunk[0]); c++) {
        uint32_t at = cxl_chunk[c].chunk;
        ctpk2_chunk_t *q = at < hd.chunk_count && slot[at].state == 2 ? (ctpk2_chunk_t *)slot[at].data : NULL;
        if(!q || (q->vertex_count != cxl_chunk[c].verts && q->vertex_count != cxl_chunk[c].cut)) continue;                               /* another version of the pack: no light */
        ctpk2_vertex_t *v = (ctpk2_vertex_t *)((uint8_t *)q + q->vertex_offset);
        for(int i = cxl_chunk[c].first; i < cxl_chunk[c].first + cxl_chunk[c].n; i++) {
            uint32_t *p = &v[cxl_row[i].v].argb, o = 0;
            if(*p != cxl.last[i]) cxl.base[i] = *p;                                             /* fresh from the disc */
            for(int j = 0; j < 3; j++) {
                float x = (float)(cxl.base[i] >> (16 - 8 * j) & 255) + (cxl.dif[j] * (float)cxl_row[i].k[j] + cxl.amb[j] * (float)cxl_row[i].a[j]) * k;
                o = o << 8 | (uint32_t)(x > 255.0f ? 255.0f : x);
            }
            *p = cxl.last[i] = o | (cxl.base[i] & 0xff000000u);
        }
    }
}
