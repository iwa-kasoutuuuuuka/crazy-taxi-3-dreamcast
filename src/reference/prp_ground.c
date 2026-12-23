/* PrpGround / TfGround の実装: 元の 0x2A2D0 と同じ規則で、足元の面の属性、高さ、法線を .cl2(src/dc/col2.h)から返す。user = Col2 *
 * 検証: tools/peds_check.py ground */
#include <math.h>
#include "prp.h"
#include "col2.h"
/* 0x297F0: 真上から見た内外判定と高さ */
static int faceY(const COL2_FACE *f, const PrpVec *p, float *y) {
    float dx = f->v[0].x - p->x, dz = f->v[0].z - p->z, ax, az, bx, bz, cx, cz; int i, k = f->nv == 3 ? 1 : 0;
    if (f->rad * f->rad < dx*dx + dz*dz) return 0;
    cx = ax = f->v[k].x - p->x; cz = az = f->v[k].z - p->z;
    for (i = k + 1; i <= 4; i++) { bx = i == 4 ? cx : f->v[i].x - p->x; bz = i == 4 ? cz : f->v[i].z - p->z; if (ax*bz - bx*az < 0) return 0; ax = bx; az = bz; }
    *y = -(f->n.x*p->x + f->n.z*p->z + f->d) / f->n.y; return 1;
}
int prpGroundCol2(void *user, const PrpVec *p, float tol, float *yOut, PrpVec *n) {
    Col2 *c = (Col2 *)user; int i, k = 0, ng, na, below = 0, best = 0, cur, prev; float yb = -3.402823466e38f, lo = 3.402823466e38f, y, ys[80]; const COL2_FACE *fs[80], *f;
    i = (int)floorf(p->x / c->size) - c->x0 + c->nx * ((int)floorf(p->z / c->size) - c->z0); if (i < 0 || i >= c->count || !(f = col2_cell(c, i, &ng, &na))) return -1;
    for (i = 0; i < ng && k < 80; i++) {
        if (!faceY(&f[i], p, &y) || f[i].attr == 13) continue;
        if (y > yb && y <= p->y) { yb = y; below = k; }             /* p より下で一番高い面 */
        if (y < lo) { lo = y; best = k; }                           /* 無ければ一番低い面 */
        ys[k] = y; fs[k++] = &f[i];
    }
    if (!k) return -1;
    if (yb < lo) cur = best; else { lo = p->y; cur = below; }
    do { prev = cur; for (i = k - 1; i >= 0; i--) if (ys[i] > lo && lo + tol >= ys[i]) { lo = ys[i]; cur = i; } } while (cur != prev);     /* tol 以内で上の面へ登る */
    *yOut = ys[cur]; n->x = fs[cur]->n.x; n->y = fs[cur]->n.y; n->z = fs[cur]->n.z; return fs[cur]->attr;
}
