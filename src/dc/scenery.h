/* scenery.h - sky dome, sea and objects the original places by code (docs/SCENERY.md).  Data: build/data/{ac,lv,sa}.sky */
#ifndef SCENERY_H
#define SCENERY_H
#include <kos.h>
#include "ctpack.h"

enum { SCN_BACK = 1, SCN_FOLLOW = 2, SCN_JITTER = 4, SCN_LAMP_BASE = 8, SCN_LAMP_HEAD = 16, SCN_WATER = 32 };

typedef struct {                    /* 64 bytes, table at header.reserved[0], count header.reserved[1] */
    float pos[3], scale[3];
    float dist;                     /* drawn when the camera is nearer than this on the ground plane, 0 = always */
    float du, dv;                   /* texture scroll, tiles per 1/60 s */
    float su, sv;                   /* texture sway: 1 + s * sin(frame * 70 / 65536 turn) */
    float roty, rotz, angle;        /* 65536 = one turn; speeds per 1/60 s, start angle about Y */
    uint32_t chunk, flags;
} scn_item_t;

/* file name on any KOS file system, or an image in memory (32-byte aligned; may be freed afterwards).  0 = failed, nothing kept. */
int  scenery_load_file(const char *fn);
int  scenery_load_mem(const void *image, size_t size);
void scenery_free(void);            /* after pvr_wait_ready() */

/* Once per frame, before scenery_draw.  view: KOS matrix (row vectors) from WORLD coordinates to
 * X = 320 w + focal * right, Y = 240 w - focal * up, unused, w = distance along the view direction: x = X / w, y = Y / w.
 * frame: time in 1/60 s.  far_dist <= 0: distance used by the original. */
void scenery_begin(const matrix_t view, const float eye[3], uint32_t frame, float far_dist);

/* Inside an open list (CTPK_LIST_OP, _PT or _TR); max_verts = TA entries (32 bytes) that may still be sent.
 * Returns the number sent.  CTPK_LIST_OP must be the FIRST thing in the opaque list: the dome overwrites the depth of the whole sky.
 * The matrix register XMTRX is overwritten. */
int  scenery_draw(int list, pvr_dr_state_t *dr, int max_verts);

void scenery_turn(const float at[3], int angle);    /* the object that stands there: its angle about y, 65536 = full turn. The turntables of the trams (rail_ref.c) */
/* cut-outs of the scenery only where they can be seen (viewer/clips.c): gets the corners as x * w, y * w, w, code, 16 bytes each, n indices with CTPK_STRIP_END, and gives up to 4 boxes of tiles: first column, first row, last column, last row.
 * NULL = everywhere */
extern int (*scenery_box)(const float *xyw, const uint16_t *ix, int n, float zk, int8_t box[4][4]);
extern int scenery_tris, scenery_dropped;   /* since scenery_begin */
#endif
