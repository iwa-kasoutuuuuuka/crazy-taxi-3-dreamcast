/* cores.h - leaf cards of Crazy X 2-I whose solid middle is drawn as an opaque face near by, and what those middles hide.  Description: docs/GPU.md, data: tools/gpu/leaf_cores.py */
#ifndef CORES_H
#define CORES_H
#include "ctpack2.h"
#define CTPK2_CORE CTPK2_PAINT1         /* in a chunk of a stage, where nothing is painted.  Opaque list: middle of the cut-out mesh `reserved`; cut-out list: what lies round it.  The n-th middle belongs to the n-th ring from the end */
void cores_reset(void);                 /* another course */
void cores_frame(const float eye[3], const float fwd[3], const float rgt[3], const float upv[3], const ctpk_dir_t *dir, int n, void *(*chunk)(int));     /* once per picture, behind cd_collect() */
void cores_clipped(int cap);            /* in the cut-out list, behind cd_draw_city() */
extern int cores_clip;                  /* 1 = large cut-outs only in the tiles where they can be seen (user tile clip of the graphics chip), 0 = all of their tiles */
#endif
