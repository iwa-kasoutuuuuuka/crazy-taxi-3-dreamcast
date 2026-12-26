/* citydraw.h - draws version 2 packs (ctpack2.h) straight into the PVR store queues.  See docs/RENDER.md. */
#ifndef CITYDRAW_H
#define CITYDRAW_H
#include "ctpack2.h"

extern float cd_focal;                  /* 240 / tan(half the vertical angle); 415.692 = 60 degrees, as the original (docs/CAMERA.md). Replay cameras change it */
/* runs for every mesh: the place of these and of all other functions that a picture needs is in viewer/places.ld */
#define CD_NEAR
#define FOCAL cd_focal                  /* for everything that is drawn */
void cd_matrix(const float rot[3][3], const float pos[3], float scale);         /* loads model -> screen: world = v * scale * rot + pos (row vectors), seen as given to cd_begin() */
void cd_view_angle(float degrees);      /* vertical, before cd_begin() */

typedef struct {
    int sent;                           /* 32-byte TA entries since cd_begin(), including those of cd_put() */
    int dropped;                        /* clusters left out because the list limit was reached */
    int tris;                           /* approximate */
    int chunks, meshes, clusters;       /* tested */
    int meshes_in, drawn, headers, slow;/* visible meshes, drawn clusters, headers sent, vertices on the near-plane path */
} cd_stats_t;
/* What is written or read for every mesh, in one place.  It starts at a multiple of 16 KB, the size of the data cache: the stack ends at one, so the two never push each other out.
 * Otherwise the place the linker happens to choose decides about up to 0.7 ms per picture (in the model of tools/hw) */
#define CD_SEEN 64
#define CD_RUNS 256
typedef struct { cd_stats_t stat; pvr_dr_state_t dr; float eye[3], fwd[3], rgt[3], upv[3], far; uint32_t last_hdr[4]; int lit, odd, sum;
    float margin_x, margin_y, focal, min_px, detail; int cull; uint32_t zone; float near_w;  /* copies for this picture, made by cd_begin() */
    int wet;                                                                                /* the colours of this mesh are multiplied by li_wet, slow() */
    float view[4][4] __attribute__((aligned(32)));                                          /* point relative to the eye -> clip space */
    struct { const ctpk2_mesh_t *m; int in; } seen[CD_SEEN];                                /* meshes and pieces of a mesh that are to be drawn, see draw_chunk() */
    int nverts, nears; struct cd_run { const ctpk2_vertex_t *v; int n; } run[CD_RUNS + 2];
    uint32_t wet_pad[7] __attribute__((aligned(32))), wet_k, wet_tab[128][2]; } cd_hot_t;   /* fast_wet(): colours made last, as in the pack and multiplied by wet_k */
extern struct cd_hot { cd_hot_t h; } cd_hot;
#define cd_stat cd_hot.h.stat
#define cd_dr   cd_hot.h.dr
extern int cd_guard;                    /* 1 = no corner farther than 1000 pixels beside the picture: triangles are cut there (slow, only for the measuring run of diag.c) */
extern int cd_cull;                     /* PVR culling mode: 3 = normal; 0 or 2 (debugging) also turn the cluster test off */
#ifndef CORE_CLIP
#define CORE_CLIP 0                     /* 1: large cut-outs are drawn only in the tiles where they can be seen (user tile clip, clips.c), the picture stays the same.  Off: 15 % fewer late pictures in falls, but 4 ms more for the processor, and never tried on a console.  docs/GPU.md, chapter 19 */
#endif
extern float cd_near;                   /* the city is cut off so near before the eye: 4, less for a camera that lies on the road */
extern float cd_min_px;                 /* spheres with a smaller radius on screen are skipped; 0 = off */

/* once after a chunk was read: checks it and puts VRAM addresses into its meshes. 1 = ok */
int  cd_fix_chunk(void *chunk, uint32_t size, const ctpk_texture_t *tex, const pvr_ptr_t *addr);

/* once, after cd_fix_chunk(), for things that move: meshes marked CTPK2_LIT get the light of the place (light.h) */
void cd_light_chunk(void *chunk);
extern float cd_detail_far;                             /* second textures (blend 2 * layer * picture) are drawn up to here, < 0 = none */

/* per frame: camera (unit vectors, rgt = fwd x up). Resets cd_stat. */
#define CD_ZONES 16                     /* leaves of Crazy X 2-I: cd_zones() clears the table and returns it (4 floats each: x, z, radius, height); radius 0 = no zones */
float *cd_zones(void);
extern int cd_hide;                     /* 1 = no such zones here: the mark CTPK2_ZONES means that the mesh is hidden (viewer/pvs.c) */
void cd_begin(const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], float far_dist);
/* per frame: picks the visible chunks, near ones first. chunk(i) returns the data or NULL while it is not loaded. */
void cd_collect(const ctpk_dir_t *dir, int n, const void *(*chunk)(int));
/* once after the table of a city was read: a sphere around every 8 chunks, neighbours in the file, so that cd_collect() can pass over 8 at once. Without it all are looked at */
void cd_groups(const ctpk_dir_t *dir, int n);

/* chunk k of those picked by cd_collect(), near ones first; NULL = no more */
void *cd_picked(int k);

/* per list, between pvr_list_begin/finish, after pvr_dr_init(&cd_dr). cap = limit for cd_stat.sent */
void cd_draw_city(int list, int cap);
/* one strip (nv vertices from the at-th of the mesh on) of the cut-out list of a chunk, in list 0 (then it must be solid there) or 1, only in the tiles box = first column, first row, last column, last row (viewer/cores.c) */
void cd_draw_boxed(const void *chunk, const ctpk_dir_t *d, const ctpk2_mesh_t *m, int at, int nv, const int8_t box[4], int list, int cap);
extern int (*cd_more)(int cap);          /* asked when the limit is reached: the new one, or the same; NULL = none */
/* one chunk with its own placement: world = v * scale * rot + pos (rot orthonormal, row vectors) */
void cd_draw_chunk(const void *chunk, int list, const float rot[3][3], const float pos[3], float scale, int cap);
/* packs whose chunks were not passed to cd_fix_chunk(): table texture number -> TCW word, paint = colour of the car, 0 = the taxi's: added to the number of textures with colour variants.  NULL = back to normal */
void cd_textures(const uint32_t *tcw, int paint);
uint32_t cd_tcw(const ctpk_texture_t *t, pvr_ptr_t addr);
/* pictures that change while driving lie in VRAM twice: n pairs { word in the chunks (cd_tcw), word of the copy to draw now }, read whenever a header of a marked mesh is sent. The table stays the caller's; n = 0: none.
 * cd_swap_chunk(): marks the meshes with these pictures, for every chunk of the city once after cd_swap(), before it is drawn. The other meshes cost nothing */
void cd_swap(const uint32_t (*pair)[2], int n);
void cd_swap_chunk(void *chunk);
void cd_put(uint32_t cmd, float x, float y, float z, float u, float v, uint32_t argb);
/* version 1 packs. cd_ready_chunk(): once per chunk, puts the finished ARGB8888 colour over alpha and normal of its vertices (they must not be used any other way afterwards).
 * cd_indexed(): n indices of a mesh, everything in front of the near plane, matrix loaded, header sent; u0, v0 are added to the place in the picture */
void cd_ready_chunk(ctpk_chunk_t *c);
#define CTPK_READY_MAGIC 0x524E4843u    /* "CHNR" */
void cd_indexed(const ctpk_vertex_t *vb, const uint16_t *ix, int n, float us, float vs, float zk, float u0, float v0);
int  cd_indexed_few(const ctpk_vertex_t *vb, const uint16_t *ix, int n, float us, float vs, float zk, const int16_t at[3], float r);      /* the same, both sides shown, if the ball at[] (chunk units), r (world) is small on the screen: without the triangles that hold no pixel. 0 = not small, nothing was sent */
#endif
