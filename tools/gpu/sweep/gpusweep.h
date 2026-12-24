/* gpusweep.h - included by the patched host.c: at chosen steps after the taxi was put on a place, the GPU model works out the picture that was just sent. One CSV line each */
#include "pvrmodel.h"
int gs_n, gs_step = -1, gs_view; float gs_p[200000][5]; int gs_len = 26;
static float gs_strict = 13; int gs_hop, gs_drift, gs_wet; float gs_vel; int fx_test_water(void); extern int fx_pixels;
static int gs_eval[16] = { 8, 24 }, gs_ne = 2, gs_from, gs_to = 1 << 30, gs_all; static double gs_last; static FILE *gs_f; static float gs_keep = 1e9f;
static void gs_load(const char *fn) { FILE *f = fopen(fn, "rb"); gs_n = f ? (int)fread(gs_p, 20, 200000, f) : 0; if(!gs_n) { printf("no places in %s\n", fn); exit(2); } }
int gs_first(void) { return gs_from; }
int gs_end(void) { return gs_to < gs_n ? gs_to : gs_n; }
static uint64_t gs_time(void) { return (uint64_t)(gs_last * 1e6); }
static void gs_model(int strict, pm_result *r) {
    pm_bypass = strict; pm_c.miss[1] = strict ? 31 : 16; pm_run(ta, tn < sizeof ta ? tn : sizeof ta, vram, r, NULL);
}
static void gs_picture(void) {
    static pm_result a, b; float p[3], r[3][3]; int go = 0; extern void gs_done(void); static int was = -1;
    if(gs_step < 0) return;
    for(int i = 0; i < gs_ne; i++) go |= gs_step == gs_eval[i] && was != gs_view * 1000 + gs_step;
    if(!go) return;
    was = gs_view * 1000 + gs_step;
    if(!gs_f) { char n[600]; snprintf(n, sizeof n, "%s/gpu.csv", out); gs_f = fopen(n, "w"); fprintf(gs_f, "view,step,x,y,z,dx,dz,cx,cy,cz,a,b,tiles,isp_op,isp_pt,isp_tr,px_op,px_pt,px_tr,tex,n_op,n_pt,n_tr,lay_pt,lay_tr,verts,fx,water,head,par\n"); }
    gs_model(0, &a); gs_last = a.ms[1]; double s = 0; if(a.ms[1] > gs_strict || gs_all) { gs_model(1, &b); s = b.ms[1]; }
    drive_pose(p, r); const float *q = gs_p[gs_view];
    fprintf(gs_f, "%d,%d,%.1f,%.1f,%.1f,%.4f,%.4f,%.1f,%.1f,%.1f,%.3f,%.3f", gs_view, gs_step, q[0], q[1], q[2], q[3], q[4], p[0], p[1], p[2], a.ms[1], s);
    for(int i = 0; i < 8; i++) fprintf(gs_f, ",%.3f", a.part[1][i]);
    fprintf(gs_f, ",%ld,%ld,%ld,%d,%d,%d,%d,%d,%d,%d\n", a.px_op, a.px_pt, a.px_tr, a.max_pt, a.max_tr, a.nvert, fx_pixels, fx_test_water(), a.nhead, (int)a.param_bytes); fflush(gs_f);
    if(a.ms[1] > gs_keep || s > gs_keep) { snprintf(want, sizeof want, "v%05d_%02d", gs_view, gs_step); picture(); }
}
static int gs_set(const char *s) {
    if(!strncmp(s, "places=", 7)) gs_load(s + 7); else if(!strncmp(s, "from=", 5)) gs_from = atoi(s + 5); else if(!strncmp(s, "to=", 3)) gs_to = atoi(s + 3); else if(!strncmp(s, "keep=", 5)) gs_keep = atof(s + 5); else if(!strncmp(s, "hop=", 4)) gs_hop = atoi(s + 4); else if(!strncmp(s, "drift=", 6)) gs_drift = atoi(s + 6); else if(!strncmp(s, "wet=", 4)) gs_wet = atoi(s + 4); else if(!strncmp(s, "vel=", 4)) gs_vel = atof(s + 4); else if(!strncmp(s, "all=", 4)) gs_all = atoi(s + 4);
    else if(!strncmp(s, "len=", 4)) gs_len = atoi(s + 4); else if(!strncmp(s, "eval=", 5)) { gs_ne = 0; for(const char *q = s + 4; q && gs_ne < 16; q = strchr(q + 1, ',')) gs_eval[gs_ne++] = atoi(q + 1); } else return 0;
    return 1;
}
