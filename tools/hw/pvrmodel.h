/* pvrmodel.h - cost model of the PowerVR2 (CLX2, 100 MHz) fed with a recorded TA stream and VRAM. See docs/HWMODEL.md.
 * All results are ESTIMATES: the constants below come from published measurements or are assumptions, no console was used. */
#ifndef PVRMODEL_H
#define PVRMODEL_H
#include <stdint.h>
#include <stddef.h>
#define PM_W 640
#define PM_H 480
#define PM_TILES 300
enum { PM_LOW, PM_MID, PM_HIGH, PM_CASES };
typedef struct {                /* cycles at 100 MHz, one value per case */
    double setup[PM_CASES];     /* ISP: least time per triangle and tile (rows covered if more) */
    double culled[PM_CASES];    /* ISP: triangle that faces away, per tile */
    double tsp_tri[PM_CASES];   /* TSP: per visible triangle and tile */
    double tr_pass[PM_CASES];   /* sorting: a translucent triangle is looked at up to so many times per tile */
    double miss[PM_CASES];      /* texture cache miss, 32 bytes */
    double code_miss[PM_CASES]; /* VQ code book miss, 8 bytes */
    double tile[PM_CASES];      /* fixed cost per tile */
    double serial[PM_CASES];    /* 0 = ISP and TSP work on different tiles at once, 1 = one after the other */
    double pt_pass[PM_CASES];   /* a cut-out triangle is looked at up to so many times per tile */
    double pt_wait[PM_CASES];   /* 1 = in tiles with cut-outs the ISP waits for the TSP */
    int lines, codes;           /* texture cache: 32-byte lines, code book entries */
    int pt_ref;                 /* alpha test */
} pm_const;
extern pm_const pm_c; extern int pm_bypass;     /* 1 (default since the 13th set) = the layers are shaded pass by pass over the tile, 0 = pixel by pixel */
#define PM_ACCT 20000
typedef struct { uint32_t isp, tsp, tcw; int list, tex; double tmp, isp_cy; long tt, frag, px, px0, px1, miss, code; } pm_acct;    /* middle case: ISP cycles, triangle-tile pairs, fragments, shaded pixels (of them transparent / solid), cache misses */
extern pm_acct *pm_ac; extern int pm_nac;
typedef struct {
    double ms[PM_CASES];
    double part[PM_CASES][8];   /* ms: 0 background+tiles, 1 ISP opaque, 2 ISP punch-through, 3 ISP translucent, 4 TSP opaque, 5 TSP punch-through, 6 TSP translucent, 7 texture stalls */
    int nvert, nhead, strips, tris, tris_cull, tris_off;
    int tri_list[3];                                    /* OP, PT, TR */
    long tri_tile[3], cull_tile;                        /* triangle-tile pairs */
    long px_op, px_bg, px_pt, px_tr, px_op_layers;      /* px_op_layers: opaque fragments before hiding */
    long miss, code;
    int max_pt, max_tr;                                 /* layers on one pixel */
    long tr_full;                                       /* pixels with 4 or more translucent layers */
    size_t ta_bytes, param_bytes;                       /* sent; written to the vertex buffer (strips are cut to Strip_Len triangles) */
    int opb_max[3], opb_extra;                          /* most object pointers in one tile; bytes of overflow blocks needed */
    int tr_tile_max;                                    /* most translucent triangles in one tile: what the chip has to sort there */
    int opb_tiles[3];                                   /* tiles that need an overflow block */
    double min_pix[4];                                  /* textured pixels by minification without mipmaps: <1, <2, <4, more texels per pixel (one axis) */
    long px_fmt[4];                                     /* VQ, 16 bit twiddled, 16 bit in rows, no texture */
    long px_trilinear, px_mip;
} pm_result;
typedef struct { float shade[PM_H][PM_W]; uint8_t layers[PM_H][PM_W], opl[PM_H][PM_W]; float tile[PM_CASES][15][20]; float isp[15][20], tsp[15][20]; } pm_maps;
/* what every tile gave the model, to fit the constants (tools/hw/feat.c): rows[list][r] = triangles that cover r rows in it (0 = more than 32), then facing away, passes needed, shaded pixels, visible triangles, misses */
typedef struct { uint16_t rows[3][33]; int cull[3], pass[3], px[3], vis[3], miss[3], code[3]; } pm_tile;
extern pm_tile *pm_tl;          /* PM_TILES of them, column by column as drawn; NULL = off */
/* 0 = ok. maps may be NULL */
int pm_run(const uint8_t *ta, size_t n, const uint8_t *vram, pm_result *r, pm_maps *maps);
#endif
