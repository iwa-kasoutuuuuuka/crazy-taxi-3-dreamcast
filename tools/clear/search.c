/* search.c - looks for a drive that clears a stage of Crazy X with the controller only (docs/CRAZYX2.md 11). hook.py includes it in a copy of viewer.c, before main(); cs_main() takes over at the first step of the drive.
 * The game goes on without pictures; its whole memory is saved and put back (every page it writes to), so thousands of short pieces of driving can be tried from the same moment.
 * A piece: steer at the next point of the way with a random error, random speed, hop, dash, drift. The best BEAM pieces of every KIDS go on (beam search over time).
 * What a person can do: pedals and buttons change every 4 steps (67 ms) at the most, the stick every STICK steps. Everything goes through prog_pad() and pad_wheel() like the answers of a controller.
 * Settings (environment, see cs_main()): LIMIT seconds, SEED, BEAM kept, KIDS tried for each of them, T steps of a piece (40), HEAD = cost of a radian away from the way, ADV = steps of the present speed that count as done,
 *   SLOW DASH HOP WILD REV = how often in %, NAV=1 way over a grid (cities), ORDER = the order of the places of S-S, EXTRA = more time (not honest), CS_PLAY = plays an input file (CS_SAY=1 tells what happens, CS_CAR=file for orig.py).
 * The output is a stepinput= file of tools/regress/host/host.c: STEP BUTTONS STICK LEFT RIGHT. The first lines end the self-driving demo of start.txt. */
#include <signal.h>
#include <errno.h>
#include <sys/mman.h>
#include <stdlib.h>
#undef printf
#include "crazyx_tab.h"
int cs_pin(int i, float *o);
extern int cs_quiet; void cs_alone(void); double *cs_clk(void); int __real_drive_step(int, int, int, int, int, int);
int nav_build(const float *q, const int *nv, int n, const float *w, int nwall, float ax, float az, float bx, float bz, float step); int nav_field(const float *t, float *out, int *nx_); float nav_aim(const float *f, const int *n, const float *p, int cs_steps, float *o); void nav_pen(const float *p, float r, float v);
typedef struct { int8_t x; uint8_t l, r, b; } CPad;                       /* b: 1 D (B), 2 R (A), 4 hop (Y) */
static int cs_steps;
#define PG 4096
#define MAXT 128
typedef struct { int snap, seg, used; float score, key[4]; } CNode;
typedef struct { int up, n; CPad p[MAXT]; } CSeg;
typedef struct { float f, *cost; int *next; float t[5]; } CField;
/* everything of the search lies outside the memory of the game */
static struct cs_t {
    char *lo[3], *hi[3]; int npage; char **page; char *base;             /* pages the game wrote to since the start, and what was in them */
    char *slots; int *slotn, cap, nslot, *freeslot, nfree; CSeg *seg; int nseg; uint32_t rnd; char alt[65536];
    int stage, rule, steps0, io_at, stick, drift; CField f[48]; int nf; char *arena; const float *line; int nline; double t0; int belt; float turn; int near, pick, cur; float run, head, rev, vj;
    float best; int hurt;
} *S;
void *cs_mem(size_t n) { void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if(p == MAP_FAILED) { perror("mmap"); _exit(1); } return p; }
#define SAY(...) do { char b_[900]; int n_ = snprintf(b_, sizeof b_, __VA_ARGS__); if(write(1, b_, n_ < 900 ? n_ : 899)) {} } while(0)
static uint32_t cr(void) { uint32_t r = S->rnd; r ^= r << 13; r ^= r >> 17; r ^= r << 5; return S->rnd = r; }
static float cu(float a, float b) { return a + (b - a) * (float)(cr() >> 8) / 16777216.0f; }
static int cs_env(const char *n, int d) { const char *v = getenv(n); return v ? atoi(v) : d; }
static void cs_fault(int sig, siginfo_t *i, void *u) {
    char *a = (char *)((uintptr_t)i->si_addr & ~(uintptr_t)(PG - 1)); (void)u;
    if(!((a >= S->lo[0] && a < S->hi[0]) || (a >= S->lo[1] && a < S->hi[1]) || (a >= S->lo[2] && a < S->hi[2])) || S->npage >= 20000) { SAY("FAULT %d at %p, %d pages\n", sig, i->si_addr, S->npage); signal(sig, SIG_DFL); return; }
    memcpy(S->base + (size_t)S->npage * PG, a, PG); S->page[S->npage++] = a; mprotect(a, PG, PROT_READ | PROT_WRITE);
}
static int cs_save(int s) {
    if(s < 0) { if(!S->nfree) { SAY("no slot\n"); _exit(1); } s = S->freeslot[--S->nfree]; }
    if(S->npage > S->cap) { SAY("too many pages: %d\n", S->npage); _exit(1); }
    char *q = S->slots + (size_t)s * S->cap * PG; S->slotn[s] = S->npage; for(int i = 0; i < S->npage; i++) memcpy(q + (size_t)i * PG, S->page[i], PG); return s;
}
static void cs_load(int s) {
    char *q = S->slots + (size_t)s * S->cap * PG; int n = S->slotn[s];
    for(int i = 0; i < S->npage; i++) memcpy(S->page[i], (i < n ? q : S->base) + (size_t)i * PG, PG);
}
static void cs_drop(int s) { S->freeslot[S->nfree++] = s; }
/* courses of plates in the air: x0 x1 z0 z1 height, in the order they are for */
static const float P_1L[13][5] = {{-300,300,-1300,200,0},{-1200,300,-2200,-1600,50},{-2100,-1500,-2200,-700,100},{-2100,-500,-400,200,150},{-200,300,-1400,0,200},{-1300,100,-2200,-1700,250},{-2100,-1600,-3250,-1850,300},{-1850,-450,-3900,-3400,350},{-200,200,-3750,-2350,400},{-1400,-100,-2100,-1700,450},{-2100,-1700,-3300,-2000,500},{-1900,-500,-3900,-3500,550},{-700,-200,-3200,-2700,600}};
static const float P_2B[9][5] = {{-600,600,-1600,400,0},{-600,600,-3300,-1900,60},{-600,600,-1600,-400,120},{-600,600,-3100,-1900,180},{-600,600,-1600,-600,240},{-600,600,-2900,-1900,300},{-600,600,-1600,-800,360},{-600,600,-2700,-1900,420},{-600,600,-1600,-1200,480}};
static const float P_2E[10][5] = {{-900,900,-1100,400},{-2300,-500,-2950,-1450},{-3700,-1900,-1050,450},{-5100,-3300,-3000,-1500},{-6500,-4700,-1000,500},{-7900,-6100,-3050,-1550},{-9300,-7500,-950,550},{-10700,-8900,-3100,-1600},{-12100,-10300,-900,600},{-13500,-11700,-3150,-1650}};   /* bowls, the lips at 150 */
static const float R_1J[9][2] = {{0,-1650},{-350,-5250},{100,-8850},{300,-12450},{-150,-16050},{300,-19650},{-200,-23250},{200,-26850},{0,-30450}};      /* ramps: x, foot */
static int cs_fell, cs_leg, cs_plate;                                                      /* the last one the car stood on; goes back with the state of the game */
static int cs_idx = -1;                                                  /* the same on a line: the nearest point, not far from the one before (else a car that falls beside a bend is ahead of the others) */
static const float (*cs_plates(int *n))[5] { if(S->stage == 11) return *n = 13, P_1L; if(S->stage == 13) return *n = 9, P_2B; if(S->stage == 16) return *n = 10, P_2E; return *n = 0, NULL; }
/* one step, as in the loop of main(). The files of the figures come as late as they would */
static void cs_step(CPad c) {
    static int due; static double at; ProgPad pad; double *k = cs_clk();
    prog_pad(c.r, c.l, c.b >> 1 & 1, c.b & 1, c.b >> 2 & 1, &pad); wheel = pad_wheel(wheel, c.x, 0, 0);
    if(have_game && go.phase == GP_COUNTDOWN && go.countdown == 1) drive_hold(0);
    int fell = __real_drive_step(wheel, pad.accel, pad.brake, pad.gear_d, pad.gear_r, pad.hop); step_world(fell); cs_steps++;
    { int n; const float (*q)[5] = cs_plates(&n); const float *p = car_now.pos; float h = S->stage == 16 ? 200 : 20;
      if(q && car_now.grounded) { int i = cs_plate; while(i < n && !(fabsf(p[1] - q[i][4]) < h && p[0] > q[i][0] - 20 && p[0] < q[i][1] + 20 && p[2] > q[i][2] - 20 && p[2] < q[i][3] + 20)) i++; if(i < n) cs_plate = i; else if(p[1] < q[cs_plate][4] - 25 || S->stage == 16) cs_fell = 1; } }
    if(S->nline && (car_now.grounded || cs_idx < 0)) {
        float bd = 1e30f; const float *p = car_now.pos; int from = cs_idx < 0 ? 0 : cs_idx - S->near, to = cs_idx < 0 ? S->nline : cs_idx + S->near + 1, b = 0; if(from < 0) from = 0; if(to > S->nline) to = S->nline;
        for(int i = from; i < to; i++) { const float *q = S->line + 3 * i; float x = q[0] - p[0], y = (q[1] - p[1]) * 1.5f, z = q[2] - p[2], u = x * x + y * y + z * z; if(u < bd) bd = u, b = i; }
        cs_idx = b;
    }
    if(S->rule == CXR_RING) {                                             /* 1 = over the edge, 2 = up the ramp, 0 = in the middle again */
        static int was; const float *p = car_now.pos; if(cxg.value > was + 1 || (cs_leg && cxg.value > was)) cs_fell = 1;      /* no backing in and out of the ring */
        if(cs_leg == 0 && p[2] > 160) { if(cxg.value == was) cs_fell = 1; was = cxg.value; cs_leg = 1; } else if(cs_leg == 1 && p[2] < -300) cs_leg = 2; else if(cs_leg == 2 && p[2] < -600 && fabsf(p[0]) < 170) cs_leg = 0;
    }
    double t = *k; if(due && cs_steps >= due) { due = 0; pas_ask = 2; }
    if(pas_ask == 1 && !due) { for(volatile char *q = (volatile char *)pas_dst; q < (char *)pas_dst + pas_max; q += PG) *q = *q; ((volatile char *)pas_dst)[pas_max - 1] = ((volatile char *)pas_dst)[pas_max - 1]; read_pass(); due = cs_steps + 1 + (int)((*k - t) * 60 + .999); pas_ask = 3; } else if(vo.job == 1) read_voice();
    *k = t + 1 / 60.0; (void)at;
}
/* ---------------------------------------------------------------- the way */
static void cs_nav(const char *dir, const char *file, float step) {
    char fn[400]; long n; snprintf(fn, sizeof fn, "%s/%s.col", dir, file); FILE *f = fopen(fn, "rb"); if(!f) { SAY("no %s\n", fn); return; }
    fseek(f, 0, 2); n = ftell(f); rewind(f); char *d = cs_mem(n); if(fread(d, 1, n, f)) {} fclose(f);
    const int *h = (int *)(d + 4); int cells = h[3], faces = h[4], idx = h[5], m = 0; const float *A = (float *)(d + 160 + cells * 12 + idx * 4); float *q = cs_mem(48 * faces), lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }; int *nv = cs_mem(4 * faces);
    for(int i = 0; i < faces; i++, A += 19) if(A[1] > .55f) { memcpy(q + 12 * m, A + 5, 48); nv[m++] = 4; for(int k = 0; k < 3; k++) { float x = A[5 + 3 * k], z = A[7 + 3 * k]; if(x < lo[0]) lo[0] = x; if(x > hi[0]) hi[0] = x; if(z < lo[1]) lo[1] = z; if(z > hi[1]) hi[1] = z; } }
    for(int k = 0; k < 2; k++) { if(lo[k] < -30000) lo[k] = -30000; if(hi[k] > 30000) hi[k] = 30000; }
    snprintf(fn, sizeof fn, "%s/%s.wal", dir, file); f = fopen(fn, "rb"); int nw = 0; float *w = NULL; if(f) { fseek(f, 0, 2); n = ftell(f); rewind(f); char *e = cs_mem(n); if(fread(e, 1, n, f)) {} fclose(f); nw = *(int *)(e + 24); w = cs_mem((size_t)(nw + faces) * 32); memcpy(w, e + 40, (size_t)nw * 32); }
    A = (const float *)(d + 160 + cells * 12 + idx * 4); if(w) for(int i = 0; i < faces; i++, A += 19) if(fabsf(A[1]) < .3f) {              /* fences are faces that stand up */
        const float *v = A + 5; int c = ((const int *)A)[18], a = 0, b = 0; float L = 0, lo_ = 1e9f, hi_ = -1e9f; if(c < 3 || c > 4) c = 3;
        for(int k = 0; k < c; k++) { if(v[3 * k + 1] < lo_) lo_ = v[3 * k + 1]; if(v[3 * k + 1] > hi_) hi_ = v[3 * k + 1]; for(int j = 0; j < k; j++) { float u = hypotf(v[3 * k] - v[3 * j], v[3 * k + 2] - v[3 * j + 2]); if(u > L) L = u, a = j, b = k; } }
        if(L < 5 || hi_ - lo_ < 10) continue; float dx = (v[3 * b] - v[3 * a]) / L, dz = (v[3 * b + 2] - v[3 * a + 2]) / L; float *q_ = w + 8 * nw++; q_[0] = dz; q_[1] = -dx; q_[2] = v[3 * a]; q_[3] = v[3 * a + 2]; q_[4] = 0; q_[5] = hi_; q_[6] = lo_; q_[7] = L; }
    int nn = nav_build(q, nv, m, w, nw, lo[0], lo[1], hi[0], hi[1], step); SAY("way: %d faces, %d walls, %d nodes\n", m, nw, nn); S->belt = nn;
}
static int cs_field(const float *c, float r) {
    CField *f = &S->f[S->nf]; f->cost = cs_mem(4 * S->belt); f->next = cs_mem(4 * S->belt); memcpy(f->t, c, 12); f->t[3] = r; f->t[4] = 40; nav_field(f->t, f->cost, f->next); return S->nf++;
}
typedef struct { float t[3], stop, rem, fast, floor; } Aim;               /* floor: height of the way here */
static const float P_GATE[7][2] = {{0,-1600},{-1555,-2996},{-1988,-4946},{-3462,-6299},{-3046,-8016},{-4269,-9308},{-2014,-11259}}, P_ROW[7][2] = {{0,-2100},{-1990,-3250},{-1992,-5450},{-3897,-6550},{-2834,-8455},{-4703,-9555},{-1512,-11548}};
static float h2(const float *a, const float *b) { return hypotf(a[0] - b[0], a[2] - b[2]); }
/* a point of the way ahead, and what is left */
static float cs_way(int fi, const float *p, float v, float *o) {
    const CField *f = &S->f[S->cur = fi]; float c = nav_aim(f->cost, f->next, p, 3 + (S->pick & 3) * 2 + (int)(fabsf(v) * (S->pick >> 2 & 3) / 3), o); return c;
}
static void cs_aim(Aim *a) {
    const CxStage *s = cxg.s; const float *p = car_now.pos; memset(a, 0, sizeof *a); a->fast = 1; a->floor = -1e9f; int i, k;
    if(s->rule == CXR_LEAP) { a->t[2] = p[2] - 500; a->rem = 9000 + p[2] - (cxg.hold ? 0 : 0); return; }
    if(s->rule == CXR_RING) {                                             /* round and round: over the edge through the ring, up the ramp at one side */
        float w = p[0] < 0 ? -430 : 430, *t = a->t; a->rem = (30 - cxg.value) * 6000;
        if(cs_leg == 0) { t[2] = 400; a->rem += fabsf(150 - p[2]) + fabsf(p[0]); } else if(cs_leg == 1) { t[0] = w; t[2] = p[2] > 300 ? 150 : -500; a->rem += 3500 + fabsf(p[2] - 50) + 2 * fabsf(p[0] - w); }
        else { t[2] = -1000; a->rem += 1500 + hypotf(p[0], p[2] + 1000); }
        return; }
    if(s->rule == CXR_OBJ) {
        int kind = s->stage == 2 ? 3 : s->stage == 4 ? 1 : 2; float bd = 1e30f; const CxObj *b = NULL;
        for(i = 0; i < cxobj.n; i++) { const CxObj *o = &cxobj.o[i]; if(o->kind != kind || o->state) continue; float d = kind == 2 ? -o->p[2] : h2(p, o->p); if(d < bd) bd = d, b = o; }
        if(!b) { memcpy(a->t, p, 12); return; }
        memcpy(a->t, b->p, 12); float d = p[2] - b->p[2]; a->rem = kind == 3 ? cxg.left * 2000 + h2(p, b->p) : kind == 2 ? cxg.left * 2500 + (d > 0 ? d : -d * 3) + .3f * fabsf(p[0] - b->p[0]) : cxg.left * 900 + h2(p, b->p); return;
    }
    if(s->rule == CXR_PINS) {
        for(k = 0; k < 7; k++) { int n = 0; for(i = 0; i < 10; i++) n += cxg.pin[10 * k + i] != 0; if(n < 10) break; }
        if(k == 7) { memcpy(a->t, p, 12); return; }
        const float *g = P_GATE[k], *q = P_ROW[k]; float dx = q[0] - g[0], dz = q[1] - g[1], L = hypotf(dx, dz), n = 0; dx /= L; dz /= L; float u = (p[0] - g[0]) * dx + (p[2] - g[1]) * dz, w = (p[0] - g[0]) * -dz + (p[2] - g[1]) * dx; for(i = 0; i < 10; i++) n += !cxg.pin[10 * k + i];
        int up = u > 15 && p[1] > 50 * k + 40; float at[2];
        if(up) { at[0] = q[0]; at[1] = q[1]; if(n < 10) { float bd = 1e30f, b[14]; for(i = 0; i < 10; i++) if(!cxg.pin[10 * k + i] && cs_pin(10 * k + i, b)) { float d = hypotf(b[0] - p[0], b[2] - p[2]); if(d < bd) bd = d, at[0] = b[0], at[1] = b[2]; } } }
        else if(u < -300 && fabsf(w) > 120 + -u * .3f) { at[0] = g[0] - dx * 900; at[1] = g[1] - dz * 900; } else { float m = u + 260 < 400 ? u + 260 : 400; at[0] = g[0] + dx * m; at[1] = g[1] + dz * m; }
        a->t[0] = at[0]; a->t[2] = at[1]; a->t[1] = p[1]; a->rem = (7 - k) * 12000 + n * 350 + (up ? hypotf(at[0] - p[0], at[1] - p[2]) * .7f : 600 + fabsf(u) + .6f * fabsf(w)); return;
    }
    if(s->rule == CXR_CHECK) {
        for(k = 0; k < 6 && cxg.sector[k] >= 0; k++) {} int q = k < 6 ? k + 1 : 0; const GDest *t = &xdest[s->dest0 + q]; float c = cs_way(q, p, car_now.speed, a->t); if(k == 6) a->stop = t->r;
        if(h2(p, t->c) < 350 && (k < 6 || fabsf(p[1] - S->f[q].t[1]) < 60)) { memcpy(a->t, t->c, 12); c = h2(p, t->c); } a->rem = (6 - k) * 60000 + c; return;
    }
    if(s->rule == CXR_TOUR || s->rule == CXR_FREE) {
        extern int cs_order[40]; int n = s->goal; q_: k = 0;
        if(s->rule == CXR_TOUR) k = xtour[cxg.cur]; else for(i = 0; i < n; i++) if(!cxg.done[cs_order[i]]) { k = cs_order[i]; break; }
        const GDest *t = &cxgd.dest[k]; float c = cs_way(k, p, car_now.speed, a->t); a->stop = t->r * .8f; if(h2(p, t->c) < 350 && fabsf(p[1] - t->c[1]) < 60) { memcpy(a->t, t->c, 12); c = h2(p, t->c); } else a->stop = 0;
        if(cxg.hold == 2) { memcpy(a->t, p, 12); a->stop = 60; c = 0; } a->rem = (n - cxg.value) * 100000 + c - (cxg.hold == 2 ? 100 + cxg.timer * 5 : 0); return;
    }
    if(cxg.count >= s->need) { memcpy(a->t, p, 12); return; }
    { const float *c; float r, far = (s->need - cxg.count) * 60000; const GDest *d; int f;
      if(cxg.cust < 0) { float bd = 1e30f; k = 0; for(i = 0; i < s->ncust; i++) if(cxg.slot[i] < 7) { float q = S->belt ? cs_way(s->ndest + i, p, 0, a->t) : h2(p, xcust[s->cust0 + i].pos); if(q < bd) bd = q, k = i; } c = xcust[s->cust0 + k].pos; r = 60; far += 25000; f = s->ndest + k; }
      else { k = xcust[s->cust0 + cxg.cust].dest[0][0]; d = &xdest[s->dest0 + k]; c = d->c; r = d->r; f = k; if(cxg.cstate == 4) { memcpy(a->t, p, 12); a->stop = 100; a->rem = far - 20000 - (100 - cxg.anim); return; } }
      int np; const float (*pl)[5] = cs_plates(&np);
      if(pl && cs_plate < np - 1) {
        const float *q = pl[cs_plate + 1]; float m = 100, x = p[0] < q[0] + m ? q[0] + m : p[0] > q[1] - m ? q[1] - m : p[0], z = p[2] < q[2] + m ? q[2] + m : p[2] > q[3] - m ? q[3] - m : p[2]; a->t[0] = x; a->t[1] = q[4]; a->t[2] = z; a->floor = pl[cs_plate][4];
        a->rem = far + (np - cs_plate) * 2500 + hypotf(p[0] - x, p[2] - z) + S->turn * fabsf(remainderf(atan2f(x - p[0], z - p[2]) - (float)car_now.rot[1] * 9.58738e-5f, 6.2831853f));
        if(S->stage == 16) { x = q[1] - 200; if(p[0] < x) x = p[0] < q[0] + 200 ? q[0] + 200 : p[0]; a->t[0] = x; a->floor = 0; a->rem = far + (np - cs_plate) * 4000 + hypotf(p[0] - x, p[2] - z) + S->turn * fabsf(remainderf(atan2f(x - p[0], z - p[2]) - (float)car_now.rot[1] * 9.58738e-5f, 6.2831853f)); }
        if(S->stage == 13 || S->stage == 16) {                            /* there and back: a jump needs a run-up */
          int up = cs_plate & 1; float d = up ? pl[cs_plate][3] - p[2] : p[2] - pl[cs_plate][2], v = up ? car_now.vel[2] : -car_now.vel[2], run = ((S->stage == 16 ? 72 : S->vj) - v * fabsf(v)) / (S->stage == 16 ? .18f : .3f); if(d < 0) d = 0; if(car_now.grounded && run > d) a->rem += S->run * (run - d);
        } return;
      }
      if(pl) { memcpy(a->t, c, 12); a->stop = 160; a->rem = far + h2(p, c); return; }
      if(S->stage == 12 && p[2] > -24200) {                               /* plates that go left and right, 200 between the rows, every row 50 higher */
        int row = p[2] > -250 ? -1 : (int)((-250 - p[2]) / 2000); float lip = -2050 - 2000 * row, v = fabsf(car_now.speed) + 2, wait = (p[2] - lip + 300) / v, best = 1e9f, sec = 1e9f, bx = 0, sx = 0, on = 1e9f, ox = 0, e1 = 1e9f;
        for(i = 0; i < cxobj.n; i++) { const CxObj *o = &cxobj.o[i]; if(o->kind != 7) continue; int q = (int)((-250 - o->p[2]) / 2000); float w = o->hi - o->lo, x = o->p[0] + o->v[0] * (q > row ? wait : 0); if(q == row) { float d_ = fabsf(p[0] - x); if(d_ < on) on = d_, ox = x; } if(q != row + 1) continue;
          if(w > 0) { x = fmodf(x - o->lo, 2 * w); if(x < 0) x += 2 * w; x = o->lo + (x > w ? 2 * w - x : x); } float d_ = fabsf(p[0] - x); if(d_ < best) sec = best, sx = bx, best = d_, bx = x; else if(d_ < sec) sec = d_, sx = x; }
        if(S->pick > 12 && sec < 1e8f) bx = sx; e1 = fabsf(p[0] - bx) > 180 ? fabsf(p[0] - bx) - 180 : 0; a->rem = far + 26000 + p[2] + .7f * e1; a->floor = row < 0 ? 0 : 50 * row; a->t[1] = p[1]; a->t[2] = p[2] - 400;
        if(p[2] > lip + 150 && on < 1e8f) bx = bx < ox - 230 ? ox - 230 : bx > ox + 230 ? ox + 230 : bx; a->t[0] = bx; return;
      }
      if(S->stage == 18 && p[2] > -15500) { a->t[0] = 0; a->t[2] = p[2] - 500; a->t[1] = a->floor = p[2] > -500 ? 0 : (-500 - p[2]) * 4 / 15; a->rem = far + 17000 + p[2] + 2 * fabsf(p[0]); return; }     /* the slope is 160 wide */
      if(S->stage == 9) {
        for(k = 0; k < 9 && p[2] < R_1J[k][1] - 200; k++) {} a->floor = k * 100 - 60; a->rem = far + p[2] + 34000; a->t[1] = p[1]; a->t[2] = p[2] - 400;
        if(k < 9) { float u = p[2] - R_1J[k][1], w = R_1J[k][0]; a->t[0] = w; if(u > 700) a->t[2] = R_1J[k][1] + 300; a->rem += 2 * fabsf(p[0] - w) * (u > 3200 ? 0 : 1 - (u > 0 ? u : 0) / 3200); } else { memcpy(a->t, c, 12); a->stop = 900; } return;
      }
      if(S->nline) {
        int b = 0, e = 0; float bd = 1e30f, ed = 1e30f; for(i = 0; i < S->nline; i++) { const float *q = S->line + 3 * i; float x = q[0] - p[0], y = (q[1] - p[1]) * 1.5f, z = q[2] - p[2], u = x * x + y * y + z * z; if(abs(i - cs_idx) <= S->near && u < bd) bd = u, b = i; x = q[0] - c[0]; y = q[1] - c[1]; z = q[2] - c[2]; u = x * x + y * y + z * z; if(u < ed) ed = u, e = i; }
        float L = 0; int st = e > b ? 1 : -1, j = b, ah = 0; float look = 150 + 25 * fabsf(car_now.speed); for(i = b; i != e; i += st) { L += h2(S->line + 3 * i, S->line + 3 * (i + st)); if(L < look) j = i + st; } (void)ah;
        a->floor = S->line[3 * b + 1];
        if(L > 500) { memcpy(a->t, S->line + 3 * j, 12); { const float *q = S->line + 3 * b, *w = q + 3 * st; float u = L + .5f * sqrtf(bd), v = L - h2(q, w) + h2(p, w); a->rem = far + (v < u ? v : u); } return; }
        memcpy(a->t, c, 12); a->stop = r; a->rem = far + h2(p, c); return;
      }
      if(S->belt) { float w = cs_way(f, p, car_now.speed, a->t); if(w < 1e8f) { a->floor = a->t[1]; if(h2(p, c) < 300 && fabsf(p[1] - c[1]) < 60) { memcpy(a->t, c, 12); a->stop = r; w = h2(p, c); } a->rem = far + w; return; } }
      memcpy(a->t, c, 12); a->stop = r; a->rem = far + h2(p, c); }
}
/* ---------------------------------------------------------------- a random piece of driving */
typedef struct { float off, lat, v, gain, brk; int hop, hl, dash, drift, dst, rev, free, fs, coast; CPad now; int dk; } Order;
static float cs_fast = .43f, cs_dash = .6f, cs_hop = .4f, cs_wild = .12f;
static void order(Order *o) {
    static const float V[6] = { 2.5f, 4, 5.5f, 7, 8.5f, 10 }, OF[8] = { 0, 0, 0, 0, .12f, -.12f, 0, 0 }; static const int HL[4] = { 4, 8, 12, 16 };
    memset(o, 0, sizeof *o); S->pick = cr() & 15; o->off = OF[cr() % 8]; if(cr() % 5 == 0) o->off = cu(-.4f, .4f); if(cr() % 8 == 0) o->off = cu(-1.2f, 1.2f);
    o->lat = cr() % 2 ? 0 : cr() % 2 ? cu(-60, 60) : cu(-200, 200); o->v = cu(0, 1) > cs_fast ? 99 : V[cr() % 6]; o->gain = cu(1.2f, 3); o->brk = cu(.25f, .6f);
    o->hop = cu(0, 1) < cs_hop ? (int)(cr() % 10) * 4 : -1; o->hl = HL[cr() % 4]; o->dash = cu(0, 1) < cs_dash; o->drift = S->drift && cu(0, 1) < .2f ? (int)(cr() % 8) * 4 : -1; o->dst = cr() % 2 ? 127 : -127; o->rev = cu(0, 1) < S->rev; o->free = cu(0, 1) < cs_wild; o->fs = (int)(cr() % 9) * 32 - 128; if(o->fs > 127) o->fs = 127; o->dk = -1;
}
static CPad order_pad(Order *o, const Aim *a, int k) {
    if(k & 3) return o->now;                                              /* 67 ms */
    CPad c = o->now; const float *p = car_now.pos; float dx = a->t[0] - p[0], dz = a->t[2] - p[2], d = hypotf(dx, dz) + 1e-3f, v = car_now.speed, vm = o->v;
    float e = atan2f(dx - dz / d * o->lat, dz + dx / d * o->lat) - (float)car_now.rot[1] * 9.58738e-5f + o->off; e = remainderf(e, 6.2831853f);
    c.b = 0; c.l = c.r = 0; if(o->rev) e = -remainderf(e + 3.1415927f, 6.2831853f);
    if(k % S->stick == 0) { float x = o->free ? (float)o->fs : -e * o->gain * 127; x = x > 127 ? 127 : x < -127 ? -127 : x; int q = (int)(x / 8) * 8; q = q ? q + (q > 0 ? 24 : -24) * (128 - abs(q)) / 128 : 0; c.x = (int8_t)(q > 127 ? 127 : q < -127 ? -127 : q); }     /* the stick does nothing in its middle quarter */
    if(a->stop > 0) { if(d < a->stop * .5f) vm = 0; else { float q = 2 * .11f * (d - a->stop * o->brk); q = (q > 0 ? sqrtf(q) : 0) + .4f; if(q < vm) vm = q; } }
    if(vm <= 0) { c.l = fabsf(v) > .3f ? 255 : 0; if(fabsf(v) < 1) c.x = 0; } else if(v < vm) c.r = 255; else if(v > vm + .7f) c.l = 255;
    if(o->rev) { c.r = 255; c.l = 0; c.b = 2; }
    else if(vm > 5) {
        if(o->drift >= 0 && k >= o->drift) { int j = k - o->drift; if(j == 0) { c.b = 2; c.r = 0; } else if(j < 28) { c.b = j == 4 ? 3 : 1; c.x = (int8_t)o->dst; } }
        else if(o->dash && o->dk < 0 && car_now.dash == 0 && !(o->now.b & 1)) { c.b |= 1; c.r = 0; c.l = 0; o->dk = k; }     /* D with the foot off the gas, then full gas */
        else if(o->dk >= 0 && k - o->dk == 4) { c.b |= 1; c.r = 255; o->dk = -1; }
    }
    if(o->hop >= 0 && k >= o->hop && k < o->hop + o->hl) c.b |= 4;
    return o->now = c;
}
/* ---------------------------------------------------------------- */
static int cs_write(int seg, const char *fn, int *hash) {                 /* a line for every change of the controller */
    int l[4096], n = 0, t = 0; CPad was = { 1, 1, 1, 77 }; if(fn) { for(int s = seg; s >= 0; s = S->seg[s].up) l[n++] = s; }
    int f = open(fn, O_WRONLY | O_CREAT | O_TRUNC, 0644); char b[80];
    while(n-- > 0) { const CSeg *q = &S->seg[l[n]]; for(int i = 0; i < q->n; i++) { t++; CPad c = q->p[i]; if(!memcmp(&c, &was, 4)) continue; was = c;
        char k[16]; int m = 0; if(c.b & 1) m += sprintf(k + m, "+B"); if(c.b & 2) m += sprintf(k + m, "+A"); if(c.b & 4) m += sprintf(k + m, "+Y"); k[m] = 0; m = sprintf(b, "%d %s %d %d %d\n", t, m ? k + 1 : "-", c.x, c.l, c.r); if(write(f, b, m)) {} } }
    close(f); (void)hash; return t;
}
static double cs_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int by_score(const void *a, const void *b) { float x = ((CNode *)a)->score, y = ((CNode *)b)->score; return x < y ? -1 : x > y; }
int cs_order[40];
static float cs_left(void) { const CxStage *s = cxg.s; return s->kind == 3 ? (float)cxg.value / 100 : s->kind == 6 ? (float)cxg.value : (float)cxg.time; }       /* margin: m, points, steps */
static int cs_seg(int up) { S->seg[S->nseg].up = up; S->seg[S->nseg].n = 0; if(S->nseg > 3000000) _exit(2); return S->nseg++; }
/* 1-B: whole drives. 1-A: the same from the countdown on, scored by the length */
static void cs_shots(int root, int seg0, double limit, const char *out) {
    int nc = 0, n = 0, why[8] = { 0 }; while(cs_now() - S->t0 < limit) {
        int sg = cs_seg(seg0); CSeg *q = &S->seg[sg]; cs_load(root); n++;
        int kind = cr() % 3; int wait = (int)cu(0, cxg.s->rule == CXR_BAT ? 260 : 40) & ~3, dashes = cr() % 4, t = 0, dk = -1; float vm = cr() % 2 ? 99 : cu(2, 10), tx = cu(-60, 60), th = cu(-.3f, .3f); int hopz = cr() % 2, hopt = (int)cu(0, 300), hl = 4 + 4 * (cr() % 4); CPad c = { 0 }; int last = sg; (void)kind; (void)th; float hz = cu(-3100, -2200); int hop0 = -1;
        while(cx.state < CX_FAIL && t < 3400) {
            if(!(t & 3)) { CPad was = c; memset(&c, 0, sizeof c); const float *p = car_now.pos; int bat = cxg.s->rule == CXR_BAT; float dz = bat ? 2500 : -2500, e = remainderf(atan2f(tx - p[0], dz) - (float)car_now.rot[1] * 9.58738e-5f, 6.2831853f); float x = -e * 300; x = x > 127 ? 127 : x < -127 ? -127 : x; c.x = fabsf(x) < 6 ? 0 : (int8_t)(x + (x > 0 ? 24 : -24) * (1 - fabsf(x) / 127)); if(t % S->stick) c.x = was.x;
                if(t >= wait) { if(car_now.speed < vm) c.r = 255; if(dashes && car_now.dash == 0 && !(was.b & 1) && dk < 0) { c.r = 0; c.b = 1; dk = t; dashes--; } else if(dk >= 0) { c.b = 1; c.r = 255; dk = -1; } }
                if(bat ? hopz && t >= hopt + wait : p[2] < hz && hopz) { if(hop0 < 0) hop0 = t; if(t < hop0 + hl) c.b |= 4; } }
            if(S->seg[last].n == MAXT) last = cs_seg(last); S->seg[last].p[S->seg[last].n++] = c; cs_step(c); t++;
        }
        if(cx.state == CX_CLEAR) { nc++; if(cs_left() > S->best) { S->best = cs_left(); cs_write(last, out, NULL); SAY("CLEAR %s margin %.2f try %d %.0f s\n", cxg.s->name, S->best, n, cs_now() - S->t0); } } else if(cx.state == CX_FAIL) why[cx.why & 7]++;
        S->nseg = sg; (void)q;
    }
    SAY("shots: %d clear of %d, why 0..7: %d %d %d %d %d %d %d %d\n", nc, n, why[0], why[1], why[2], why[3], why[4], why[5], why[6], why[7]);
}
static void cs_main(void) {
    static int done; if(done) return; done = 1; const char *v = getenv("CS_OUT"), *out = v ? strdup(v) : "cs.txt"; char *dir = strdup(getenv("CS_COL") ? getenv("CS_COL") : ".");
    extern char __data_start, _edata, __bss_start, _end; const CxStage *s = cxg.s; int BEAM = cs_env("BEAM", 16), KIDS = cs_env("KIDS", 32), T = cs_env("T", 40), HIST = cs_env("HIST", 14); double limit = cs_env("LIMIT", 120); float ADV = cs_env("ADV", 25), DEAD = cs_env("DEAD", s->stage == 13 ? 40 : s->stage == 12 ? 50 : 100);
    if(!getenv("MALLOC_MMAP_MAX_")) { SAY("start it with search.sh\n"); _exit(3); } S = cs_mem(sizeof *S); S->rnd = 88172645u ^ (uint32_t)cs_env("SEED", 1) * 2654435761u; S->stage = s->stage; S->rule = s->rule; S->stick = cs_env("STICK", 8); S->drift = cs_env("DRIFT", 1); S->turn = cs_env("TURN", 150); S->near = cs_env("NEAR", 3); S->run = cs_env("RUN", 200) / 100.0f; S->head = cs_env("HEAD", 60); S->vj = cs_env("VJ", 81); S->rev = cs_env("REV", 4) / 100.0f; S->t0 = cs_now(); S->best = -1; S->seg = cs_mem(sizeof(CSeg) * 3100000L);
    cs_fast = cs_env("SLOW", 40) / 100.0f; cs_dash = cs_env("DASH", 60) / 100.0f; cs_hop = cs_env("HOP", 30) / 100.0f; cs_wild = cs_env("WILD", 12) / 100.0f;
    if(getenv("ORDER")) { const char *q = getenv("ORDER"); for(int i = 0; i < 35; i++) cs_order[i] = strtol(q, (char **)&q, 10); } else for(int i = 0; i < 40; i++) cs_order[i] = i;
    int EXTRA = cs_env("EXTRA", 0);
    if(s->nway && !cs_env("NAV", 0)) { S->line = xway[s->way0]; S->nline = s->nway; } else if(s->rule == CXR_BELT) { S->line = xbelt[0]; S->nline = 819; }
    else if(cs_env("NAV", s->city >= 0)) {
        cs_nav(dir, s->file, cs_env("CELL", 50));
        if(S->belt) { if(s->rule == CXR_CHECK) for(int i = 0; i < 7; i++) cs_field(xdest[s->dest0 + i].c, xdest[s->dest0 + i].r); else if(s->city >= 0) for(int i = 0; i < s->goal; i++) cs_field(cxgd.dest[i].c, cxgd.dest[i].r);
        else { for(int i = 0; i < s->ndest; i++) cs_field(xdest[s->dest0 + i].c, xdest[s->dest0 + i].r); for(int i = 0; i < s->ncust; i++) cs_field(xcust[s->cust0 + i].pos, 60); } }
        SAY("fields %d, %.0f s\n", S->nf, cs_now() - S->t0);
        if(cs_env("MATRIX", 0)) { char b[4000]; for(int i = 0; i <= s->goal; i++) { int n = 0; for(int k = 0; k < s->goal; k++) { float o[3]; n += sprintf(b + n, "%.0f ", nav_aim(S->f[k].cost, S->f[k].next, i < s->goal ? cxgd.dest[i].c : car_now.pos[0] || car_now.pos[2] ? car_now.pos : s->start, 0, o)); } SAY("M %s\n", b); } _exit(0); }
    }
    /* the memory of the game */
    S->lo[0] = (char *)(((uintptr_t)&__data_start + PG - 1) & ~(uintptr_t)(PG - 1)); S->hi[0] = (char *)(((uintptr_t)&_edata + PG - 1) & ~(uintptr_t)(PG - 1)); S->lo[2] = (char *)(((uintptr_t)&__bss_start + PG - 1) & ~(uintptr_t)(PG - 1)); S->hi[2] = (char *)((uintptr_t)&_end & ~(uintptr_t)(PG - 1));
    { char *top = sbrk(0); char ln[300]; FILE *f = fopen("/proc/self/maps", "r"); unsigned long a, b; S->lo[1] = S->hi[1] = top; while(fgets(ln, 300, f)) if(strstr(ln, "[heap]") && sscanf(ln, "%lx-%lx", &a, &b) == 2) { S->lo[1] = (char *)a; S->hi[1] = (char *)b; } fclose(f); }
    S->lo[1] = (char *)(((uintptr_t)&errno & ~(uintptr_t)(PG - 1)) + 2 * PG);              /* the thread's own block comes first in the heap, the system writes there */
    S->page = cs_mem(20000 * sizeof(char *)); S->base = cs_mem(20000L * PG); S->cap = cs_env("PAGES", 1500); S->nslot = 6 * BEAM * 2 + HIST * BEAM + 50; S->slots = cs_mem((size_t)S->nslot * S->cap * PG); S->slotn = cs_mem(S->nslot * 4); S->freeslot = cs_mem(S->nslot * 4); for(int i = 0; i < S->nslot; i++) S->freeslot[S->nfree++] = i;
    CNode *nx = cs_mem(sizeof(CNode) * 8 * BEAM), *beam = cs_mem(sizeof(CNode) * BEAM), *hist = cs_mem(sizeof(CNode) * BEAM * HIST); int *histn = cs_mem(4 * HIST), *histl = cs_mem(4 * HIST);
    cs_quiet = 1; cs_alone(); fflush(stdout);
    stack_t ss = { .ss_sp = S->alt, .ss_size = sizeof S->alt }; sigaltstack(&ss, NULL); struct sigaction sa = { 0 }; sa.sa_sigaction = cs_fault; sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER; sigaction(SIGSEGV, &sa, NULL);
    for(int i = 2; i >= 0; i--) if(mprotect(S->lo[i], S->hi[i] - S->lo[i], PROT_READ)) { SAY("mprotect %p %p: %d\n", S->lo[i], S->hi[i], errno); _exit(1); }
    /* the countdown. With start.txt the game drives by itself until somebody touches the controller: a push of the stick ends that */
    if(getenv("CS_PLAY")) {                                               /* an input file again: OUT gets the place of the car at every step */
        FILE *f = fopen(getenv("CS_PLAY"), "r"), *g = fopen(out, "w"), *e = getenv("CS_CAR") ? fopen(getenv("CS_CAR"), "wb") : NULL; const void *cs_car(int k); char b[128], k[32]; int from = 0, x = 0, l = 0, r = 0, more = 1, n = 0; CPad c = { 0 }, nxt = { 0 };
        for(int t = 1; cx.state < CX_FAIL && t < 40000 && t <= cs_env("CS_STOP", 40000); t++) {
            while(more && from <= t) { c = nxt; if(!fgets(b, sizeof b, f) || sscanf(b, "%d %31s %d %d %d", &from, k, &x, &l, &r) != 5) { more = 0; break; } nxt = (CPad){ x, l, r, (strchr(k, 'B') != 0) | (strchr(k, 'A') != 0) << 1 | (strchr(k, 'Y') != 0) << 2 }; }
            { static int was = -1; int q = cxg.cstate | cxg.count << 4 | cxg.value << 12 | (cxg.hold == 2) << 20; cs_step(c); if(getenv("CS_SAY") && q != was) { SAY("step %d time %d customer %d state %d delivered %d value %d hold %d car %.0f %.0f %.0f v %.1f\n", t, cxg.time, cxg.cust, cxg.cstate, cxg.count, cxg.value, cxg.hold, car_now.pos[0], car_now.pos[1], car_now.pos[2], car_now.speed); was = q; } } if(e) { int32_t q[6] = { wheel, c.r, c.l, c.b, cxg.time, cx.state }; ProgPad pp; prog_pad(c.r, c.l, 0, 0, 0, &pp); q[1] = pp.accel; q[2] = pp.brake; fwrite(q, 1, 24, e); fwrite(cs_car(1), 1, 4, e); fwrite(cs_car(0), 1, 0x450, e); } { float p[3], r_[3][3]; drive_pose(p, r_); fprintf(g, "%d %.4f %.4f %.4f %d %d %d %.3f %.3f %.3f %.4f %d %d %x\n", t, p[0], p[1], p[2], wheel, cx.state, go.can_drive, car_now.pos[0], car_now.pos[1], car_now.pos[2], car_now.speed, car_now.rot[1] & 0xffff, car_now.dash, car_now.hit); } n = t; }
        fclose(g); if(e) fclose(e); if(getenv("CS_SAY") && cxg.s->rule == CXR_PINS) for(int i = 0; i < 70; i++) if(!cxg.pin[i]) { float q[3] = { 0 }; int ok = cs_pin(i, q); SAY("pin %d of row %d stands at %.0f %.0f %.0f (%d)\n", i, i / 10, q[0], q[1], q[2], ok); } SAY("PLAY %s state %d why %d step %d margin %.2f\n", s->name, cx.state, cx.why, n, cs_left()); _exit(cx.state != CX_CLEAR); }
    int sg = cs_seg(-1); CPad zero = { 0 }; while(!go.can_drive && cs_steps < 400 && cx.state < CX_FAIL) { if(S->seg[sg].n == MAXT) sg = cs_seg(sg); CPad c = { cs_steps >= 9 && cs_steps < 20 ? 100 : 0, 0, cs_steps < 9 ? 255 : 0, 0 }; cs_step(c); S->seg[sg].p[S->seg[sg].n++] = c; if(go.countdown == 1) break; }
    if(EXTRA) cxg.time += EXTRA;
    int root = cs_save(-1); double q0 = cs_now(); for(int i = 0; i < 300; i++) cs_step(zero); double q1 = cs_now(); cs_load(root); double q2 = cs_now();
    SAY("%s: go at step %d, time %d, %d pages, step %.1f us, load %.0f us, car %.0f %.0f %.0f\n", s->name, cs_steps, cxg.time, S->npage, (q1 - q0) / 300 * 1e6, (q2 - q1) * 1e6, car_now.pos[0], car_now.pos[1], car_now.pos[2]);
    if(s->rule == CXR_BAT || (s->rule == CXR_LEAP && !cs_env("BEAMED", 0))) { cs_shots(root, sg, limit, out); _exit(S->best < 0); }
    if(getenv("CS_PROBE")) { for(int i = 0; i < 600; i++) { Aim a; if(i % 100 == 0) { cs_aim(&a); SAY("probe %d pos %.0f %.0f %.0f aim %.0f %.0f %.0f stop %.0f rem %.0f cust %d cstate %d can %d t %d\n", i, car_now.pos[0], car_now.pos[1], car_now.pos[2], a.t[0], a.t[1], a.t[2], a.stop, a.rem, cxg.cust, cxg.cstate, go.can_drive, cxg.time); } cs_step(zero); } _exit(0); }
    int nb = 1, lev = 0, nh = 0, back = 0, top = 0, clears = 0; beam[0] = (CNode){ .snap = root, .seg = sg, .score = 0 }; int shown = -1; float low = 1e30f; int since = 0;
    while(cs_now() - S->t0 < limit) {
        if(!nb) {                                                         /* every piece failed: some levels back */
            back++; int n = 2 + back / 2; if(n > nh - 1) n = nh - 1; if(nh < 1) break;
            while(n-- > 0 && nh > 1) { nh--; for(int i = 0; i < histn[nh]; i++) cs_drop(hist[nh * BEAM + i].snap); }
            nb = histn[nh - 1]; lev = histl[nh - 1]; memcpy(beam, hist + (nh - 1) * BEAM, sizeof(CNode) * nb);
        } else {
            if(nh == HIST) { for(int i = 0; i < histn[0]; i++) cs_drop(hist[i].snap); memmove(hist, hist + BEAM, sizeof(CNode) * BEAM * (HIST - 1)); memmove(histn, histn + 1, 4 * (HIST - 1)); memmove(histl, histl + 1, 4 * (HIST - 1)); nh--; }
            memcpy(hist + nh * BEAM, beam, sizeof(CNode) * nb); histl[nh] = lev; histn[nh++] = nb; if(lev > top) top = lev, back = 0;
        }
        lev++; int n = 0, lost = 0, fails = 0, cleared = 0; float worst = 1e30f; int lastwhy = -1;
        for(int b = 0; b < nb; b++) for(int k = 0; k < KIDS * BEAM / nb; k++) {
            Order o; Aim a; cs_load(beam[b].snap); int up = beam[b].seg; { const CSeg *q = &S->seg[up]; order(&o); o.now = q->p[q->n - 1]; }
            int sn = cs_seg(up), first = sn; CSeg *q = &S->seg[sn]; float hit = 0; int slow = fabsf(car_now.speed) < 1 && cxg.hold != 2 && lev > 3; cs_aim(&a);
            for(int i = 0; i < T; i++) { if(i % 8 == 0 && i) cs_aim(&a); CPad c = order_pad(&o, &a, i); q->p[q->n++] = c; cs_step(c); if(cx.state >= CX_FAIL) break; }
            int more = 0; if(cxg.cstate == 1 && s->ncust > 1) while(cxg.cstate == 1 && cx.state < CX_FAIL && more < 600) {         /* somebody gets in: on to the end of that, else a stop at the wrong side of the car looks as good */
                if(S->seg[sn].n == MAXT) sn = cs_seg(sn); S->seg[sn].p[S->seg[sn].n++] = o.now = zero; cs_step(zero); more++; }
            if(cx.state == CX_CLEAR) { cleared++; clears++; float m = cs_left(); if(m > S->best) { S->best = m; cs_write(sn, out, NULL); SAY("CLEAR %s margin %.2f elapsed %d level %d %.0f s\n", s->name, m - EXTRA, cxg.elapsed, lev, cs_now() - S->t0); } if(s->rule == CXR_RING && 0) break; S->nseg = first; continue; }
            if(cx.state == CX_FAIL) { fails++; lastwhy = cx.why; S->nseg = first; continue; }
            cs_aim(&a); const float *p = car_now.pos; float dx = a.t[0] - p[0], dz = a.t[2] - p[2], d = hypotf(dx, dz) + 1e-3f, adv = (car_now.vel[0] * dx + car_now.vel[2] * dz) / d * ADV; if(a.stop > 0 && d < 400) adv = 0;
            float sc = a.rem - adv + cu(0, 8) + (!car_now.grounded && p[1] < -20 && s->city < 0 ? 300 : 0) + (!car_now.grounded && p[1] < a.floor - 40 ? (a.floor - 40 - p[1]) * 20 + 500 : 0) + hit + more * 10;
            if(S->belt && fabsf(car_now.speed) < 1 && cxg.hold != 2 && s->city >= 0) { if(slow) { lost++; S->nseg = first; continue; } sc += 500; }      /* caught at a wall */
            if(d > 60) sc += S->head * fabsf(remainderf(atan2f(dx, dz) - (float)car_now.rot[1] * 9.58738e-5f, 6.2831853f));
            if(cs_fell || a.floor > -1e8f && p[1] < a.floor - DEAD) { lost++; S->nseg = first; continue; }          /* fell off: no use to go on from below */
            if(s->rule == CXR_LEAP && !cxg.hold) sc = a.rem + 60 * car_now.vel[2];
            { int near = 0; for(int i = 0; i < n && near < 3; i++) near += nx[i].score <= sc && fabsf(nx[i].key[0] - p[0]) < 30 && fabsf(nx[i].key[1] - p[2]) < 30 && fabsf(remainderf(nx[i].key[2] - (float)(car_now.rot[1] & 0xffff), 65536)) < 8000; if(near >= 3) { S->nseg = first; continue; } }      /* three of a kind are enough: a car at a wall must not push out those that go round */
            if(n >= 6 * BEAM) { qsort(nx, n, sizeof *nx, by_score); while(n > 4 * BEAM) cs_drop(nx[--n].snap); worst = nx[n - 1].score; }
            if(n >= 4 * BEAM && sc > worst) { S->nseg = first; continue; }
            nx[n++] = (CNode){ .snap = cs_save(-1), .seg = sn, .score = sc, .key = { p[0], p[2], (float)(car_now.rot[1] & 0xffff), p[1] } };
        }
        qsort(nx, n, sizeof *nx, by_score); nb = 0;
        for(int i = 0; i < n; i++) {
            int same = 0; for(int j = 0; j < nb; j++) same += fabsf(nx[i].key[0] - beam[j].key[0]) < 30 && fabsf(nx[i].key[1] - beam[j].key[1]) < 30 && fabsf(remainderf(nx[i].key[2] - beam[j].key[2], 65536)) < 8000;
            if(nb < BEAM && same < 3) beam[nb++] = nx[i]; else cs_drop(nx[i].snap);
        }
        if(cleared) { SAY("cleared %d in level %d, best %.2f, %.0f s\n", clears, lev, S->best - EXTRA, cs_now() - S->t0); if(s->rule != CXR_RING || 1) break; }
        if(nb) { if(beam[0].score < low - 150) low = beam[0].score, since = 0; else if(++since > 9 && S->belt) { nav_pen(beam[0].key[3] ? (float[3]){ beam[0].key[0], beam[0].key[3], beam[0].key[1] } : beam[0].key, 350, 1200); SAY("stuck at %.0f %.0f\n", beam[0].key[0], beam[0].key[1]); for(int i = 0; i < S->nf; i++) if(i == S->cur) nav_field(S->f[i].t, S->f[i].cost, S->f[i].next); since = 0; low = 1e30f; } }
        if(lev / cs_env("SHOW", 10) != shown) { shown = lev / cs_env("SHOW", 10); if(nb) { cs_write(beam[0].seg, "part.txt", NULL); cs_load(beam[0].snap); SAY("lev %d step %d t %d score %.0f pos %.0f %.0f %.0f v %.1f count %d value %d left %d cust %d fails %d lost %d why %d beam %d back %d pages %d %.0f s\n", lev, cs_steps, cxg.time, beam[0].score, car_now.pos[0], car_now.pos[1], car_now.pos[2], car_now.speed, cxg.count, cxg.value, cxg.left, cxg.cust, fails, lost, lastwhy, nb, back, S->npage, cs_now() - S->t0); } }
    }
    if(S->best < 0) { SAY("NOT CLEARED %s\n", s->name); if(nb) cs_write(beam[0].seg, "part.txt", NULL); }
    _exit(S->best < 0);
}
#define printf host_printf
