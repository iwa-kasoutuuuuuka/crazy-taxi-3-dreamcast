/* pvr_tool.c - runs the model on TA dumps.  pvr_tool out.csv a.ta a.vram [b.ta b.vram ...]   writes a.ta.maps (raw floats) too
 * pvr_tool --test : synthetic pictures whose times were measured by others on a console (docs/PVR_NOTES.md) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "pvrmodel.h"
static uint8_t *file(const char *n, size_t *len) { FILE *f = fopen(n, "rb"); if(!f) { perror(n); exit(1); } fseek(f, 0, 2); *len = ftell(f); rewind(f); uint8_t *p = malloc(*len + 32); if(fread(p, 1, *len, f) != *len) exit(1); fclose(f); return p; }
static uint8_t tb[8 << 20]; static size_t tn;
static void hdr(int list, int tex, uint32_t tsp, uint32_t tcw) { uint32_t w[8] = { 0x80840002u | list << 24 | (tex ? 8 : 0), 6u << 29 | (tex ? 1u << 25 : 0), tsp, tcw }; memcpy(tb + tn, w, 32); tn += 32; }
static void quad(float x0, float y0, float x1, float y1, float z, float u, float v) {
    for(int i = 0; i < 4; i++) { uint32_t w = i == 3 ? 0xf0000000u : 0xe0000000u, c = 0x80ffffff; float f[5] = { i & 1 ? x1 : x0, i & 2 ? y1 : y0, z, i & 1 ? u : 0, i & 2 ? v : 0 }; memcpy(tb + tn, &w, 4); memcpy(tb + tn + 4, f, 20); memcpy(tb + tn + 24, &c, 4); memset(tb + tn + 28, 0, 4); tn += 32; }
}
static void show(const char *s, const char *real) {
    static uint8_t *vr; if(!vr) { vr = malloc(8 << 20); for(int i = 0; i < 8 << 20; i++) vr[i] = rand(); }
    pm_result r; pm_run(tb, tn, vr, &r, NULL); printf("%-58s model %6.2f / %6.2f / %6.2f ms   console %s\n", s, r.ms[0], r.ms[1], r.ms[2], real); tn = 0;
}
int main(int c, char **v) {
    if(c > 1 && !strcmp(v[1], "--test")) {
        show("empty picture", "3.15");
        hdr(2, 0, 0x94000000 | 1 << 13, 0); quad(0, 0, 640, 480, 0.1f, 0, 0); show("one translucent layer over everything", "3.15 + 3.1 = 6.25");
        hdr(2, 0, 0x94000000 | 1 << 13, 0); for(int i = 0; i < 256; i++) quad(320, 224, 352, 256, 0.1f + i * 0.001f, 0, 0); show("256 translucent layers on one tile, sorted", "6.4");
        uint32_t t1024 = 7 << 3 | 7 | 1 << 13, tc = 1u << 27;
        hdr(0, 1, t1024, tc); quad(0, 0, 256, 256, 0.1f, 1, 1); show("1024 texture, 16 bit twiddled, on 256 x 256 (1/16 area)", "23.5 (21 x the 1:1 case)");
        hdr(0, 1, t1024, tc); quad(0, 0, 256, 256, 0.1f, 0.25f, 0.25f); show("the same 256 x 256 pixels at 1:1", "about 1.1 without the empty picture");
        return 0;
    }
    if(c < 4) return 2;
    FILE *o = fopen(v[1], "w");
    fprintf(o, "name,low,mid,high,nvert,nhead,strips,tris,culled,off,tri_op,tri_pt,tri_tr,tt_op,tt_pt,tt_tr,tt_cull,px_op,px_bg,px_pt,px_tr,op_layers,miss,code,max_pt,max_tr,tr4,ta_bytes,param_bytes,opb_op,opb_pt,opb_tr,opb_extra,nomip1,nomip2,nomip4,nomipx,fmt_vq,fmt_16,fmt_rows,fmt_none,trilinear,mip");
    for(int i = 0; i < 8; i++) fprintf(o, ",m%d", i); fprintf(o, "\n");
    for(int i = 2; i + 1 < c; i += 2) {
        size_t n, m; uint8_t *t = file(v[i], &n), *vr = file(v[i + 1], &m); static pm_result r; static pm_maps mp; char b[1024];
        pm_run(t, n, vr, &r, &mp);
        fprintf(o, "%s,%.3f,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%d,%d,%ld,%zu,%zu,%d,%d,%d,%d,%.0f,%.0f,%.0f,%.0f,%ld,%ld,%ld,%ld,%ld,%ld", v[i], r.ms[0], r.ms[1], r.ms[2], r.nvert, r.nhead, r.strips, r.tris, r.tris_cull, r.tris_off,
            r.tri_list[0], r.tri_list[1], r.tri_list[2], r.tri_tile[0], r.tri_tile[1], r.tri_tile[2], r.cull_tile, r.px_op, r.px_bg, r.px_pt, r.px_tr, r.px_op_layers, r.miss, r.code, r.max_pt, r.max_tr, r.tr_full, r.ta_bytes, r.param_bytes, r.opb_max[0], r.opb_max[1], r.opb_max[2], r.opb_extra,
            r.min_pix[0], r.min_pix[1], r.min_pix[2], r.min_pix[3], r.px_fmt[0], r.px_fmt[1], r.px_fmt[2], r.px_fmt[3], r.px_trilinear, r.px_mip);
        for(int k = 0; k < 8; k++) fprintf(o, ",%.3f", r.part[1][k]); fprintf(o, "\n");
        snprintf(b, sizeof(b), "%s.maps", v[i]); FILE *f = fopen(b, "wb"); fwrite(&mp, 1, sizeof(mp), f); fclose(f);
        free(t); free(vr);
    }
    fclose(o); return 0;
}
