/* build/data/{ac,lv,sa}.prp のデータ表。作る側: tools/dc/convert_props.py、説明: docs/PEDS.md
 * .prp は普通の都市パック(ctpack.h)で、その header.reserved[0] がこの表の位置、[1] が長さ。表は4バイト境界に置く。 */
#ifndef PRP_H
#define PRP_H
#include <stddef.h>
#include <stdint.h>
#define PRP_MAGIC 0x52505443u       /* "CTPR" */
#define PRP_NOCHUNK 0xFFFFu

typedef struct { float x, y, z; } PrpVec;                           /* hit_ref.c の Vec3、traffic_ref.h の TfVec と同じ並び */
/* 地面。traffic_ref.h の TfGround と同じ約束(0x2A2D0): pos の足元の面の属性を返し、*y と *n に高さと法線を書く。無ければ -1 で、*y と *n は変えない */
typedef int (*PrpGround)(void *user, const PrpVec *pos, float tol, float *y, PrpVec *n);
int prpGroundCol2(void *col2, const PrpVec *pos, float tol, float *y, PrpVec *n);      /* prp_ground.c: .cl2 から。user に Col2 * を渡す */

typedef struct { float x, y, z, spread; uint16_t seed; uint8_t density, kind; } PrpSpawn;     /* 歩行者の出現点。地区の順 */
typedef struct { float x, y, z; uint16_t first, count; } PrpGroup;                            /* 小物の組 */
typedef struct { float x, y, z; uint16_t angle; uint8_t type, variant; } PrpItem;             /* 組の中の1個 */
typedef struct {                    /* 小物の種類 0x1D11C8 */
    float mass, radius, spin;       /* +18, +1C, +20 = 2.5/radius^2 */
    uint16_t vert, pitch;           /* 接触点の先頭、置いた時の X 軸回り */
    uint8_t nvert, cls;             /* 接触点の数、hit_ref.c の種類(25..28) */
    uint8_t model, state;           /* 模型の表の先頭、置いた時の状態 */
    uint32_t sound;                 /* 当たった時の音の番号 */
} PrpType;
typedef struct { float x, y, z, r; int32_t weight; } PrpVert;       /* r>=0 球、r<0 半径 -r の円盤 */
typedef struct { float x, y, z; uint32_t angle; } PrpFrag;          /* 破片の置き方 0x1D1B50(8個×8) 0x1D1F50(8) 0x1D1FD0(10) */

typedef struct {
    uint32_t magic, size, city, regions;
    float minx, minz, sx, sz;       /* 地区を探す 10×10 の格子 */
    uint32_t spawns, lists, groups, items, types, verts, models, pad0;
    uint32_t oSpawn, oFirst, oQuad, oIndex, oList, oGroup, oItem, oType, oVert, oFrag, oModel, oBill;
    uint32_t pad1[2];
} PrpHead;

static inline const void *prp_at(const PrpHead *h, uint32_t o) { return (const uint8_t *)h + o; }
/* 1 = 使える */
static inline int prp_ok(const void *d, size_t len) { const PrpHead *h = (const PrpHead *)d; return !((uintptr_t)d & 3) && len >= sizeof *h && h->magic == PRP_MAGIC && h->size <= len; }
#endif
