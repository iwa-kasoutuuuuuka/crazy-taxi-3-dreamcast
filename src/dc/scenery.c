/* scenery.c - sky dome, sea and code-placed objects for the Dreamcast.  See scenery.h and docs/SCENERY.md */
#include <malloc.h>
#include <math.h>
#include <string.h>
#include "scenery.h"
#include "light.h"
#include "render_opt/citydraw.h"

#define NEAR_W   4.0f
#define GUARD    2000.0f            /* larger screen coordinates are clipped: keeps the PVR edge equations accurate */
#define BACK_Z   (1.0f / 64.0f)     /* the dome's 1/w is scaled down as a whole: behind everything, perspective unchanged */
#define SCN_VERTS 2048
#define LAT_COLS 5                  /* lattice(): pictures side by side, vertices of the bars and of the rest of a wall */
#define LAT_BARS 448
#define LAT_REST 128
#define TURN     9.58737992e-5f     /* 2 pi / 65536 */

typedef struct { float x, y, w; int code; } tv_t;       /* before the division; code: which planes the vertex is outside of */
typedef struct { float X, Y, w, u, v, c[4]; } cv_t;

static ctpk_dir_t *dir;
static ctpk_texture_t *tex;
static pvr_ptr_t *txaddr;
static scn_item_t *item;
static uint8_t **chunk;
static int nchunk, ntex, nitem;
static float draw_dist;
/* made by build/work_cx3/gen_cloud.py from bank23.mdl object 0x12 - do not edit. Clouds of 1-D: place x/50, z/50, then what the 16 bones of 0x31E70 do there: 127 * weighted cos, sin of k*45 deg, cos, sin of k*90 deg */
static const int8_t cloud_tab[349][6] = {
    {-100,-10,-123,-9,114,13}, {-100,0,-127,0,127,0}, {-100,10,-123,-9,114,13}, {-98,-20,-127,-1,126,1}, {-98,20,-127,-1,126,1}, {-95,-30,-124,7,117,-9}, {-95,30,-124,7,117,-9}, {-91,-40,-123,10,112,-15},
    {-91,40,-123,10,112,-15}, {-90,-30,-88,90,-3,-124}, {-90,-20,-39,110,-71,-55}, {-90,-10,-10,122,-113,-14}, {-90,0,0,127,-127,0}, {-90,10,-10,122,-112,-14}, {-90,20,-39,110,-71,-55}, {-90,30,-88,90,-3,-123},
    {-87,-50,-124,-6,118,9}, {-87,50,-124,-6,118,9}, {-80,-60,-127,0,127,0}, {-80,-50,-78,94,-16,-110}, {-80,-40,10,122,-112,14}, {-80,-30,82,92,-11,115}, {-80,-20,108,44,64,62}, {-80,-10,122,11,111,15},
    {-80,0,127,0,127,0}, {-80,10,122,11,111,15}, {-80,20,108,44,64,62}, {-80,30,82,93,-11,115}, {-80,40,10,123,-112,14}, {-80,50,-78,94,-16,-110}, {-80,60,-127,0,127,0}, {-71,-71,-107,41,58,-58},
    {-71,71,-124,-7,117,10}, {-70,-60,-39,110,-71,-55}, {-70,-50,71,97,-26,100}, {-70,-40,122,11,111,15}, {-70,-30,52,-88,-36,-33}, {-70,-20,25,-117,-91,-36}, {-70,-10,13,-122,-109,-18}, {-70,0,0,-127,-127,0},
    {-70,10,13,-122,-109,-18}, {-70,20,50,-106,-56,-71}, {-70,30,98,-69,29,-98}, {-70,40,122,11,111,15}, {-70,50,71,97,-26,100}, {-70,60,-39,110,-71,-55}, {-60,-80,-127,0,127,0}, {-60,-70,-39,110,-71,-55},
    {-60,-60,90,87,3,123}, {-60,-50,73,-18,55,-24}, {-60,-40,0,-127,-127,0}, {-60,-30,-65,-100,-36,91}, {-60,-20,-103,-59,44,82}, {-60,-10,-120,-15,106,21}, {-60,0,-127,0,127,0}, {-60,10,-120,-15,106,21},
    {-60,20,-102,-58,44,82}, {-60,30,-52,-105,-53,73}, {-60,40,38,-111,-73,-54}, {-60,50,113,-34,79,-48}, {-60,60,90,87,3,123}, {-60,70,-39,110,-71,-55}, {-60,80,-127,0,127,0}, {-50,-87,-126,-2,124,3},
    {-50,-80,-78,94,-16,-110}, {-50,-70,71,97,-26,100}, {-50,-60,73,-18,55,-24}, {-50,-50,4,-125,-121,-6}, {-50,-40,-97,-73,24,102}, {-50,-30,-106,50,56,-71}, {-50,-20,-69,98,-29,-98}, {-50,-10,-18,119,-102,-25},
    {-50,0,0,127,-127,0}, {-50,10,-18,119,-102,-25}, {-50,20,-69,98,-29,-98}, {-50,30,-114,30,84,-43}, {-50,40,-96,-73,24,102}, {-50,50,13,-122,-109,-18}, {-50,60,113,-34,79,-48}, {-50,70,71,97,-26,100},
    {-50,80,-78,94,-16,-110}, {-50,87,-124,-6,118,9}, {-40,-91,-123,11,112,-15}, {-40,-80,10,122,-112,14}, {-40,-70,122,11,111,15}, {-40,-60,0,-127,-127,0}, {-40,-50,-97,-73,24,102}, {-40,-40,-97,71,26,-100},
    {-40,-30,0,127,-127,0}, {-40,-20,91,85,7,119}, {-40,-10,117,22,96,30}, {-40,0,127,0,127,0}, {-40,10,118,22,96,30}, {-40,20,91,85,7,119}, {-40,30,0,127,-127,0}, {-40,40,-101,61,40,-87},
    {-40,50,-96,-73,24,102}, {-40,60,38,-111,-73,-54}, {-40,70,122,11,111,15}, {-40,80,10,123,-112,14}, {-40,91,-123,10,112,-15}, {-30,-95,-124,7,117,-9}, {-30,-90,-88,91,-3,-124}, {-30,-80,82,92,-11,115},
    {-30,-70,52,-88,-36,-33}, {-30,-60,-65,-100,-36,91}, {-30,-50,-106,50,56,-71}, {-30,-40,0,127,-127,0}, {-30,-30,109,43,65,61}, {-30,-20,62,-86,-24,-50}, {-30,-10,24,-117,-93,-34}, {-30,0,0,-127,-127,0},
    {-30,10,29,-115,-86,-41}, {-30,20,98,-71,26,-101}, {-30,30,109,44,65,61}, {-30,40,0,127,-127,0}, {-30,50,-114,30,84,-43}, {-30,60,-52,-105,-53,73}, {-30,70,98,-69,29,-98}, {-30,80,82,93,-11,115},
    {-30,90,-88,90,-3,-123}, {-30,95,-124,7,117,-9}, {-20,-98,-127,-1,126,1}, {-20,-90,-39,110,-71,-55}, {-20,-80,108,44,64,62}, {-20,-70,25,-117,-91,-36}, {-20,-60,-103,-59,44,82}, {-20,-50,-69,98,-29,-98},
    {-20,-40,91,85,7,119}, {-20,-30,62,-86,-24,-50}, {-20,-20,-50,-106,-56,71}, {-20,-10,-109,-43,67,60}, {-20,0,-127,0,127,0}, {-20,10,-109,-43,67,60}, {-20,20,-30,-114,-83,43}, {-20,30,98,-71,26,-101},
    {-20,40,91,85,7,119}, {-20,50,-69,98,-29,-98}, {-20,60,-102,-58,44,82}, {-20,70,50,-106,-56,-71}, {-20,80,108,44,64,62}, {-20,90,-39,110,-71,-55}, {-20,98,-127,-1,126,1}, {-10,-100,-123,-9,114,13},
    {-10,-90,-10,122,-113,-14}, {-10,-80,122,11,111,15}, {-10,-70,13,-122,-109,-18}, {-10,-60,-120,-15,106,21}, {-10,-50,-18,119,-102,-25}, {-10,-40,117,22,96,30}, {-10,-30,24,-117,-93,-34}, {-10,-20,-109,-43,67,60},
    {-10,-10,-75,96,-21,-105}, {-10,0,0,127,-127,0}, {-10,10,-75,96,-21,-105}, {-10,20,-109,-43,67,60}, {-10,30,29,-115,-86,-41}, {-10,40,118,22,96,30}, {-10,50,-18,119,-102,-25}, {-10,60,-120,-15,106,21},
    {-10,70,13,-122,-109,-18}, {-10,80,122,11,111,15}, {-10,90,-10,122,-112,-14}, {-10,100,-123,-9,114,13}, {0,-100,-127,0,127,0}, {0,-90,0,127,-127,0}, {0,-80,127,0,127,0}, {0,-70,0,-127,-127,0},
    {0,-60,-127,0,127,0}, {0,-50,0,127,-127,0}, {0,-40,127,0,127,0}, {0,-30,0,-127,-127,0}, {0,-20,-127,0,127,0}, {0,-10,0,127,-127,0}, {0,0,127,0,127,0}, {0,10,0,127,-127,0},
    {0,20,-127,0,127,0}, {0,30,0,-127,-127,0}, {0,40,127,0,127,0}, {0,50,0,127,-127,0}, {0,60,-127,0,127,0}, {0,70,0,-127,-127,0}, {0,80,127,0,127,0}, {0,90,0,127,-127,0},
    {0,100,-127,0,127,0}, {10,-100,-123,-9,114,13}, {10,-90,-10,122,-112,-14}, {10,-80,122,11,111,15}, {10,-70,13,-122,-109,-18}, {10,-60,-120,-15,106,21}, {10,-50,-18,119,-102,-25}, {10,-40,118,22,96,30},
    {10,-30,29,-115,-86,-41}, {10,-20,-109,-43,67,60}, {10,-10,-75,96,-21,-105}, {10,0,0,127,-127,0}, {10,10,-75,96,-21,-105}, {10,20,-109,-43,67,60}, {10,30,24,-117,-93,-34}, {10,40,117,22,96,30},
    {10,50,-18,119,-102,-25}, {10,60,-120,-15,106,21}, {10,70,13,-122,-109,-18}, {10,80,122,11,111,15}, {10,90,-10,122,-113,-14}, {10,100,-123,-9,114,13}, {20,-98,-127,-1,126,1}, {20,-90,-39,110,-71,-55},
    {20,-80,108,44,64,62}, {20,-70,50,-106,-56,-71}, {20,-60,-102,-58,44,82}, {20,-50,-69,98,-29,-98}, {20,-40,91,85,7,119}, {20,-30,98,-71,26,-101}, {20,-20,-30,-114,-83,43}, {20,-10,-109,-43,67,60},
    {20,0,-127,0,127,0}, {20,10,-109,-43,67,60}, {20,20,-50,-106,-56,71}, {20,30,62,-86,-24,-50}, {20,40,91,85,7,119}, {20,50,-69,98,-29,-98}, {20,60,-103,-59,44,82}, {20,70,25,-117,-91,-36},
    {20,80,108,44,64,62}, {20,90,-39,110,-71,-55}, {20,98,-127,-1,126,1}, {30,-95,-124,7,117,-9}, {30,-90,-88,90,-3,-123}, {30,-80,82,93,-11,115}, {30,-70,98,-69,29,-98}, {30,-60,-52,-105,-53,73},
    {30,-50,-114,30,84,-43}, {30,-40,0,127,-127,0}, {30,-30,109,44,65,61}, {30,-20,98,-71,26,-101}, {30,-10,29,-115,-86,-41}, {30,0,0,-127,-127,0}, {30,10,24,-117,-93,-34}, {30,20,62,-86,-24,-50},
    {30,30,109,43,65,61}, {30,40,0,127,-127,0}, {30,50,-106,50,56,-71}, {30,60,-65,-100,-36,91}, {30,70,52,-88,-36,-33}, {30,80,82,92,-11,115}, {30,90,-88,91,-3,-124}, {30,95,-124,7,117,-9},
    {40,-91,-123,10,112,-15}, {40,-80,10,123,-112,14}, {40,-70,122,11,111,15}, {40,-60,38,-111,-73,-54}, {40,-50,-96,-73,24,102}, {40,-40,-101,61,40,-87}, {40,-30,0,127,-127,0}, {40,-20,91,85,7,119},
    {40,-10,118,22,96,30}, {40,0,127,0,127,0}, {40,10,117,22,96,30}, {40,20,91,85,7,119}, {40,30,0,127,-127,0}, {40,40,-97,71,26,-100}, {40,50,-97,-73,24,102}, {40,60,0,-127,-127,0},
    {40,70,122,11,111,15}, {40,80,10,122,-112,14}, {40,91,-123,11,112,-15}, {50,-87,-124,-6,118,9}, {50,-80,-78,94,-16,-110}, {50,-70,71,97,-26,100}, {50,-60,113,-34,79,-48}, {50,-50,13,-122,-109,-18},
    {50,-40,-96,-73,24,102}, {50,-30,-114,30,84,-43}, {50,-20,-69,98,-29,-98}, {50,-10,-18,119,-102,-25}, {50,0,0,127,-127,0}, {50,10,-18,119,-102,-25}, {50,20,-69,98,-29,-98}, {50,30,-106,50,56,-71},
    {50,40,-97,-73,24,102}, {50,50,4,-125,-121,-6}, {50,60,73,-18,55,-24}, {50,70,71,97,-26,100}, {50,80,-78,94,-16,-110}, {50,87,-126,-2,124,3}, {60,-80,-127,0,127,0}, {60,-70,-39,110,-71,-55},
    {60,-60,90,87,3,123}, {60,-50,113,-34,79,-48}, {60,-40,38,-111,-73,-54}, {60,-30,-52,-105,-53,73}, {60,-20,-102,-58,44,82}, {60,-10,-120,-15,106,21}, {60,0,-127,0,127,0}, {60,10,-120,-15,106,21},
    {60,20,-103,-59,44,82}, {60,30,-65,-100,-36,91}, {60,40,0,-127,-127,0}, {60,50,73,-18,55,-24}, {60,60,90,87,3,123}, {60,70,-39,110,-71,-55}, {60,80,-127,0,127,0}, {70,-60,-39,110,-71,-55},
    {70,-50,71,97,-26,100}, {70,-40,122,11,111,15}, {70,-30,98,-69,29,-98}, {70,-20,50,-106,-56,-71}, {70,-10,13,-122,-109,-18}, {70,0,0,-127,-127,0}, {70,10,13,-122,-109,-18}, {70,20,25,-117,-91,-36},
    {70,30,52,-88,-36,-33}, {70,40,122,11,111,15}, {70,50,71,97,-26,100}, {70,60,-39,110,-71,-55}, {71,-71,-124,-7,117,10}, {71,71,-107,41,58,-58}, {80,-60,-127,0,127,0}, {80,-50,-78,94,-16,-110},
    {80,-40,10,123,-112,14}, {80,-30,82,93,-11,115}, {80,-20,108,44,64,62}, {80,-10,122,11,111,15}, {80,0,127,0,127,0}, {80,10,122,11,111,15}, {80,20,108,44,64,62}, {80,30,82,92,-11,115},
    {80,40,10,122,-112,14}, {80,50,-78,94,-16,-110}, {80,60,-127,0,127,0}, {87,-50,-124,-6,118,9}, {87,50,-126,-2,124,3}, {90,-30,-88,90,-3,-123}, {90,-20,-39,110,-71,-55}, {90,-10,-10,122,-112,-14},
    {90,0,0,127,-127,0}, {90,10,-10,122,-113,-14}, {90,20,-39,110,-71,-55}, {90,30,-88,91,-3,-124}, {91,-40,-123,10,112,-15}, {91,40,-123,11,112,-15}, {95,-30,-124,7,117,-9}, {95,30,-124,7,117,-9},
    {98,-20,-127,-1,126,1}, {98,20,-127,-1,126,1}, {100,-10,-123,-9,114,13}, {100,0,-127,0,127,0}, {100,10,-123,-9,114,13},
};
#define CLOUDS ((int)(sizeof(cloud_tab) / sizeof(cloud_tab[0])))
static uint16_t *cloud;             /* 1-D: row of cloud_tab for every vertex of the clouds, NULL = none in this place */
static int cloud_item = -1;

static matrix_t view;
static float eye[3], far_dist, plane[5][4];
static uint32_t frame;
typedef struct { ctpk_chunk_t c; ctpk_vertex_t v[LAT_BARS + LAT_REST]; uint16_t ix[LAT_BARS + LAT_REST]; float i0, i1, j0, j1; uint16_t cnt[2]; } lat_t;
static lat_t *lat;                  /* walls of steel lattice: what is near the camera (pictures i0 to i1, j0 to j1) as polygons, and the rest; NULL = none in this place */
static tv_t tv[SCN_VERTS] __attribute__((aligned(32)));
static int sent, cap;
static pvr_dr_state_t *drp;
int scenery_tris, scenery_dropped;

/* ---------------------------------------------------------------- loading */
typedef struct { file_t fd; const uint8_t *mem; size_t size; } src_t;

static int get(const src_t *s, uint32_t off, void *dst, size_t n) {
    if(s->mem) { if(off > s->size || n > s->size - off) return 0; memcpy(dst, s->mem + off, n); return 1; }
    for(int k = 0; k < 3; k++) if(fs_seek(s->fd, off, SEEK_SET) == (off_t)off && fs_read(s->fd, dst, n) == (ssize_t)n) return 1;
    return 0;
}

void scenery_free(void) {
    if(chunk) for(int i = 0; i < nchunk; i++) free(chunk[i]);
    if(txaddr) for(int i = 0; i < ntex; i++) if(txaddr[i]) pvr_mem_free(txaddr[i]);
    free(chunk); free(txaddr); free(dir); free(tex); free(item);
    free(cloud); cloud = NULL; cloud_item = -1; free(lat); lat = NULL;
    chunk = NULL; txaddr = NULL; dir = NULL; tex = NULL; item = NULL;
    nchunk = ntex = nitem = 0;
}

/* once per chunk: finished ARGB8888 colour over alpha and normal, as in cd_ready_chunk(); every mesh ends with the end of a strip */
static void ready(ctpk_chunk_t *c) {
    ctpk_vertex_t *v = (ctpk_vertex_t *)((uint8_t *)c + c->vertex_offset);
    uint16_t *ix = (uint16_t *)((uint8_t *)c + c->index_offset);
    const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
    for(uint32_t i = 0; i < c->vertex_count; i++, v++) {
        uint32_t q = v->rgb565, a = (uint32_t)v->alpha << 24 | (q & 0xf800) << 8 | (q & 0xe000) << 3 | (q & 0x7e0) << 5 | (q & 0x600) >> 1 | (q & 0x1f) << 3 | (q & 0x1c) >> 2;
        CTPK_ARGB(v) = a;
    }
    for(int i = 0; i < c->mesh_count; i++) if(m[i].index_count) ix[m[i].first_index + m[i].index_count - 1] |= CTPK_STRIP_END;
}

/* the clouds of 1-D (bank 23 object 0x12) are the only thing at this place; anything unexpected: they stay flat */
static void cloud_find(void) {
    for(int i = 0; i < nitem; i++) {
        if(item[i].pos[0] != 0.0f || item[i].pos[1] != -250.0f || item[i].pos[2] != -16000.0f) continue;
        const ctpk_dir_t *d = &dir[item[i].chunk];
        const ctpk_chunk_t *c = (const ctpk_chunk_t *)chunk[item[i].chunk];
        const ctpk_vertex_t *v = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset);
        if(!(cloud = malloc(c->vertex_count * sizeof(*cloud) + 2))) return;
        for(uint32_t k = 0; k < c->vertex_count; k++) {
            float x = (d->origin[0] + v[k].x * d->scale) * 0.02f, z = (d->origin[2] + v[k].z * d->scale) * 0.02f;
            int j = 0;
            while(j < CLOUDS && (fabsf(x - cloud_tab[j][0]) > 0.1f || fabsf(z - cloud_tab[j][1]) > 0.1f)) j++;
            if(j == CLOUDS || v[k].y) { free(cloud); cloud = NULL; return; }
            cloud[k] = j;
        }
        cloud_item = i; return;
    }
}

/* room for every strip of the walls; no memory: they stay pictures */
static void lat_find(void) {
    for(int go = 0, n = 0; go < 2; go++, n = 0) {
        for(int i = 0; i < nchunk; i++) {
            ctpk_mesh_t *m = (ctpk_mesh_t *)((ctpk_chunk_t *)chunk[i] + 1);
            for(int j = 0; j < ((ctpk_chunk_t *)chunk[i])->mesh_count; j++) if(m[j].flags & CTPK_MESH_LATTICE) { if(go) m[j].flags = (m[j].flags & 0xffff) | (uint32_t)n << 16; n += m[j].strip_count; }
        }
        if(go || !n || !(lat = memalign(32, n * sizeof(*lat)))) return;
        memset(lat, 0, n * sizeof(*lat));
        for(int i = 0; i < n; i++) { lat[i].i0 = -1e9f; lat[i].c.vertex_offset = offsetof(lat_t, v); lat[i].c.index_offset = offsetof(lat_t, ix); }
    }
}

static int load(const src_t *s) {
    ctpk_header_t h;
    uint8_t *buf = NULL;
    size_t big = 0;
    int ok = 0;
    scenery_free();
    if(!get(s, 0, &h, sizeof(h)) || h.magic != CTPK_MAGIC || h.version != CTPK_VERSION || !h.reserved[1] || h.reserved[1] > 256 || h.chunk_count > 256 || h.texture_count > 1024) return 0;
    nchunk = h.chunk_count; ntex = h.texture_count; nitem = h.reserved[1]; draw_dist = h.draw_distance;
    dir = memalign(32, nchunk * sizeof(*dir)); tex = memalign(32, ntex * sizeof(*tex) + 32); item = memalign(32, nitem * sizeof(*item));
    txaddr = calloc(ntex + 1, sizeof(*txaddr)); chunk = calloc(nchunk, sizeof(*chunk));
    if(!dir || !tex || !item || !txaddr || !chunk) goto end;
    if(!get(s, h.chunk_dir_offset, dir, nchunk * sizeof(*dir)) || !get(s, h.texture_dir_offset, tex, ntex * sizeof(*tex)) || !get(s, h.reserved[0], item, nitem * sizeof(*item))) goto end;
    for(int i = 0; i < ntex; i++) if(tex[i].size > big) big = tex[i].size;
    if(!(buf = memalign(32, big + 32))) goto end;
    for(int i = 0; i < ntex; i++) {
        if(!get(s, h.texture_data_offset + tex[i].offset, buf, tex[i].size) || !(txaddr[i] = pvr_mem_malloc((tex[i].size + 31) & ~31u))) goto end;
        pvr_txr_load(buf, txaddr[i], (tex[i].size + 31) & ~31u);     /* whole 32-byte blocks, or the end is not copied */
    }
    for(int i = 0; i < nchunk; i++) {
        if(!(chunk[i] = memalign(32, dir[i].size)) || !get(s, dir[i].offset, chunk[i], dir[i].size) || ((ctpk_chunk_t *)chunk[i])->magic != CTPK_CHUNK_MAGIC) goto end;
        const ctpk_mesh_t *m = (const ctpk_mesh_t *)((ctpk_chunk_t *)chunk[i] + 1);
        for(int j = 0; j < ((ctpk_chunk_t *)chunk[i])->mesh_count; j++) if(m[j].vertex_count > SCN_VERTS || (m[j].texture != CTPK_NO_TEXTURE && m[j].texture >= ntex)) goto end;
    }
    for(int i = 0; i < nitem; i++) if(item[i].chunk >= (uint32_t)nchunk) goto end;
    ok = 1; cloud_find();
    for(int i = 0; i < nchunk; i++) ready((ctpk_chunk_t *)chunk[i]);
    lat_find();
end:
    free(buf);
    if(!ok) scenery_free();
    return ok;
}

int scenery_load_mem(const void *image, size_t size) { src_t s = { FILEHND_INVALID, image, size }; return load(&s); }

int scenery_load_file(const char *fn) {
    src_t s = { fs_open(fn, O_RDONLY), NULL, 0 };
    if(s.fd == FILEHND_INVALID) return 0;
    int ok = load(&s);
    fs_close(s.fd);
    return ok;
}

/* ---------------------------------------------------------------- per frame */
void scenery_begin(const matrix_t v, const float e[3], uint32_t f, float fd) {
    memcpy(view, v, sizeof(view));
    memcpy(eye, e, sizeof(eye));
    frame = f; far_dist = fd > 0 ? fd : draw_dist; scenery_tris = scenery_dropped = 0;
    for(int c = 0; c < 4; c++) {                        /* inside: plane . (p, 1) >= 0 */
        float X = view[c][0], Y = view[c][1], w = view[c][3];
        plane[0][c] = X; plane[1][c] = 640.0f * w - X; plane[2][c] = Y; plane[3][c] = 480.0f * w - Y; plane[4][c] = w;
    }
    plane[4][3] -= NEAR_W;
    for(int i = 0; i < 5; i++) {
        float *p = plane[i], k = frsqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2] + 1e-20f);
        for(int c = 0; c < 4; c++) p[c] *= k;
    }
}

void scenery_turn(const float at[3], int angle) {
    for(int i = 0; i < nitem; i++) if(fabsf(item[i].pos[0] - at[0]) < 1.0f && fabsf(item[i].pos[1] - at[1]) < 1.0f && fabsf(item[i].pos[2] - at[2]) < 1.0f) item[i].angle = angle;
}

CD_NEAR static int visible(const float *c, float r, int back) {
    for(int i = 0; i < 5; i++) if(plane[i][0] * c[0] + plane[i][1] * c[1] + plane[i][2] * c[2] + plane[i][3] < -r) return 0;
    return back || plane[4][0] * c[0] + plane[4][1] * c[1] + plane[4][2] * c[2] + plane[4][3] - r <= far_dist;
}

/* world = p * m (rows: images of the axes, then the origin) */
typedef float place_t[4][3];
static void spin(place_t m, int a, int b, float angle) {   /* m = R * m, axis a turns towards axis b */
    float s = fsin(angle), c = fcos(angle);
    for(int k = 0; k < 3; k++) { float p = m[a][k], q = m[b][k]; m[a][k] = c * p + s * q; m[b][k] = c * q - s * p; }
}
static float wrapped(float speed, float start) { return (float)(((uint32_t)(int32_t)speed * frame + (uint32_t)(int32_t)start) & 0xffff) * TURN; }

static void place(const scn_item_t *it, place_t m) {
    memset(m, 0, sizeof(place_t));
    m[0][0] = m[1][1] = m[2][2] = 1.0f;
    for(int k = 0; k < 3; k++) m[3][k] = it->pos[k];
    if(it->flags & SCN_FOLLOW) { m[3][0] += eye[0]; m[3][2] += eye[2]; }
    if(it->flags & (SCN_LAMP_BASE | SCN_LAMP_HEAD)) spin(m, 2, 0, (fsin(wrapped(100, 0)) * 75.0f + 165.0f) * 0.01745329f);
    else if(it->roty != 0 || it->angle != 0) spin(m, 2, 0, wrapped(it->roty, it->angle));
    if(it->flags & SCN_LAMP_HEAD) { m[3][1] += 8.5f; spin(m, 1, 2, (fsin(wrapped(150, 0)) * 30.0f + 70.0f) * 0.01745329f); }
    if(it->rotz != 0) spin(m, 0, 1, wrapped(it->rotz, 0));
    for(int r = 0; r < 3; r++) for(int k = 0; k < 3; k++) m[r][k] *= it->scale[r];
}

/* ---------------------------------------------------------------- polygons */
static inline uint32_t argb(const ctpk_vertex_t *v) { return CTPK_ARGB((ctpk_vertex_t *)v); }         /* made by ready() */

static inline void put(uint32_t flags, float x, float y, float z, float u, float v, uint32_t col) {
    pvr_vertex_t *o = pvr_dr_target(*drp);
    o->flags = flags; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = col; o->oargb = 0;
    pvr_dr_commit(o);
    sent++;
}

#if CORE_CLIP
int (*scenery_box)(const float *xyw, const uint16_t *ix, int n, float zk, int8_t box[4][4]);
static uint32_t boxed;                                  /* 2 << 16: the mesh is drawn only in the tiles of the last user tile clip */
#else
#define boxed 0u
#endif
CD_NEAR static void header(const ctpk_mesh_t *m, int back) {
    static const uint32_t lists[3] = { 0, 4, 2 };       /* OP, PT, TR */
    uint32_t *h = (uint32_t *)pvr_dr_target(*drp), h3 = 0;
    int t = m->texture != CTPK_NO_TEXTURE;
    uint32_t tsp = (uint32_t)m->src_blend << 29 | (uint32_t)m->dst_blend << 26 | 2u << 22 | (uint32_t)(m->uv_mode & 15) << 15 | (uint32_t)m->tex_env << 6;
    if(m->list != CTPK_LIST_OP) tsp |= 1u << 20;
    if(t) {
        const ctpk_texture_t *x = &tex[m->texture];
        tsp |= 1u << 13 | (uint32_t)(x->mip_adjust & 15) << 8 | (uint32_t)(__builtin_ctz(x->width) - 3) << 3 | (uint32_t)(__builtin_ctz(x->height) - 3);
        h3 = x->tcw | (((uint32_t)txaddr[m->texture] & 0x7fffff) >> 3);
    }
    h[0] = 0x808C0000u | lists[m->list] << 24 | (t ? 8 : 0) | 2 | boxed;
    /* the opaque dome ignores the depth: KOS's background plane lies at 1/w = 0.0001, in front of everything beyond 10000 units */
    h[1] = (back && m->list == CTPK_LIST_OP ? 7u : 6u) << 29 | ((m->flags & CTPK_MESH_TWO_SIDED) ? 0u : 3u) << 27 | (t ? 1u << 25 : 0) | 1u << 23;
    h[2] = back && !li_sky ? tsp : li_tsp(tsp);       /* the original leaves the fog on for the sky of the cities (0x13140 is called for Crazy X only): under water it is all fog */
    h[3] = h3;
    h[4] = h[5] = h[6] = h[7] = 0;
    pvr_dr_commit(h);
    sent++;
}

static __attribute__((noinline)) void clip_tri(const cv_t *tri, float zk) {
    cv_t buf[2][9], *b = buf[0];
    const cv_t *a = tri;
    int n = 3;
    for(int k = 0; k < 5 && n >= 3; k++) {
        float side[9];
        int o = 0, out = 0;
        #define SIDES(d) for(int i = 0; i < n; i++) { const cv_t *p = &a[i]; side[i] = (d); if(side[i] < 0) out++; } break
        switch(k) {
            case 0:  SIDES(p->w - NEAR_W);
            case 1:  SIDES(p->X + GUARD * p->w);
            case 2:  SIDES(GUARD * p->w - p->X);
            case 3:  SIDES(p->Y + GUARD * p->w);
            default: SIDES(GUARD * p->w - p->Y);
        }
        #undef SIDES
        if(!out) continue;                              /* nothing to cut here: the usual case for most of the planes */
        if(out == n) return;
        for(int i = 0; i < n; i++) {
            int i1 = i + 1 < n ? i + 1 : 0;
            const cv_t *p = &a[i], *q = &a[i1];
            float d = side[i], e = side[i1];
            if(d >= 0) b[o++] = *p;
            if((d >= 0) != (e >= 0)) {
                const float *s = (const float *)p, *r = (const float *)q;
                float t = d / (d - e), *w = (float *)&b[o++];
                for(int j = 0; j < 9; j++) w[j] = s[j] + (r[j] - s[j]) * t;
            }
        }
        a = b; b = b == buf[0] ? buf[1] : buf[0];
        n = o;
    }
    if(n < 3) return;
    if(sent + n > cap) { scenery_dropped++; return; }
    for(int i = 0; i < n; i++) {                        /* convex polygon -> strip 0 1 n-1 2 n-2 ... */
        const cv_t *p = &a[i == 0 ? 0 : (i & 1) ? (i + 1) / 2 : n - i / 2];
        float q = 1.0f / p->w;
        uint32_t c = 0;
        for(int j = 0; j < 4; j++) { int x = (int)(p->c[j] + 0.5f); c = c << 8 | (uint32_t)(x < 0 ? 0 : x > 255 ? 255 : x); }
        put(i == n - 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, p->X * q, p->Y * q, q * zk, p->u, p->v, c);
    }
}

enum { LEFT = 1, RIGHT = 2, ABOVE = 4, BELOW = 8, BEHIND = 16, CLIP = 32, ONE_SIDE = 31 };     /* CLIP: in front, but outside the guard band. That is no side: a large triangle can have all its corners there and cover the picture */
/* n vertices -> tv[]; returns the codes all of them have | the codes any of them has << 8 */
CD_NEAR static __attribute__((noinline)) int transform(const ctpk_vertex_t *vb, int n) {
    int all = 63, any = 0;
#ifdef __sh__
    tv_t *t = tv + 1;
    register float a __asm__("fr8") = 640.0f, b __asm__("fr9") = 480.0f, c __asm__("fr10") = 4.0000005f, d __asm__("fr11") = GUARD;     /* c: the number after NEAR_W */
    if(n < 1) return 0;
    __asm__ __volatile__(                               /* w is written last, so that the three stores go backwards into the same line */
        "   fldi0  fr7\n"
        ".align 2\n"
        "1: mov.w  @%[v]+,r0\n"
        "   mov.w  @%[v]+,r1\n"
        "   lds    r0,fpul\n"
        "   mov.w  @%[v]+,r2\n"
        "   float  fpul,fr0\n"
        "   lds    r1,fpul\n"
        "   add    #10,%[v]\n"
        "   float  fpul,fr1\n"
        "   lds    r2,fpul\n"
        "   mov    %[v],r3\n"
        "   float  fpul,fr2\n"
        "   add    #32,r3\n"
        "   fldi1  fr3\n"
        "   ftrv   xmtrx,fv0\n"
        "   pref   @r3\n"
        "   mov    #0,r3\n"
        "   dt     %[n]\n"
        "   movt   r7\n"
        "   fmov   fr3,fr6\n"
        "   fmul   fr11,fr6\n"                         /* GUARD * w */
        "   fmov   fr0,fr4\n"
        "   fabs   fr4\n"
        "   fmov   fr1,fr5\n"
        "   fabs   fr5\n"
        "   fcmp/gt fr6,fr4\n"
        "   movt   r0\n"
        "   fcmp/gt fr6,fr5\n"
        "   fmov   fr3,fr4\n"
        "   movt   r1\n"
        "   fcmp/gt fr3,fr10\n"                        /* not in front */
        "   fmul   fr8,fr4\n"                          /* 640 w */
        "   or     r1,r0\n"
        "   rotcl  r0\n"
        "   fmov   fr3,fr5\n"
        "   fmul   fr9,fr5\n"                          /* 480 w */
        "   fcmp/gt fr5,fr1\n"
        "   rotcl  r0\n"
        "   fcmp/gt fr1,fr7\n"
        "   rotcl  r0\n"
        "   fcmp/gt fr4,fr0\n"
        "   rotcl  r0\n"
        "   fcmp/gt fr0,fr7\n"
        "   rotcl  r0\n"
        "   tst    #16,r0\n"
        "   bt     2f\n"
        "   and    #31,r0\n"
        "2: mov.l  r0,@-%[t]\n"
        "   and    r0,%[all]\n"
        "   fmov.s fr3,@-%[t]\n"
        "   or     r0,%[any]\n"
        "   fmov.s fr1,@-%[t]\n"
        "   tst    r7,r7\n"
        "   fmov.s fr0,@-%[t]\n"
        "   bt/s   1b\n"
        "   add    #32,%[t]\n"
        : [v] "+r"(vb), [n] "+r"(n), [t] "+r"(t), [all] "+r"(all), [any] "+r"(any)
        : "f"(a), "f"(b), "f"(c), "f"(d)
        : "r0", "r1", "r2", "r3", "r7", "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "fpul", "t", "memory");
#else
    for(int i = 0; i < n; i++) {
        float x = vb[i].x, y = vb[i].y, z = vb[i].z, w = 1.0f;
        int k = 0;
        mat_trans_nodiv(x, y, z, w);
        tv[i].x = x; tv[i].y = y; tv[i].w = w;
        if(x < 0) k = LEFT;
        if(y < 0) k |= ABOVE;
        if(x > 640.0f * w) k |= RIGHT;
        if(y > 480.0f * w) k |= BELOW;
        if(!(w > NEAR_W)) k |= BEHIND;
        else { float g = GUARD * w; if(fabsf(x) > g || fabsf(y) > g) k |= CLIP; }
        tv[i].code = k; all &= k; any |= k;
    }
#endif
    return all | any << 8;
}

extern ctpk_vertex_t tinted[];           /* viewer.c: room for a mesh with other colours */
#if CORE_CLIP
static void mesh_out(const ctpk_chunk_t *c, const ctpk_mesh_t *m, int back, float u0, float v0, int codes);
#endif
CD_NEAR static void mesh(const ctpk_chunk_t *c, const ctpk_mesh_t *m, int back, float u0, float v0) {
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
#if CORE_CLIP
    int codes;
#else
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index, *end = ix + m->index_count, *e, *from = ix;
    float us = m->u_scale, vs = m->v_scale, zk = back ? BACK_Z : 1.0f + m->z_bias * 0.0004f;
    int codes, one = !(m->flags & CTPK_MESH_TWO_SIDED);
#endif
    if(sent + m->index_count + 1 > cap) { scenery_dropped++; return; }
    codes = transform(vb, m->vertex_count);
#if CORE_CLIP
    if((codes & ONE_SIDE) || !m->index_count) return;
    if(scenery_box && m->list == CTPK_LIST_PT && !back) {                 /* Crazy X 2-I: the ground far below */
        const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index; int8_t box[4][4]; const int n = scenery_box(&tv[0].x, ix, m->index_count, 1.0f + m->z_bias * 0.0004f, box);
        for(int i = 0; i < n; i++) {
            if(sent + m->index_count + 2 > cap) { scenery_dropped++; break; }
            uint32_t *h = (uint32_t *)pvr_dr_target(*drp); h[0] = PVR_CMD_USERCLIP | 4u << 24; h[1] = h[2] = h[3] = 0; for(int j = 0; j < 4; j++) h[4 + j] = box[i][j];
            pvr_dr_commit(h); sent++;
            boxed = 2u << 16; mesh_out(c, m, back, u0, v0, codes); boxed = 0;
        }
        return;
    }
    mesh_out(c, m, back, u0, v0, codes);
}
CD_NEAR static void mesh_out(const ctpk_chunk_t *c, const ctpk_mesh_t *m, int back, float u0, float v0, int codes) {          /* behind transform() */
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index, *end = ix + m->index_count, *e, *from = ix;
    float us = m->u_scale, vs = m->v_scale, zk = back ? BACK_Z : 1.0f + m->z_bias * 0.0004f;
    const int one = !(m->flags & CTPK_MESH_TWO_SIDED);
#else
    if((codes & ONE_SIDE) || ix == end) return;
#endif
    header(m, back);
    scenery_tris += m->triangle_count;
    if(li_wet && m->src_blend != 2 && !(back && li_sky)) {                   /* under water: a copy with the colours times li_wet */
        uint32_t was = argb(vb), now = li_wetc(was);
        for(int i = 0; i < m->vertex_count; i++) {
            const ctpk_argb_t *q = (const ctpk_argb_t *)&vb[i]; ctpk_argb_t *o = (ctpk_argb_t *)&tinted[i];
            if(argb(&vb[i]) != was) { was = argb(&vb[i]); now = li_wetc(was); }
            o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; CTPK_ARGB(&tinted[i]) = now;
        }
        vb = tinted;
    }
    #define SEND(to) if((to) > from) { sent += (to) - from; cd_indexed(vb, from, (to) - from, us, vs, zk, u0, v0); }
    if(!(codes >> 8)) { SEND(end); return; }            /* all of it on the screen */
    for(; ix < end; ix = e) {                           /* strip by strip: outside on one side - nothing; no clipping needed - as it is, with its neighbours; else triangle by triangle */
        int any = 0, k = 63;
        for(e = ix; ; ) { int i = *e++, q = tv[i & CTPK_INDEX_MASK].code; any |= q; k &= q; if(i & CTPK_STRIP_END) break; }
        k &= ONE_SIDE;
        if(!k && !(any & (BEHIND | CLIP))) continue;
        SEND(ix);
        from = e;
        if(k) continue;
        for(int s = 3; ix + s <= e; s++) {
            cv_t t[3];
            int j0 = ix[s - 3] & CTPK_INDEX_MASK, j1 = ix[s - 2] & CTPK_INDEX_MASK, j[3];
            j[0] = (s & 1) ? j0 : j1; j[1] = (s & 1) ? j1 : j0; j[2] = ix[s - 1] & CTPK_INDEX_MASK;
            const tv_t *a = &tv[j[0]], *b = &tv[j[1]], *d = &tv[j[2]];
            if(a->code & b->code & d->code & ONE_SIDE) continue;
            if(one) {                                   /* volume of the three rays: its sign tells front from back, also with corners behind the camera. Clearly back faces need no clipping */
                float p1 = a->x * (b->y * d->w - b->w * d->y), p2 = a->y * (b->w * d->x - b->x * d->w), p3 = a->w * (b->x * d->y - b->y * d->x), sum = p1 + p2 + p3;
                if(sum > (fabsf(p1) + fabsf(p2) + fabsf(p3)) * 1e-4f) continue;
            }
            for(int i = 0; i < 3; i++) {
                cv_t *p = &t[i];
                const ctpk_vertex_t *v = &vb[j[i]];
                uint32_t col = argb(v);
                p->X = tv[j[i]].x; p->Y = tv[j[i]].y; p->w = tv[j[i]].w; p->u = v->u * us + u0; p->v = v->v * vs + v0;
                for(int q = 0; q < 4; q++) p->c[q] = (float)(col >> (24 - 8 * q) & 255);
            }
            clip_tri(t, zk);
        }
    }
    SEND(end);
    #undef SEND
}

/* ---------------------------------------------------------------- steel lattice of 1-A (docs/GPU.md, chapter 11)
 * A wall is a picture of bars, repeated, and 70 % of it is clear: seen from the floor of the valley up to 10 such layers lie on one pixel.  Near the camera the bars are drawn as what they are, opaque
 * polygons with the same picture on them in the same place: the clear part costs nothing, and what is behind a bar is not painted.  The rest of the wall stays a cut-out picture.
 * Which part is near changes by whole pictures; the polygons are kept until it does. */
#define LAT_NEAR 3000.0f            /* world units */
#define LAT_UV 2048.0f
static const float bar[2][7] = {    /* half a beam, half a post, half the post in the middle; the left diagonal at the end of a beam (left, right) and at the beginning of the next; the other one is its mirror image */
    { 10 / 128.0f, 5 / 128.0f, 3 / 128.0f, 54.5f / 128.0f, 63.5f / 128.0f, 0.5f / 128.0f, 9.5f / 128.0f },
    { 4 / 64.0f, 2 / 64.0f, 1 / 64.0f, 28.5f / 64.0f, 31.5f / 64.0f, 0.5f / 64.0f, 3.5f / 64.0f } };
typedef struct { const ctpk_vertex_t *p; lat_t *to; int n, o, hi, at, cnt; float us, vs, s0, u0, ids, y0, v0, idv; } wall_t;     /* n pairs of vertices, one above the other; o: 0 = along x, 2 = along z; hi: the upper one of a pair comes second; at, cnt: where the next vertex goes */
typedef struct { int s; float ya, yb, yd, ka, kb; uint32_t ca, cb, cd; } col_t;     /* the wall along a vertical line: first edge, second edge and the line between the two triangles, colours there */

static uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t k = t <= 0 ? 0 : t >= 1 ? 256 : (uint32_t)(int)(t * 256.0f), M = 0xff00ff;
    return (((a & M) * (256 - k) + (b & M) * k) >> 8 & M) | (((a >> 8 & M) * (256 - k) + (b >> 8 & M) * k) & ~M);
}
static const ctpk_vertex_t *lat_at(const wall_t *w, float u, float *t) {
    const ctpk_vertex_t *p = w->p;
    int k = 0;
    while(k < w->n - 2 && w->us * p[2].u < u) k++, p += 2;
    *t = (u - w->us * p[0].u) / (w->us * (p[2].u - p[0].u));
    return p;
}
static void lat_col(const wall_t *w, float u, col_t *c) {
    float t;
    const ctpk_vertex_t *p = lat_at(w, u, &t);
    c->s = (int)floorf(w->s0 + (u - w->u0) * w->ids + 0.5f);
    c->ya = p[0].y + (p[2].y - p[0].y) * t; c->yb = p[1].y + (p[3].y - p[1].y) * t; c->yd = p[1].y + (p[2].y - p[1].y) * t;
    c->ka = c->ya != c->yd ? 1.0f / (c->ya - c->yd) : 0; c->kb = c->yb != c->yd ? 1.0f / (c->yb - c->yd) : 0;
    c->ca = mix(argb(p), argb(p + 2), t); c->cb = mix(argb(p + 1), argb(p + 3), t); c->cd = mix(argb(p + 1), argb(p + 2), t);
}
/* the place (u, v) of a wall: position, and the colour that its two triangles have there */
static void lat_put(wall_t *w, const col_t *c, float u, float v, int end) {
    int i = w->at + w->cnt;
    ctpk_vertex_t *q = &w->to->v[i];
    float y = w->y0 + (v - w->v0) * w->idv, f = (y - c->yd) * c->ka;
    CTPK_ARGB(q) = f > 0 ? mix(c->cd, c->ca, f) : mix(c->cd, c->cb, (y - c->yd) * c->kb);
    q->x = w->o ? w->p->x : (int16_t)c->s; q->z = w->o ? (int16_t)c->s : w->p->z;
    q->y = (int16_t)floorf(y + 0.5f); q->u = (int16_t)floorf(u * LAT_UV + 0.5f); q->v = (int16_t)floorf(v * LAT_UV + 0.5f);
    w->to->ix[i] = (uint16_t)(w->cnt++ | (end ? CTPK_STRIP_END : 0));
}
static void lat_pair(wall_t *w, const col_t *c, float u, float lo, float hi, int end) { lat_put(w, c, u, w->hi ? lo : hi, 0); lat_put(w, c, u, w->hi ? hi : lo, end); }
/* height (as v) of the lower or upper edge at u */
static float lat_edge(const wall_t *w, float u, int up) {
    float t;
    const ctpk_vertex_t *p = lat_at(w, u, &t) + (up == w->hi);
    return w->vs * (p[0].v + (p[2].v - p[0].v) * t);
}
/* the cut-out picture from u = a to b: all of it, or what is above (part 1) or below (-1) the line v = cut */
static void lat_rest(wall_t *w, float a, float b, int part, float cut) {
    if(b - a < 0.01f) return;
    for(int k = 0; k < w->n; k++) {
        float u = k ? w->us * w->p[2 * k].u : a;
        col_t c;
        if(k == w->n - 1) u = b; else if(k && (u < a + 0.01f || u > b - 0.01f)) continue;
        lat_col(w, u, &c); lat_pair(w, &c, u, part > 0 ? cut : lat_edge(w, u, 0), part < 0 ? cut : lat_edge(w, u, 1), k == w->n - 1);
    }
}
static void lat_bars(wall_t *w, const float *b, float i0, float j0, int ni, int nj) {
    col_t c[LAT_COLS + 1];
    for(int i = 0; i <= ni; i++) lat_col(w, i0 + i, &c[i]);
    for(int j = 0; j <= nj; j++) for(int i = 0; i <= ni; i++) lat_pair(w, &c[i], i0 + i, j ? j0 + j - b[0] : j0, j < nj ? j0 + j + b[0] : j0 + j, i == ni);     /* beams */
    for(int i = 0; i <= 2 * ni; i++) {                  /* posts */
        float x = i0 + i * 0.5f, g = b[1 + (i & 1)], x0 = i ? x - g : x, x1 = i < 2 * ni ? x + g : x;
        lat_col(w, x0, &c[0]); lat_col(w, x1, &c[1]); lat_pair(w, &c[0], x0, j0, j0 + nj, 0); lat_pair(w, &c[1], x1, j0, j0 + nj, 1);
    }
    for(int i = 0; i < ni; i++) for(int s = 0; s < 2; s++) {
        float q[4];                                     /* a pair is now the two edges of a bar at the same height */
        for(int k = 0; k < 4; k++) { q[k] = i0 + i + (s ? 1.0f - b[3 + (k ^ 1)] : b[3 + k]); lat_col(w, q[k], &c[k]); }
        for(int j = 0; j < nj; j++) for(int k = 0; k < 4; k++) { int e = k ^ w->hi; lat_put(w, &c[e], q[e], k < 2 ? j0 + j + b[0] : j0 + j + 1 - b[0], k == 3); }
    }
}
static void lattice(const ctpk_chunk_t *c, const ctpk_mesh_t *m, const ctpk_dir_t *d, int list) {
    const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + m->first_vertex;
    const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + m->first_index;
    int n = m->vertex_count, k = 0, bars = list == CTPK_LIST_OP;    /* tools/gpu/lattice.py: every strip has its own vertices, in their order */
    float e[3];
    for(int i = 0; i < 3; i++) e[i] = (eye[i] - d->origin[i]) / d->scale;
    for(lat_t *l = &lat[m->flags >> 16]; k < n; l++) {
        wall_t w = { .p = vb + k, .to = l, .us = m->u_scale, .vs = m->v_scale };
        while(k < n && !(ix[k] & CTPK_STRIP_END)) k++;
        k++; w.n = (int)(vb + k - w.p) / 2;
        const ctpk_vertex_t *p = w.p, *z = p + 2 * w.n - 2;
        float end = w.us * z->u, s1;
        w.o = p->x == z->x ? 2 : 0; w.hi = p[1].y > p[0].y;
        w.s0 = w.o ? p->z : p->x; s1 = w.o ? z->z : z->x; w.u0 = w.us * p->u; w.ids = (s1 - w.s0) / (end - w.u0); w.y0 = p->y; w.v0 = w.vs * p->v; w.idv = (p[1].y - p->y) / (w.vs * (p[1].v - p->v));
        float h = e[2 - w.o] - (w.o ? p->x : p->z), r = LAT_NEAR / d->scale, u = w.u0 + (e[w.o] - w.s0) / w.ids, v = w.v0 + (e[1] - w.y0) / w.idv, i0 = 0, i1 = 0, j0 = 0, j1 = 0, a, a1;
        if(r * r > h * h && v < lat_edge(&w, u < w.u0 ? w.u0 : u > end ? end : u, 1)) {      /* not from the course above it */
            r = fsqrt(r * r - h * h);
            float ru = r / w.ids, rv = r / w.idv;
            i0 = floorf(u - ru); i1 = ceilf(u + ru); j0 = floorf(v - rv); j1 = ceilf(v + rv);
            if(i0 < w.u0) i0 = floorf(w.u0 + 0.5f);
            if(i1 > end) i1 = floorf(end + 0.5f);
            if(i0 < i1) {
                a = lat_edge(&w, i0, 1); a1 = lat_edge(&w, i1, 1); a = floorf((a < a1 ? a : a1) + 0.01f); if(j1 > a) j1 = a;
                a = lat_edge(&w, i0, 0); a1 = lat_edge(&w, i1, 0); a = a < a1 ? a : a1; if(j0 < a + 1.5f) j0 = floorf(a);     /* the lower end lies under the floor of the valley */
            }
        }
        int ni = (int)(i1 - i0), nj = (int)(j1 - j0);
        if(ni <= 0 || nj <= 0 || ni > LAT_COLS || (nj + 1) * 2 * (ni + 1) + 4 * (2 * ni + 1) + 8 * ni * nj > LAT_BARS || 8 * w.n + 8 > LAT_REST) i0 = i1 = j0 = j1 = ni = nj = 0;
        if(l->i0 != i0 || l->i1 != i1 || l->j0 != j0 || l->j1 != j1) { l->i0 = i0; l->i1 = i1; l->j0 = j0; l->j1 = j1; l->cnt[0] = l->cnt[1] = 0; }
        if(bars) {
            if(!ni) continue;
            float o[3], x = w.s0 + ((i0 + i1) * 0.5f - w.u0) * w.ids, y = w.y0 + ((j0 + j1) * 0.5f - w.v0) * w.idv, g = ni * w.ids, f = nj * w.idv;
            o[0] = d->origin[0] + (w.o ? p->x : x) * d->scale; o[1] = d->origin[1] + y * d->scale; o[2] = d->origin[2] + (w.o ? x : p->z) * d->scale;
            if(!visible(o, 0.5f * fsqrt(g * g + f * f) * d->scale + 4.0f, 0)) continue;
        }
        w.at = bars ? 0 : LAT_BARS;
        if(!l->cnt[!bars]) {
            if(bars) lat_bars(&w, bar[(m->flags & CTPK_MESH_LATTICE2) != 0], i0, j0, ni, nj);
            else if(!ni) lat_rest(&w, w.u0, end, 0, 0);
            else {
                lat_rest(&w, w.u0, i0, 0, 0); lat_rest(&w, i0, i1, 1, j1); lat_rest(&w, i1, end, 0, 0);
                if(j0 > lat_edge(&w, i0, 0)) lat_rest(&w, i0, i1, -1, j0);
            }
            l->cnt[!bars] = w.cnt;
        }
        ctpk_mesh_t g = *m;
        g.first_vertex = g.first_index = (uint32_t)w.at; g.vertex_count = g.index_count = g.triangle_count = l->cnt[!bars]; g.u_scale = g.v_scale = 1.0f / LAT_UV; g.list = (uint8_t)list;
        mesh(&l->c, &g, 0, 0, 0);
    }
}

/* 0x31E70(10, 0.5, frame): 16 bones go up and down by 100 sin + 50 cos, 1/8 and 1/4 turn from one to the next */
static void cloud_move(void) {
    const ctpk_dir_t *d = &dir[item[cloud_item].chunk];
    const ctpk_chunk_t *c = (const ctpk_chunk_t *)chunk[item[cloud_item].chunk];
    ctpk_vertex_t *v = (ctpk_vertex_t *)(chunk[item[cloud_item].chunk] + c->vertex_offset);
    float a = (float)(frame * 512 & 0xffff) * TURN, b = (float)(frame * 384 & 0xffff) * TURN, k = 1.0f / (127.0f * d->scale);
    float m0 = 100.0f * k * fsin(a), m1 = 100.0f * k * fcos(a), m2 = 50.0f * k * fcos(b), m3 = -50.0f * k * fsin(b);
    int16_t y[CLOUDS];
    for(int i = 0; i < CLOUDS; i++) { const int8_t *t = &cloud_tab[i][2]; y[i] = (int16_t)(t[0] * m0 + t[1] * m1 + t[2] * m2 + t[3] * m3); }
    for(uint32_t i = 0; i < c->vertex_count; i++) v[i].y = y[cloud[i]];
}

int scenery_draw(int list, pvr_dr_state_t *dr, int max_verts) {
    static matrix_t mv __attribute__((aligned(32)));
    float sway = fsin(wrapped(70, 0));            /* the original adds 1, a whole tile */
    static uint32_t cloud_now = ~0u;
    int before = cd_stat.sent;                          /* cd_indexed() counts there, too; the caller adds what is returned */
    drp = dr; sent = 0; cap = max_verts;
    for(int i = 0; i < nitem; i++) {
        const scn_item_t *it = &item[i];
        const ctpk_dir_t *d = &dir[it->chunk];
        const ctpk_chunk_t *c = (const ctpk_chunk_t *)chunk[it->chunk];
        const ctpk_mesh_t *m = (const ctpk_mesh_t *)(c + 1);
        int back = it->flags & SCN_BACK, loaded = 0;
        float side = eye[0] - it->pos[0];
        if(it->flags & SCN_JITTER) {                    /* water: while the near plane cuts holes into the nearer wall, the farther one stands for both; looking along them, both are drawn */
            float n = fabsf(view[0][3]), l = 1.0f - n * n, f = 0;
            for(int k = 0; k < 3; k++) { float r = view[k][0] - 320.0f * view[k][3]; f += r * r; }     /* focal length squared; 400: from the middle of the screen to its corner */
            if(fabsf(side) < 5.5f + NEAR_W * (n + 400.0f * fsqrt((l > 0 ? l : 0) / (f + 1.0f)))) side = fabsf(side) > 5.5f && n > 0.35f ? -side : 0;
        }
        int across = (int)floorf(side), along = (int)floorf(eye[2] - it->pos[2]);
        place_t pl;
        if(!(list == CTPK_LIST_OP ? c->op_count : list == CTPK_LIST_PT ? c->pt_count : c->tr_count)) continue;
        if(it->dist > 0) { float x = eye[0] - it->pos[0], z = eye[2] - it->pos[2]; if(x * x + z * z > it->dist * it->dist) continue; }
        if(i == cloud_item && cloud_now != frame) { cloud_now = frame; cloud_move(); }
        place(it, pl);
        float big = it->scale[0] > it->scale[1] ? it->scale[0] : it->scale[1], u = 0, v = 0;
        if(it->scale[2] > big) big = it->scale[2];
        if(it->flags & SCN_JITTER) u = (float)((frame / 2 % 30 * 73 + 29) % 97) / 97.0f;
        else {
            uint32_t f = frame % 7200;                  /* every scroll repeats after 60 frames */
            u = it->du * f + it->su * sway; v = it->dv * f + it->sv * sway;
            u -= (int)u; v -= (int)v;
        }
        for(int j = 0; j < c->mesh_count; j++, m++) {
            float o[3], p[3];
            int steel = m->list == CTPK_LIST_PT && list == CTPK_LIST_OP && m->flags & CTPK_MESH_LATTICE && lat;
            if(m->list != list && !steel) continue;
            if(m->reserved) {                           /* drawn only for a camera in this range; its ends -32768 and 32767 mean: no end */
                int q = m->flags & CTPK_MESH_RANGE_Z ? along : across, lo = (int16_t)m->reserved, hi = (int32_t)m->reserved >> 16;
                if((q < lo && lo > -32768) || (q >= hi && hi < 32767)) continue;
            }
            for(int k = 0; k < 3; k++) o[k] = d->origin[k] + m->center[k] * d->scale;
            for(int k = 0; k < 3; k++) p[k] = o[0] * pl[0][k] + o[1] * pl[1][k] + o[2] * pl[2][k] + pl[3][k];
            if(!visible(p, m->radius * d->scale * big + (i == cloud_item ? 150.0f : 0.0f), back)) continue;
            if(!loaded) {
                loaded = 1;
                for(int r = 0; r < 4; r++) {
                    float a[4] = { r == 0, r == 1, r == 2, 0 }, w[4];
                    if(r < 3) for(int k = 0; k < 3; k++) w[k] = pl[r][k] * d->scale;
                    else { for(int k = 0; k < 3; k++) a[k] = d->origin[k]; for(int k = 0; k < 3; k++) w[k] = a[0] * pl[0][k] + a[1] * pl[1][k] + a[2] * pl[2][k] + pl[3][k]; }
                    w[3] = r == 3;
                    for(int k = 0; k < 4; k++) mv[r][k] = w[0] * view[0][k] + w[1] * view[1][k] + w[2] * view[2][k] + w[3] * view[3][k];
                }
                mat_load(&mv);
            }
            if(steel || (lat && m->flags & CTPK_MESH_LATTICE)) lattice(c, m, d, list); else mesh(c, m, back, u, v);
        }
    }
    cd_stat.sent = before;
    return sent;
}
