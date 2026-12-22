/* 客の状態機械。番地は default.xbe。説明: docs/PASSENGER.md */
#include <math.h>
#include <string.h>
#include "passenger_ref.h"
#define PG_KIND pgKind
#define PG_TAB static const
extern const uint8_t pgKind[107];
#include "passenger_tab.h"
#define N(a) ((int)(sizeof(a) / sizeof(a)[0]))
#define NONE 0xFFFFFFFFu
#define TURN 10430.378f                         /* 65536 / 2pi */
enum { F_AWAY = 1, F_MOVE = 4, F_POINT = 8, F_SCARED = 0x10, F_TIP = 0x20, F_SWAY = 0x40, F_SPECIAL = 0x80, F_OUT = 0x100, F_LEAVING = 0x200, F_EVADE = 0x2000, F_SIDE = 0x4000, F_SEATED = 0x8000, F_CRAZY = 0x10000, F_MASK = 0x1000 };   /* 人の +104 */
enum { P_CHANGE = 1, P_DONE = 8, P_FLEE = 0x10, P_LATE = 0x20, P_NOTICE = 0x40, P_FOREIGN = 0x100, P_WANT = 0x10000 };                /* 組の +78 */
typedef const float (*CM)[3];
#define P(i) (&g->p[g->who[i]])

/* ---- 計算 */
#ifdef PG_EXACT                                 /* tools/passenger_check.py 用。x87 の途中計算に合わせる */
typedef double Mid;
#define ACOS acos
#else
typedef float Mid;
#define ACOS acosf
#endif
static Mid dot(const float *a, const float *b) { return (Mid)a[0] * b[0] + (Mid)a[1] * b[1] + (Mid)a[2] * b[2]; }
static void cross(const float *a, const float *b, float *o) { float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; o[0] = x; o[1] = y; o[2] = z; }
static float unit(float *v) { float l = sqrtf((float)dot(v, v)); int i; if (l > 0) for (i = 0; i < 3; i++) v[i] /= l; return l; }
static float dist2(const float *a, const float *b) { float d[3]; int i; for (i = 0; i < 3; i++) d[i] = a[i] - b[i]; return (float)dot(d, d); }
static int whole(float v) { return v > -1e9f && v < 1e9f ? (int)v : 0; }           /* E5844 */
static int ang(Mid c) { return (int)(ACOS(c > 1 ? 1 : c < -1 ? -1 : c) * (Mid)10430.37835); }
static void rot3(float m[4][3], CM r) { int i, j; float o[3]; for (i = 0; i < 3; i++) { for (j = 0; j < 3; j++) o[j] = m[i][0] * r[0][j] + m[i][1] * r[1][j] + m[i][2] * r[2][j]; memcpy(m[i], o, 12); } }
static void turnY(float m[4][3], int a) { float t = (float)(a & 0xFFFF) / TURN, c = cosf(t), s = sinf(t), r[3][3] = { { c, 0, -s }, { 0, 1, 0 }, { s, 0, c } }; rot3(m, (CM)r); }
static void turnAxis(float r[3][3], const float *n, int a) {            /* r = r * 回転 */
    float t = (float)(a & 0xFFFF) / TURN, c = cosf(t), s = sinf(t), k = 1 - c, x = n[0], y = n[1], z = n[2], m[4][3], q[3][3] = { { c + x * x * k, x * y * k + z * s, x * z * k - y * s }, { x * y * k - z * s, c + y * y * k, y * z * k + x * s }, { x * z * k + y * s, y * z * k - x * s, c + z * z * k } };
    memcpy(m, r, 36); rot3(m, (CM)q); memcpy(r, m, 36);
}
static void point(const float *v, CM m, float *o) { int j; float q[3]; for (j = 0; j < 3; j++) q[j] = v[0] * m[0][j] + v[1] * m[1][j] + v[2] * m[2][j] + m[3][j]; memcpy(o, q, 12); }
static void mul(CM a, CM b, float o[4][3]) { float m[4][3]; memcpy(m, a, 48); rot3(m, b); point(a[3], b, m[3]); memcpy(o, m, 48); }
static void inverse(CM m, float o[4][3]) {                              /* 自車の行列は回転と移動だけ */
    int i, j; float q[4][3]; for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) q[i][j] = m[j][i];
    for (i = 0; i < 3; i++) q[3][i] = -dot(m[3], m[i]);
    memcpy(o, q, 48);
}
static void half(CM m, float o[4][3]) { int j; memcpy(o, m, 48); for (j = 0; j < 3; j++) { o[0][j] = -o[0][j]; o[2][j] = -o[2][j]; } }       /* Ry(180度) * m */
static void seatm(const PgWorld *w, int s, float o[4][3]) { memset(o, 0, 48); o[0][0] = o[2][2] = w->ride == 13 ? 1 : -1; o[1][1] = 1; memcpy(o[3], w->seat[s < 0 || s > 5 ? 0 : s], 12); }       /* 97740、977F4: 13 は回さない */

/* ---- モーション */
static const PgMotion *look(const PgMotion *t, int n, uint32_t id) { int a = 0, b = n - 1; while (a <= b) { int m = (a + b) >> 1; if (t[m].id == id) return t + m; if (t[m].id < id) a = m + 1; else b = m - 1; } return 0; }
static const PgMotion *motion(int city, uint32_t id) {
    static const PgMotion *const T[3] = { PG_MOT_AC, PG_MOT_LV, PG_MOT_SA }; static const int K[3] = { N(PG_MOT_AC), N(PG_MOT_LV), N(PG_MOT_SA) };
    static const PgMotion SHOW[] = { { 0x7A5C, 60, -1 }, { 0x8434, 46, -1 }, { 0x2E34C4, 60, -1 }, { 0x2E3F30, 180, -1 } };          /* 芸人 */
    const PgMotion *m = look(PG_MOT_COM, N(PG_MOT_COM), id); if (!m && city >= 0 && city <= 2) m = look(T[city], K[city], id); return m ? m : look(SHOW, N(SHOW), id);
}
int pgFrames(int city, uint32_t id) { const PgMotion *m = motion(city, id); return m ? m->frames : 0; }
static const float *hipEnd(int city, uint32_t id) { static const float Z[6] = { 0, 10.6f, 0 }; const PgMotion *m = motion(city, id); int i; if (!m || m->pose < 0) return Z;
    for (i = 0; i < (int)N(PG_EVADE_L); i++) if (id == PG_EVADE_L[i] || id == PG_EVADE_R[i]) return PG_TRACK[m->pose + m->frames - 1];        /* よける動きの番号は PG_TRACK の方 */
    return PG_POSE[m->pose]; }
static void play(PgPerson *p, uint32_t m, float t, float blend) {                                           /* 960F0 */
    if (blend > 0 && p->motion != NONE) { p->next = m; p->next_time = t; p->blend = 0; p->step = 1.f / blend; p->blending = 1; }
    else { p->motion = m; p->time = t; p->blending = 0; }
    p->loop = p->done = p->wrap = p->to_hip = 0;
}
static void loop(PgPerson *p, uint32_t m, float t, float blend) { play(p, m, t, blend); p->wrap = p->loop = 1; }
static int at(const PgPerson *p, float t) { return p->time >= t && p->time < t + p->speed; }                 /* このフレームで t を通った */
static void hipNode(const PgWorld *w, const PgPerson *p, float o[4][3]) {       /* 腰の節点 (0x95E00(0))。1つのモーションの最後のフレームでだけ使う */
    const PgMotion *k = motion(w->city, p->motion); const float *e = hipEnd(w->city, p->motion), *r = e + 3; float d = 0.017453293f, q[4][3], cx, sx, cy, sy, cz, sz;
    if (k && k->pose >= 0 && p->to_hip) { e = PG_TRACK[k->pose + k->frames - 1]; r = PG_TRACK[k->pose + k->frames]; }
    cx = cosf(r[0] * d); sx = sinf(r[0] * d); cy = cosf(r[1] * d); sy = sinf(r[1] * d); cz = cosf(r[2] * d); sz = sinf(r[2] * d);
    q[0][0] = cy * cz; q[0][1] = cy * sz; q[0][2] = -sy; q[1][0] = sx * sy * cz - cx * sz; q[1][1] = sx * sy * sz + cx * cz; q[1][2] = sx * cy;
    q[2][0] = cx * sy * cz + sx * sz; q[2][1] = cx * sy * sz - sx * cz; q[2][2] = cx * cy; memcpy(q[3], e, 12); mul((CM)q, (CM)p->m, o);
}

/* ---- 地面 */
static int floorTo(const PgWorld *w, const float *v, float *o) {                                            /* 2A2D0(v, 18) の点 */
    PrpVec q, n; float y = v[1]; int a; q.x = v[0]; q.y = v[1]; q.z = v[2]; if (w->ground && (a = w->ground(w->user, &q, 18.f, &y, &n)) != -1) { o[0] = v[0]; o[1] = y; o[2] = v[2]; return a; }
    if (o != v) memcpy(o, v, 12);
    return -1;
}
static void stand(const PgWorld *w, const PgGroup *g, PgPerson *p, const float *v) {                         /* 97F60 */
    PrpVec q, n; float y = 0; int ok, force = g->state == PG_BOARDING || p->fl & F_LEAVING; q.x = v[0]; q.y = v[1]; q.z = v[2];
    ok = w->ground && w->ground(w->user, &q, 18.f, &y, &n) != -1 && fabsf(v[1] - y) < 18.f;
    if (ok) { p->m[3][0] = v[0]; p->m[3][1] = y; p->m[3][2] = v[2]; p->n[0] = n.x; p->n[1] = n.y; p->n[2] = n.z; } else if (force) { p->m[3][0] = v[0]; p->m[3][2] = v[2]; }
}

/* ---- 描いて時間を進める */
static void sway(const PgWorld *w, PgPerson *p) {                                                            /* 9C930 */
    static const int GAIN[3] = { -2500, -2000, 5000 }, BACK[3] = { 20, 10, 10 }, KEEP[3] = { 85, 70, 70 }, HI[3] = { 0xE38, 0xAAA, 0x1554 }, LO[3] = { -910, -2730, -5460 }; float a[3], l; int i, k;
    for (i = 0; i < 3; i++) { a[i] = dot(w->car.m[i], w->dd); p->sway_v[i] = (p->sway[i] * -.2f + a[i] + p->sway_v[i]) * .8f; p->sway[i] += p->sway_v[i]; }
    p->sway[2] = 0; l = sqrtf(dot(p->sway, p->sway));
    if (l > 3) for (i = 0; i < 3; i++) p->sway[i] *= 3 / l;
    if (l < .001f || !(l < 1e30f)) memset(p->sway, 0, 12);
    if (!(l < 1e30f)) memset(p->sway_v, 0, 12);
    for (i = 0; i < 3; i++) {
        k = p->rot_v[i] + (int)(a[i == 1 ? 0 : 2] * (float)GAIN[i]); k = (k - p->rot[i] * BACK[i] / 100) * KEEP[i] / 100; p->rot_v[i] = k; k += p->rot[i];
        p->rot[i] = k > HI[i] ? HI[i] : k < LO[i] ? LO[i] : k;
    }
}
static void advance(const PgWorld *w, PgPerson *p) {                                                         /* 95F00 */
    int n = pgFrames(w->city, p->motion); if (n < 1) n = 1;
    if (p->blending) { p->blend += p->step; if (p->blend >= 1) { p->motion = p->next; p->time = p->next_time; p->blending = 0; } return; }
    if (!p->done) p->time += p->speed;
    if (p->speed >= 0 ? (float)(n - 1) <= p->time : p->time <= 0) {
        if (p->loop) { p->time = fmodf(p->time, (float)n); if (p->time < 0) p->time += (float)n; } else { p->done = 1; p->time = p->speed >= 0 ? (float)(n - 1) : 0; }
    }
}
static void draw(PgWorld *w, PgGroup *g, PgPerson *p, int car) {                                             /* 9EA90 (車内), 97860, 97990 (路上) */
    PgPose *o = &p->pose; const float *e; float h[3];
    o->motion = p->motion; o->time = p->time; o->next = p->blending ? p->next : NONE; o->next_time = p->next_time; o->blend = p->blending ? p->blend : 0; o->type = p->type; o->in_car = (uint8_t)car; o->shown = 1;
    if (car) mul((CM)p->m, (CM)w->car.m, o->root); else memcpy(o->root, p->m, 48);
    memset(o->off, 0, 12); memset(o->rot, 0, 12);
    if (car && p->fl & F_SWAY) { sway(w, p); memcpy(o->off, p->sway, 12); memcpy(o->rot, p->rot, 12); }
    e = hipEnd(w->city, p->motion); h[0] = e[0]; h[1] = e[1]; h[2] = e[2]; point(h, (CM)o->root, p->hip);     /* 声の位置に使うだけなので、腰は最後のフレームの値で代える */
    if (p->to_hip) { float t[4][3]; hipNode(w, p, t); advance(w, p); memcpy(p->m, t, 48); stand(w, g, p, t[3]); p->to_hip = 0; } else advance(w, p);
}
static void face(PgPerson *p, const float *t, int a, int b) {                                                /* 98030 */
    static const float UP[3] = { 0, 1, 0 }; float d[3], f[3], s[3]; int i, k;
    for (i = 0; i < 3; i++) d[i] = t[i] - p->m[3][i];
    if (unit(d) < .0001f) { d[0] = d[1] = 0; d[2] = -1; }
    for (i = 0; i < 3; i++) f[i] = -p->m[2][i];
    k = ang(dot(f, d)) * a / b; cross(d, UP, s); turnY(p->m, dot(f, s) < 0 ? -k : k);
}
static float walk(const PgWorld *w, const PgGroup *g, PgPerson *p, const float *to, float vmax) {            /* 9D3F0。戻り値は残りの距離 */
    static const float UP[3] = { 0, 1, 0 }; const float *c = w->car.m[3], *q = p->m[3]; float d[3], v[3], s[3], best = 3.4e38f, k[4][3], dist, side; int i, b = -1, a, f;
    d[0] = to[0] - q[0]; d[1] = 0; d[2] = to[2] - q[2]; dist = unit(d); if (dist < .0001f) { p->walk = 0; return 0; }
    v[0] = c[0] - q[0]; v[1] = 0; v[2] = c[2] - q[2]; cross(d, v, s); side = s[1];
    for (i = 0; i < 4; i++) {
        float e[3] = { PG_EVFACE[i][0], 0, PG_EVFACE[i][1] }, x, y, r[3], t[3]; int j; point(e, w->car.m, k[i]);
        v[0] = k[i][0] - q[0]; v[2] = k[i][2] - q[2]; cross(d, v, s); if (s[1] * side >= 0) continue;
        for (j = 0; j < 3; j++) { e[j] = k[i][j] - c[j]; r[j] = q[j] - c[j]; t[j] = to[j] - c[j]; }
        cross(e, r, s); x = s[1]; cross(e, t, s); y = s[1]; if (x * y >= 0) continue;
        x = dist2(k[i], q); if (x < best) { best = x; b = i; }
    }
    if (b >= 0) { v[0] = k[b][0] - q[0]; v[1] = 0; v[2] = k[b][2] - q[2]; if (unit(v) > .0001f) memcpy(d, v, 12); }
    f = dist < 10 ? 980 : dist > 110 ? 300 : ((int)dist - 10) * 680 / 100 + 300;      /* 元のまま。10 と 110 の所で値が飛ぶ */
    for (i = 0; i < 3; i++) v[i] = -p->m[2][i];
    a = ang(dot(d, v)) * f / 1000; cross(d, UP, s); if (dot(v, s) < 0) a = -a;
    p->walk += .02f; if (p->walk > vmax) p->walk = vmax;
    p->speed = p->walk * 2; turnY(p->m, a); for (i = 0; i < 3; i++) v[i] = q[i] - p->walk * p->m[2][i];
    stand(w, g, p, v); return dist;
}
static void runMotion(PgWorld *w, PgPerson *p) { int r = (int)pgRand(w) % 40; loop(p, PG_RUN[p->type], (float)r, 10); }       /* 9D3A0 */
static int dir8(const PgWorld *w, const PgGroup *g) {                                                        /* 98A00, 981B0, 9A84F, 9C1F0 */
    float x = 0, z = 1; int a; if (g->dest >= 0) { const float *d = PG_DROP[PG_DROP0[w->city] + g->dest]; float e = d[0] - w->car.pos[0], f = d[2] - w->car.pos[2]; if (e * e + f * f > 1e-8f) x = e, z = f; else x = w->car.m[2][0], z = w->car.m[2][2]; }
    a = (int)(atan2f(-x, z) * TURN) - w->car.yaw + (w->ride == 13 ? 0x9000 : 0x1000); return ((a + (a < 0 ? 0x1FFF : 0)) >> 13) & 7;
}

/* ---- 待つ (状態 1) */
static void waitMotion(PgWorld *w, PgPerson *p) {                                                            /* 9B960 */
    const uint32_t *t = PG_WAIT1B; int n = N(PG_WAIT1B);
    if (p->sub == 2) { t = PG_WAIT2; n = N(PG_WAIT2); } else if (p->sub == 3) { t = PG_WAIT3; n = N(PG_WAIT3); } else if (p->fl & 0x400) { t = PG_WAIT1A; n = N(PG_WAIT1A); }
    play(p, t[pgRand(w) % (uint32_t)n], 0, 15); p->wrap = 1;
}
static void nearer(PgWorld *w, PgGroup *g, PgPerson *p) {                                                    /* 9E530 */
    static const float R[5] = { 3.4e38f, 202500, 122500, 62500, 22500 }; float d; int s = p->sub;
    if (!(g->fl & P_NOTICE)) { if (s != 1) { p->sub = 1; waitMotion(w, p); } return; }
    d = dist2(p->m[3], w->car.pos);
    if (s >= 1 && s <= 4 && d > R[s]) { if (s > 1) { p->sub--; waitMotion(w, p); } }
    else if (s >= 0 && s < 4 && d < R[s + 1]) { p->sub++; waitMotion(w, p); if (p->sub == 4) pvStreet(w, p, PV_NOTICE); }
}
static void danger(PgWorld *w, PgPerson *p) {                                                                /* 9BAB0 */
    const float *q = p->m[3]; float v[3], a, b; int i, j;
    if (w->car.playing) {
        for (j = 0; j < 3; j++) v[j] = q[j] - w->car.m[3][j];
        a = dot(w->car.m[2], v); b = dot(w->car.m[0], v);
        if (a >= -27 && a <= 22 && b >= -8 && b <= 8) { p->danger += 20; goto end; }
        for (i = 0; i < 34; i++) {
            float d[3], l; d[0] = w->path[i + 1][0] - w->path[i][0]; d[1] = 0; d[2] = w->path[i + 1][2] - w->path[i][2]; l = unit(d); if (l < .0001f) break;   /* 元は次の区間へ進まず、同じ区間を見続ける */
            v[0] = q[0] - w->path[i][0]; v[1] = 0; v[2] = q[2] - w->path[i][2]; a = dot(d, v); if (a < 0 || a > l || dot(v, v) >= 225) continue;
            p->danger = (int16_t)(p->danger + ((35 - i) >> 1)); goto end;
        }
    }
    if (fabsf(w->car.speed) > .4f) p->danger -= 4;
    if (p->danger < 0) p->danger = 0;
end:if (p->danger >= 20) { p->sub = 6; p->danger = 0; }
}
static int onPath(const PgWorld *w, const float *q) { float b = 3.4e38f; int i, k = 0; for (i = 0; i < 34; i++) { float d = dist2(q, w->path[i]); if (d < b) b = d, k = i; } return k; }
static void street(PgWorld *w, PgGroup *g, PgPerson *p) {                                                    /* 9EC20、表 1B60C4 */
    static const float UP[3] = { 0, 1, 0 }; const float *c = w->car.pos; float d[3], s[3]; int i, k, j;
    if (p->sub != 9 && p->fl & F_AWAY) {        /* 家から離れた人は、車がどいたら歩いて戻る */
        float v[3], a, b; for (j = 0; j < 3; j++) v[j] = p->home[j] - w->car.m[3][j];
        a = dot(w->car.m[2], v); b = dot(w->car.m[0], v); if (a < -27 || a > 22 || b < -8 || b > 8) { p->sub = 9; runMotion(w, p); }
    }
    switch (p->sub) {
    case 0: nearer(w, g, p); face(p, c, 1, 20); draw(w, g, p, 0); break;
    case 1: case 2: case 3: face(p, c, 1, 20); draw(w, g, p, 0); nearer(w, g, p); danger(w, p); break;
    case 4:                                                                                                  /* 9E0D0 手を振る */
        face(p, c, 1, 20); draw(w, g, p, 0);
        if (!w->aboard) {
            if (dist2(p->home, c) > 22500) { pvStreet(w, p, PV_LEFT); p->sub = 0; danger(w, p); return; }
            k = (int)(pgRand(w) % 3); play(p, PG_WAVE[k], 0, p->motion == PG_WAVE[k] ? 0 : 15); p->wrap = 1;
        } else if (++p->count > 60) {
            uint32_t m, r; p->count = 0; r = pgRand(w); m = p->fl & 0x400 ? PG_IDLE_A[r & 3] : PG_IDLE_B[r % 3]; play(p, m, 0, p->motion == m ? 0 : 30); p->wrap = 1;
        }
        p->sub++; danger(w, p); break;
    case 5: face(p, c, 1, 20); draw(w, g, p, 0); danger(w, p); if (p->done) p->sub = 4; break;
    case 6:                                                                                                  /* 9B550 よける */
        i = onPath(w, p->m[3]); for (j = 0; j < 3; j++) d[j] = w->path[i + 1][j] - w->path[i][j];
        if (unit(d) <= .0001f) memcpy(d, w->car.m[2], 12);
        cross(UP, d, s); for (j = 0; j < 3; j++) d[j] = p->m[3][j] - c[j];
        if (dot(s, d) > 0) p->fl &= ~(uint32_t)F_SIDE; else p->fl |= F_SIDE;
        k = (int)(pgRand(w) % 3); if (dot(d, d) <= 8100) k = 3;
        play(p, (p->fl & F_SIDE ? PG_EVADE_L : PG_EVADE_R)[k], 20, 5); p->wrap = 1; p->fl |= F_EVADE; pvStreet(w, p, PV_EVADE);
        face(p, c, 1, 20); draw(w, g, p, 0); p->sub++; break;
    case 7: face(p, c, 1, 20); draw(w, g, p, 0); if (!p->blending) p->sub++; break;
    case 8: {                                                                                                /* 9E2E0 */
        const PgMotion *m = motion(w->city, p->motion); float v[3] = { 0, 0, .2f }; face(p, w->path[onPath(w, p->m[3])], 1, 25);
        if (m && m->pose >= 0) {
            int n = m->frames, a = (int)p->time % n, b = (int)(p->time + p->speed) % n; const float (*t)[3] = PG_TRACK + m->pose;
            v[0] = (t[b][0] - t[a][0]) * 1.75f; v[2] += (t[b][2] - t[a][2]) * 1.75f;
        }
        v[0] += p->fl & F_SIDE ? -.075f : .075f; point(v, (CM)p->m, v); stand(w, g, p, v); draw(w, g, p, 0);
        if (p->done) { p->to_hip = 1; p->sub = 0; p->fl |= F_AWAY; } break; }
    case 9: draw(w, g, p, 0); if (walk(w, g, p, p->home, .42f) < 3) { p->sub = 0; stand(w, g, p, p->home); p->fl &= ~(uint32_t)(F_EVADE | F_AWAY); } danger(w, p); break;
    }
}

/* ---- 乗る (状態 2, 3) */
static int clearSide(const PgWorld *w, int s) {                                                              /* 96B40 */
    static const uint8_t SEATS[3] = { 0, 0, 3 }; static const float X[3] = { 20, -20, -20 }; float m[4][3], v[3], d[3]; int j; seatm(w, SEATS[s], m);
    if (!w->ray) return 1;
    v[0] = 0; v[1] = m[3][1] + 5; v[2] = m[3][2]; point(v, w->car.m, v); for (j = 0; j < 3; j++) d[j] = w->car.m[0][j] * X[s]; return !w->ray(w->user, v, d);
}
static float gap(const float *a, const float *b) { return sqrtf(dist2(a, b)); }
static void aim(PgPerson *p, int seat, int side, uint32_t mot, const float *to) { p->index = p->seat = (int16_t)seat; p->go = mot; p->after = 0; memcpy(p->home, to, 12); if (side) p->fl |= F_SIDE; else p->fl &= ~(uint32_t)F_SIDE; }
static void delay(PgPerson *p, int *prev, const int *lens) { int d = *prev - lens[p->index & 3] + 60; p->delay = d < 0 ? 0 : d > 90 ? 90 : d; *prev = lens[p->index & 3]; }
static void seats(PgWorld *w, PgGroup *g) {                                                                  /* 9DE00 の後半と 99C30 */
    uint8_t ok[4][2], who[PG_PARTY]; uint32_t mot[4][2]; float to[4][2][3], x[PG_PARTY]; int c, s, i, j, n = g->count, base = -16383, m, ord[PG_PARTY], lens[4], front = -1, fs = 0;
    int r0 = clearSide(w, 0), r1 = clearSide(w, 1);
    ok[0][0] = ok[1][0] = ok[2][0] = (uint8_t)r0; ok[0][1] = ok[1][1] = ok[2][1] = (uint8_t)r1; ok[3][0] = (uint8_t)r0; ok[3][1] = (uint8_t)clearSide(w, 2);
    for (c = 0; c < 4; c++) if (!ok[c][0] && !ok[c][1]) ok[c][1] = 1;
    for (c = 0; c < 4; c++) {
        float b[4][3]; seatm(w, c, b); mul((CM)b, w->car.m, b);
        for (s = 0; s < 2; s++) {
            mot[c][s] = 0; to[c][s][0] = to[c][s][1] = to[c][s][2] = 3.4e38f;
            if (ok[c][s]) { const float *h; float v[3]; mot[c][s] = PG_BOARD[c][s][1 + pgRand(w) % PG_BOARD[c][s][0]]; h = hipEnd(w->city, mot[c][s]); v[0] = -h[0]; v[1] = 0; v[2] = -h[2]; point(v, (CM)b, v); floorTo(w, v, to[c][s]); }
        }
    }
    if (n == 1) { PgPerson *p = P(0); s = ok[0][1] && (!ok[0][0] || dist2(p->m[3], to[0][1]) <= dist2(p->m[3], to[0][0])); aim(p, 0, s, mot[0][s], to[0][s]); return; }
    if (n == 4) {
        float b = 3.4e38f; for (i = 0; i < 4; i++) for (s = 0; s < 2; s++) if (ok[3][s] && dist2(P(i)->m[3], to[3][s]) < b) { b = dist2(P(i)->m[3], to[3][s]); front = i; fs = s; }
        if (front < 0) front = 0;
        { uint8_t t = g->who[3]; g->who[3] = g->who[front]; g->who[front] = t; }
        aim(P(3), 3, fs, mot[3][fs], to[3][fs]); base = whole(gap(P(3)->m[3], to[3][fs]) * 4.761905f);
    }
    m = n >= 3 ? 3 : n;
    for (i = 0; i < m; i++) {                                                                                /* 車の横方向の符号付き距離で小さい順 (元は二分木) */
        float d[3], v; for (j = 0; j < 3; j++) d[j] = P(i)->m[3][j] - w->car.m[3][j];
        v = sqrtf(dot(d, d)) * (dot(d, w->car.m[0]) > 0 ? 1.f : -1.f); if (w->ride == 13 || w->ride == 14) v = -v;        /* 9A2C9 */
        for (j = i; j > 0 && whole((x[j - 1] - v) * 100) > 0; j--) { x[j] = x[j - 1]; ord[j] = ord[j - 1]; }
        x[j] = v; ord[j] = i;
    }
    /* 右の人は遠い順に席 2,0,1 (少ない時は後ろから)、左の人は 1,0,2。片側が塞がれていれば全員が反対へ回る */
    { static const uint8_t R[3] = { 2, 0, 1 }; int pos = 0, k, prev; memset(who, 0, 4); for (i = 0; i < m; i++) pos += x[i] >= 0; memcpy(who, g->who, 4); memset(lens, 0, sizeof lens);
      if (pos > 0) {
        for (k = 0, i = m - 1; i >= 0 && !(x[i] < 0 && r1); i--, k++) { PgPerson *p = &g->p[who[ord[i]]]; c = R[3 - m + k]; s = !ok[c][0]; aim(p, c, 1, mot[c][s], to[c][s]); lens[c] = whole(gap(p->m[3], to[c][0]) * 4.761905f); }
        for (prev = n == 4 && fs ? base : -16383, i = 0; i < m; i++) if (!(x[i] < 0 && r1)) delay(&g->p[who[ord[i]]], &prev, lens);
      }
      if (pos < m) {
        for (k = 0, i = 0; i < m && !(x[i] >= 0 && r0); i++, k++) { PgPerson *p = &g->p[who[ord[i]]]; c = R[2 - k]; s = ok[c][1] != 0; aim(p, c, 0, mot[c][s], to[c][s]); lens[c] = whole(gap(p->m[3], to[c][1]) * 4.761905f); }
        for (prev = n == 4 && !fs ? base : -16383, i = m - 1; i >= 0; i--) if (!(x[i] >= 0 && r0)) delay(&g->p[who[ord[i]]], &prev, lens);
      }
      for (i = 0; i < m; i++) { PgPerson *p = &g->p[who[i]]; if (p->index < PG_PARTY) g->who[p->index] = who[i]; }
    }
    if (n == 2) { P(0)->new_seat = 5; P(0)->fl |= F_MOVE; P(1)->new_seat = 4; P(1)->fl |= F_MOVE; }
}
static void toSeat(PgPerson *p, CM b, float k) {                                                             /* 96190 */
    float ax[3], v[3], r[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, (*a)[3] = p->m; int e, f, i, j;
    cross(a[0], b[0], ax); if (dot(ax, ax) < 1e-10f) memcpy(ax, a[2], 12); else unit(ax);
    e = ang(dot(a[0], b[0])); cross(b[0], ax, v); if (dot(a[0], v) < 0) e = -e;
    turnAxis(r, ax, e); for (j = 0; j < 3; j++) v[j] = a[1][0] * r[0][j] + a[1][1] * r[1][j] + a[1][2] * r[2][j];
    f = ang(dot(b[1], v)); if (dot(b[2], v) >= 0) f = -f;
    memset(r, 0, 36); r[0][0] = r[1][1] = r[2][2] = 1; turnAxis(r, ax, (int)((float)e * k)); turnAxis(r, b[0], (int)((float)f * k)); rot3(a, (CM)r); for (i = 0; i < 3; i++) a[3][i] = a[3][i] * (1 - k) + b[3][i] * k;
}
static void boarding(PgWorld *w, PgGroup *g, PgPerson *p) {                                                  /* 9F5E0、表 1B6154 */
    static const float UP[3] = { 0, 1, 0 }; float d; int i, k;
    switch (p->sub) {
    case 0: draw(w, g, p, 0); p->sub++; break;
    case 1:                                                                                                  /* 9E650 車へ走る */
        draw(w, g, p, 0); p->delay--;
        if (p->motion != PG_RUN[p->type] && !(p->blending && p->next == PG_RUN[p->type]) && p->next != PG_RUN[p->type]) { if (p->delay <= 0 || p->done) runMotion(w, p); return; }
        d = walk(w, g, p, p->home, p->delay > 0 ? .21f : .42f); if (d < 3) { play(p, p->go, 10, 10); p->sub++; p->speed = 1; } break;
    case 2: {                                                                                                /* 9BDA0 */
        float t[4][3], v[4][3]; draw(w, g, p, 0); if (w->ride == 13) memcpy(t, w->car.m, 48); else half(w->car.m, t);        /* 9BE1B */
        if (p->blending) {
            float r = p->step / (1 - p->blend), s[3]; k = (int)((float)ang(dot(p->m[2], t[2])) * r); cross(t[2], UP, s); if (p->m[2][2] * t[2][0] - p->m[2][0] * t[2][2] < 0) k = -k;
            turnY(p->m, k); r = r > 1 ? 1 : r < 0 ? 0 : r; for (i = 0; i < 3; i++) p->m[3][i] += (p->home[i] - p->m[3][i]) * r;
        } else { memcpy(t[3], p->home, 12); inverse(w->car.m, v); mul((CM)t, (CM)v, p->m); p->sub = 4; }
        break; }
    case 4:                                                                                                  /* 9ED40 席へ */
        draw(w, g, p, 1);
        if (p->time >= 48) p->fl |= F_SEATED;
        else { const float *h = hipEnd(w->city, p->motion); float b[4][3], v[3]; v[0] = -h[0]; v[1] = 0; v[2] = -h[2]; seatm(w, p->seat, b); point(v, (CM)b, b[3]); toSeat(p, (CM)b, p->time * .0208333f); }
        if (p->done) p->sub++;
        break;
    default: draw(w, g, p, 1);
    }
}

/* ---- 乗っている (状態 4-7) */
static void swayOn(PgPerson *p) { p->fl |= F_SWAY; memset(p->sway, 0, 12); memset(p->sway_v, 0, 12); memset(p->rot, 0, 12); memset(p->rot_v, 0, 12); }     /* 97B80 */
static void sit(PgPerson *p, float blend) { play(p, PG_SIT[p->seat], 0, blend); }
static void showWay(PgWorld *w, PgGroup *g, PgPerson *p) {                                                   /* 9EE50、表 1B60F0: 97090 970D0 97180 971C0 */
    switch (p->sub) {
    case 0: p->fl &= ~(uint32_t)F_SWAY; play(p, p->go, 0, 0); p->sub++; break;
    case 1:
        if (g->first > 1) { if (p->done) { sit(p, 15); p->sub = 3; } } else if (p->done) { p->sub++; p->delay = 15; }
        if (!p->index && at(p, 30)) { pgEmit(w, PG_EV_NUDGE, 1, 0, 0, 0, 0); pvDriver(w, PV_D_DEST, g->first <= 1); }
        break;
    case 2: if (--p->delay <= 0) { sit(p, 15); p->sub++; } break;
    case 3: if (p->done) { p->sub++; p->fl = (p->fl & ~0xB0u) | F_SWAY; } break;
    }
    draw(w, g, p, 1);
}
static int moveMotion(const PgPerson *p) {                                                                   /* 972B0 */
    static const struct { uint8_t a, b; uint32_t m; } T[6] = { { 0, 4, 0xC063C }, { 0, 5, 0xC17F4 }, { 1, 4, 0xC20F8 }, { 2, 5, 0xC0F40 }, { 4, 0, 0xC329C }, { 5, 0, 0xC2998 } }; int i;
    for (i = 0; i < 6; i++) if (T[i].a == p->seat && T[i].b == p->new_seat) return (int)T[i].m;
    return 0;
}
static void riding(PgWorld *w, PgGroup *g, PgPerson *p) {                                                    /* 9EE90、表 1B6108 */
    int i, k; uint32_t m, r;
    switch (p->sub) {
    case 0: play(p, p->go, 0, 0); swayOn(p); p->sub++; break;                                                /* 9C010 */
    case 1:                                                                                                  /* 971F0 */
        if (p->fl & F_MOVE) p->sub = 2;
        else if (p->fl & F_TIP) { if (g->first <= 1) p->sub = 15; else { for (i = 0; i < g->count && P(i)->sub == 1; i++) ; if (i == g->count) for (i = 0; i < g->count; i++) P(i)->sub = 15; } }
        else if (p->fl & F_SCARED) p->sub = 4;
        else if (p->fl & F_POINT) p->sub = 7;
        else if (w->car.reverse) p->sub = 11;
        break;
    case 2: k = moveMotion(p); if (k) { play(p, (uint32_t)k, 0, 0); p->sub++; } else p->sub = 1; break;      /* 972B0 席を移る */
    case 3: if (p->done) { p->seat = p->new_seat; p->sub = 1; sit(p, 0); p->fl &= ~0xB4u; seatm(w, p->seat, p->m); } break;     /* 9C040 */
    case 4:                                                                                                  /* 9C0B0 驚く */
        if (g->scare < 1) { p->sub = 1; p->fl &= ~(uint32_t)F_SCARED; }
        else {
            r = pgRand(w);
            if (g->first > 1) m = g->scare == 2 ? PG_SCARE2_G[p->index & 3] : PG_SCARE_G[r % 3][p->index & 3]; else m = g->scare == 2 ? PG_SCARE2[r % 3] : PG_SCARE[r & 7];
            play(p, m, 0, 0); p->sub++;
        }
        if (!p->index) pvScare(w, g, g->scare);
        break;
    case 5: if (!p->index && g->scare == 2 && at(p, 90)) { pgEmit(w, PG_EV_NUDGE, 0, 0, 0, 0, 0); pvDriver(w, PV_D_SCARE, 0); } if (p->done) { sit(p, 15); p->sub++; } break;       /* 97380 */
    case 6: if (p->done) { p->sub = 1; p->fl &= ~0xB0u; } break;                                             /* 9C1C0 */
    case 7:                                                                                                  /* 9C1F0 もう一度指す */
        k = dir8(w, g); play(p, g->first <= 1 ? PG_POINT[k] : PG_POINT_G[p->index & 3][k], 0, 0); p->fl &= ~(uint32_t)F_SWAY; if (!p->index) pvPoint(w, g, k); p->sub++; break;
    case 8:                                                                                                  /* 97400 */
        if (p->done) { if (g->first > 1) { sit(p, 15); p->sub = 10; } else { p->sub++; p->delay = 15; } }
        if (!p->index && at(p, 30)) { pgEmit(w, PG_EV_NUDGE, 1, 0, 0, 0, 0); pvDriver(w, PV_D_POINT, 0); }
        break;
    case 9: if (--p->delay <= 0) { sit(p, 15); p->sub++; } break;                                            /* 974A0 */
    case 10: if (p->done) { p->sub = 1; p->fl = (p->fl & ~0xB8u) | F_SWAY; } break;                          /* 9C2A0 */
    case 11: play(p, PG_BACK[p->seat], 0, 0); p->sub++; break;                                               /* 974E0 後ろを見る */
    case 12: if (!w->car.reverse) p->sub = 13; break;                                                        /* 97510 */
    case 13: sit(p, 20); p->sub++; break;                                                                    /* 97530 */
    case 14: if (p->done) p->sub = 1; break;                                                                 /* 97560 */
    case 15:                                                                                                 /* 9C2D0 チップの身振り */
        if (g->count == 1) { play(p, PG_TIP[p->tip & 3], 0, 0); pvTip(w, g, p->tip); if (!p->index && p->tip == 3) { pgEmit(w, PG_EV_TIP, 0, 0, 0, 0, 0); pvDriver(w, PV_D_TIP, 0); } }
        else if (p->tip_combo % 5 == 0 && p->type >= 60) {
            const PgGesture *q = &PG_GESTURE[p->type - 60][g->count - 1]; int i = q->props;
            play(p, q->m[p->seat & 3], 0, 0); if (!(p->seat & 3) && i >= 0) for (; PG_GPROPS[i][0] != NONE; i++) pgEmit(w, PG_EV_PROP, 0, 0, PG_GPROPS[i][0], PG_GPROPS[i][1], p->m[0]);
            if (!p->index) { pvTip(w, g, p->tip); pvDriver(w, PV_D_TIP, 0); } p->fl &= ~(uint32_t)F_SWAY;
        } else { play(p, PG_TIP[pgRand(w) % 3], 0, 0); if (!p->index) pvTip(w, g, p->tip); }
        p->sub++; break;
    case 16: if (p->done) { sit(p, 20); p->sub++; } break;                                                   /* 97580 */
    case 17: if (p->done) { p->sub = 1; p->fl = (p->fl & ~0xB0u) | F_SWAY; } break;                          /* 9C4A0 */
    case 18: if (!(p->fl & F_SPECIAL)) { p->sub = 1; p->fl &= ~0xB0u; } break;                               /* 9C4D0 */
    }
    draw(w, g, p, 1);
}
static void rideGroup(PgWorld *w, PgGroup *g) {                                                              /* 96C80 */
    int i; if (w->car.ride <= 0) g->fl |= P_LATE;
    if (w->car.ride <= w->car.slow - 1) { for (i = 0; i < g->count; i++) if (P(i)->fl & F_MOVE) return;      /* 席を移り終えるまで待つ */ g->next = PG_ANGRY - 1; g->fl |= P_CHANGE; return; }
    if (w->scare > 0) { g->scare = w->scare; for (i = 0; i < g->count; i++) P(i)->fl |= F_SCARED; }
    if (!(P(0)->fl & F_POINT) && ++g->timer > 420) { g->timer = 0; for (i = 0; i < g->count; i++) P(i)->fl |= F_POINT; }
}

/* ---- 降りる (状態 8, 9) */
static int dropSide(const PgWorld *w, const PgGroup *g) {                                                    /* 96D70 */
    static const float D[2][3] = { { 14.828f, 7.5f, -6.464f }, { -14.828f, 7.5f, -6.464f } }; float d[3], v[3]; int i, j, s; for (j = 0; j < 3; j++) d[j] = g->drop[j] - w->car.pos[j];
    s = dot(w->car.m[0], d) > 0 ? 0 : 1;
    for (i = 0; i < 2; i++) {
        int k = (i + s) & 1; PrpVec q, n; float y; point(D[k], w->car.m, v); q.x = v[0]; q.y = v[1]; q.z = v[2];
        if (!w->ground || w->ground(w->user, &q, 18.f, &y, &n) == -1) continue;
        for (j = 0; j < 3; j++) d[j] = w->car.m[0][j] * (k ? -20.f : 20.f);
        if (!w->ray || !w->ray(w->user, v, d)) return k;
    }
    return 1;
}
static const PgRec *rec(PgWorld *w, const uint16_t l[2]) { uint32_t r = pgRand(w); return l[1] ? &PG_REC[l[0] + r % l[1]] : 0; }
static void exits(PgWorld *w, PgGroup *g, int side) {                                                        /* 9A960 */
    int n = g->count, res = g->result, i, crazy, type = P(0)->type, out = 0, seat; const PgRec *r = 0; const uint32_t *oth; uint32_t d1 = 0, d2 = NONE; PgPerson *p;
    for (i = 0; i < n; i++) { P(i)->go = P(i)->after = 0; P(i)->prop = P(i)->sound = -1; }
    crazy = res & 1 ? 0 : g->first > 1 ? 1 : res == 0 ? (int)(pgRand(w) & 1) : 0;
    seat = n == 4 ? 3 : n == 3 ? 1 + !side : n == 2 ? 4 + !side : 0;
    if (n == 2) out = P(0)->seat == seat || P(0)->new_seat == seat ? 0 : 1; else out = n == 4 ? 3 : n == 3 ? seat : 0;
    p = P(out);
    if (crazy) {
        r = rec(w, res == 2 ? PG_SLOW[side][seat] : n == 1 && g->first == 1 ? PG_LAST[side][0] : type >= 60 ? PG_EXIT[type - 60][side][seat] : PG_LAST[side][seat]);
        if (r) { p->go = r->motion; d1 = r->driver; } p->fl |= F_CRAZY;
    } else {
        const uint16_t *c = PG_COMMON[side][seat]; uint32_t k = pgRand(w); p->go = PG_IDS[c[0] + (c[1] ? k % c[1] : 0)];
        r = rec(w, PG_AFTER[side][res]); if (r) { p->after = r->motion; d2 = r->driver; } d1 = PG_AFTERDRV[side][res];
    }
    if (r) { p->prop = r->props; p->sound = r->sounds; }
    p->fl |= F_OUT; if (side) p->fl &= ~(uint32_t)F_SIDE; else p->fl |= F_SIDE;
    oth = r && r->others >= 0 ? PG_OTHERS + r->others : 0;
    if (n >= 3) {
        static const uint8_t S3[2][2] = { { 0, 1 }, { 0, 2 } }; int k = 0, q;
        for (i = 0; i < n; i++) {
            if (i == out) continue;
            p = P(i); p->fl &= ~(uint32_t)F_OUT; q = n == 4 ? k : S3[side][k]; p->go = res ? PG_SIT[q] : oth && oth[k] ? oth[k] : n == 4 ? PG_OTH4[k] : PG_OTH3[side][k]; k++;
            if (n == 3) { p->new_seat = (int16_t)(side ? (k == 1 ? 4 : 5) : (k == 1 ? 5 : 4)); p->fl |= F_MOVE; }
        }
        if (n == 3 && side) { uint8_t t = g->who[1]; g->who[1] = g->who[2]; g->who[2] = t; }
    } else if (n == 2) {
        p = P(!out); p->new_seat = 0; p->fl = (p->fl | F_MOVE) & ~(uint32_t)F_OUT; if (out == 0) { uint8_t t = g->who[0]; g->who[0] = g->who[1]; g->who[1] = t; }
        p->go = oth && oth[0] ? oth[0] : PG_SIT[p->seat];
    }
    for (i = 0; i < n; i++) P(i)->index = (int16_t)i;
    if (d2 == NONE && res == 1) { const uint32_t *t = PG_DRVEXIT[side]; d2 = t[1 + pgRand(w) % t[0]]; }
    else if (d2 == NONE && res == 2 && !crazy) { const uint32_t *t = PG_DRVEXIT[2 + side]; d2 = t[1 + pgRand(w) % t[0]]; }
    pgEmit(w, PG_EV_FAREWELL, res, side, d1, d2, 0); pvAlight(w, g, crazy);
}
static void soundsOf(PgWorld *w, PgPerson *p) {                                                              /* 小物 975C0 と音、9EF50 の表 */
    if (p->prop >= 0 && (p->prop_t || p->time == 0)) {                                                        /* 9C6F0: モーションの頭 (つなぎの後) で始まる */
        const PgPropRec *q = &PG_PROPS[p->prop]; float t = (float)p->prop_t;
        for (;; q++) {
            if (!p->prop_t && !(q->flags >> 8 & 0xFF)) pgEmit(w, PG_EV_PROP, (int)(q->flags & 0xFF), 0, q->motion, q->object, p->m[0]);
            if (q->at >= 0 && q->sound != NONE && t >= q->at && t < q->at + 1) pgEmit(w, PG_EV_SOUND, 0, 0, q->sound, 0, p->hip);
            if (q->flags >> 31) break;
        }
        p->prop_t++;
    }
    if (p->sound >= 0 && !p->blending) while (PG_SOUNDS[p->sound].at >= 0 && (float)PG_SOUNDS[p->sound].at <= p->time) { pgEmit(w, PG_EV_SOUND, 0, 0, PG_SOUNDS[p->sound].id, 0, p->hip); p->sound++; }
}
static void alighting(PgWorld *w, PgGroup *g, PgPerson *p) {                                                 /* 9F610、表 1B616C */
    float h[4][3], v[3]; int i;
    switch (p->sub) {
    case 0: p->fl &= ~0xB0u; draw(w, g, p, 1); play(p, p->go, 0, 15); p->sub = p->fl & F_OUT ? 1 : 5; p->speed = 1; p->prop_t = 0; break;     /* 9EED0 */
    case 1:                                                                                                  /* 9EF50 車から出る */
        soundsOf(w, p); if (g->timer == 0) { seatm(w, p->seat, h); mul((CM)h, w->car.m, p->m); p->fl &= ~(uint32_t)F_SWAY; }
        if (g->timer > 0) draw(w, g, p, 1); else draw(w, g, p, 0);
        if (p->done) {
            const float *e = hipEnd(w->city, p->motion); memcpy(v, e, 12); if (g->timer > 0) { mul((CM)p->m, w->car.m, h); point(v, (CM)h, v); } else point(v, (CM)p->m, v);
            half(w->car.m, h); memcpy(p->m, h, 36); floorTo(w, v, p->m[3]);
            if (p->fl & F_CRAZY || !p->after) { p->sub = 3; play(p, PG_RUN[p->type], 0, 0); p->speed = 0; } else { play(p, p->after, 0, 0); p->sub++; p->speed = 1; }
        }
        break;
    case 2: soundsOf(w, p); draw(w, g, p, 0); if (p->done) { hipNode(w, p, h); half((CM)h, h); memcpy(p->m, h, 36); floorTo(w, h[3], p->m[3]); p->sub++; } break;       /* 9C500 */
    case 3:                                                                                                  /* 9C650 立って向きを水平に */
        p->m[0][1] = 0; unit(p->m[0]); p->m[2][1] = 0; unit(p->m[2]); cross(p->m[2], p->m[0], p->m[1]); draw(w, g, p, 0); for (i = 0; i < 3; i++) p->home[i] = g->drop[i]; p->count = 300; p->sub++; break;
    case 4: draw(w, g, p, 0); break;
    case 5: draw(w, g, p, 1); if (p->done) p->sub = 6; break;                                                /* 9F230 */
    default: draw(w, g, p, 1); p->speed = 1; p->fl &= ~0x30u;                                                /* 9F250 */
    }
}
static void leaving(PgWorld *w, PgGroup *g, PgPerson *p) {                                                   /* 表 1B60B8: 9E700 9E720 97990 */
    if (p->sub == 0) { runMotion(w, p); draw(w, g, p, 0); p->sub++; }
    else if (p->sub == 1) { draw(w, g, p, 0); if (walk(w, g, p, p->home, .42f) < 3) p->sub = 2; if (--p->count <= 0) p->sub = 2; }      /* 2 = 消えた (C7A00) */
}

/* ---- 遅い、時間切れ (状態 10, 11) */
static int angryIdx(const PgGroup *g, const PgPerson *p) { return (g->count == 2 && p->seat == 5 ? 2 : p->index) & 3; }
static void angry6(PgWorld *w, PgGroup *g, PgPerson *p) { int k = dir8(w, g); p->sub = 6; play(p, g->first <= 1 ? PG_LATE6[k] : PG_LATE6_G[p->index & 3][k], 0, 0); if (!p->index) pvLate(w, g, 1); }     /* 9C8C0 */
static void angry3(PgWorld *w, PgGroup *g, PgPerson *p) { uint32_t r = pgRand(w); p->sub = 3; play(p, g->first > 1 ? PG_LATE3_G[p->index & 3] : PG_LATE3[r & 1], 0, 0); if (!p->index) pvLate(w, g, 1); }     /* 9C830 */
static void angry2(PgWorld *w, PgGroup *g, PgPerson *p) { uint32_t r = pgRand(w); p->sub = 2; play(p, g->first > 1 ? PG_LATE2_G[angryIdx(g, p)] : PG_LATE2[r & 1], 0, 0); if (!p->index) pvLate(w, g, 1); }  /* 9C780 */
static void angry(PgWorld *w, PgGroup *g, PgPerson *p) {                                                     /* 9F640、表 1B6188 */
    int k; uint32_t r;
    switch (p->sub) {
    case 0: play(p, g->first == 1 ? 0xE73C8 : PG_LATE0_G[p->index & 3], 0, 0); p->sub = 1; if (!p->index) pvLate(w, g, 0); break;       /* 9F280 */
    case 1:                                                                                                  /* 9F2E0 */
        if (!p->done) break;
        k = (w->car.slow - 150) % 90; r = g->count == 1 ? 0 : (uint32_t)angryIdx(g, p);
        if (k == 30) { p->sub = 5; pgRand(w); play(p, g->first == 1 ? 0xF0A40 : PG_LATE5_G[r], 0, 0); } else if (k == 60) { p->sub = 4; pgRand(w); play(p, g->first == 1 ? 0xED774 : PG_LATE4_G[r], 0, 0); } else angry6(w, g, p);
        if (!p->index) pvLate(w, g, 1);
        break;
    case 2: case 3: case 6:                                                                                  /* 9F430 */
        if (g->fl & P_FLEE) { p->sub = 7; p->fl &= ~(uint32_t)F_SWAY; r = pgRand(w); play(p, g->first == 1 ? PG_FLEE[r & 3] : PG_FLEE_G[p->index & 3], 0, 0); if (!p->index) pvLate(w, g, 2); }
        else if (p->done) { if (g->fl & P_LATE) { if (p->sub == 3) angry6(w, g, p); else angry3(w, g, p); } else if (w->car.ride <= 105) angry3(w, g, p); else if (p->sub == 6) angry2(w, g, p); else angry6(w, g, p); }
        break;
    case 4: if (p->done) angry6(w, g, p); break;                                                             /* 9F540 */
    case 5: if (p->done) angry3(w, g, p); break;                                                             /* 9F560 */
    case 7: if (at(p, 110)) pgEmit(w, PG_EV_LATE, 0, 0, 0x39878, 0, 0); if (p->time > 145) p->sub = 8; break;        /* 9F580 飛び降りる */
    case 8: p->pose.shown = 0; return;
    }
    draw(w, g, p, 1);
}

/* ---- 組 */
static void restart(PgGroup *g) { int i; for (i = 0; i < g->count; i++) { P(i)->sub = 0; P(i)->to_hip = 0; } }
static void toRide(PgGroup *g) { int i; restart(g); for (i = 0; i < g->count; i++) P(i)->go = PG_SIT[P(i)->seat]; g->timer = 0; g->state++; }      /* 9A900 */
static void toShow(PgWorld *w, PgGroup *g) {                                                                 /* 9A800 */
    int i, k = dir8(w, g); restart(g); for (i = 0; i < g->count; i++) { seatm(w, P(i)->seat, P(i)->m); P(i)->go = g->count == 1 ? PG_POINT[k] : PG_POINT_G[i & 3][k]; }
    pvDest(w, g); g->state++;
}
void pgStep(PgWorld *w, PgGroup *g) {                                                                        /* 9F6E0 */
    int i, k; if (g->first < 1) return;
    for (i = 0; i < PG_PARTY; i++) g->p[i].pose.shown = 0;
    if (g->fl & P_WANT && g->state == 1 && !w->aboard) { for (i = 0; i < g->count && (P(i)->sub < 6 || P(i)->sub > 8); i++) ; if (i == g->count) { g->fl = (g->fl & ~(uint32_t)P_WANT) | P_CHANGE; g->next = 2; } }
    if (g->fl & P_CHANGE) { g->state = g->next; g->fl &= ~(uint32_t)P_CHANGE; }
    switch (g->state) {
    case 0: restart(g); g->state++; break;
    case 2:                                                                                                   /* 8D590, 9DE00 */
        if (P(0)->type == 106 || (!pvPlaceNamed(w, g->dest) && !(pgRand(w) & 3))) g->fl |= P_FOREIGN; else g->fl &= ~(uint32_t)P_FOREIGN;
        pgEmit(w, PG_EV_BOARD, 0, 0, 0, 0, 0); w->aboard = g; restart(g); seats(w, g); g->timer = 450; g->state++; break;
    case 3: {                                                                                                /* 9DEB0 */
        int seated = 0, last = 0; g->timer--;
        for (i = 0; i < g->count; i++) { PgPerson *p = P(i); if (p->sub == 1 && g->timer <= 0) memcpy(p->m[3], p->home, 12); seated += (p->fl & F_SEATED) != 0; last += p->sub == 5; }
        if (seated == g->count) { g->fl |= P_DONE; g->done = 1; } if (last == g->count) { g->state++; toShow(w, g); } break; }
    case 5: for (k = i = 0; i < g->count; i++) k += P(i)->sub == 4; if (k == g->count) { g->state++; toRide(g); } break;
    case 6: toRide(g); break;
    case 7: rideGroup(w, g); break;
    case 8: {                                                                                                /* 9E010 */
        static const int16_t T[3] = { 170, 90, 115 }; restart(g); memcpy(g->drop, PG_DROP[PG_DROP0[w->city] + g->dest], 12); exits(w, g, dropSide(w, g)); g->timer = T[g->result]; g->state++; break; }
    case 9:                                                                                                  /* 9B470 */
        if (--g->timer > 0) break;
        g->fl |= P_DONE; g->done = 1; for (k = i = 0; i < g->count; i++) k += P(i)->sub >= 4;
        if (k != g->count) break;
        P(g->count - 1)->fl |= F_LEAVING; P(g->count - 1)->sub = 0; g->count--;
        if (g->count > 0) { g->state = 6; toRide(g); } else { g->state = PG_GONE; if (w->aboard == g) w->aboard = 0; pgEmit(w, PG_EV_ALONE, 0, 0, 0, 0, 0); }
        break;
    case 10: restart(g); g->state++; break;                                                                  /* 9B510 */
    }
    for (i = 0; i < g->first; i++) {                                                                         /* 9F670 */
        PgPerson *p = P(i); if (p->fl & F_LEAVING) { leaving(w, g, p); continue; }
        switch (g->state) {
        case 0: case 1: street(w, g, p); break;
        case 2: case 3: boarding(w, g, p); break;
        case 4: case 5: showWay(w, g, p); break;
        case 6: case 7: riding(w, g, p); break;
        case 8: case 9: alighting(w, g, p); break;
        case 10: case 11: angry(w, g, p); break;
        }
    }
    if (g->state == PG_ANGRY && g->fl & P_FLEE && P(0)->sub >= 8 && !g->done) { g->done = 1; if (w->aboard == g) w->aboard = 0; pgEmit(w, PG_EV_ALONE, 0, 0, 0, 0, 0); }
}
/* ---- 3-B と S-S の芸人と客 */
void pgPlay(PgPerson *p, uint32_t m, float t, float blend) { play(p, m, t, blend); }
void pgSeated(PgWorld *w, PgPerson *p, int seat) { seatm(w, seat, p->m); if (seat == 3) { p->m[0][0] = p->m[2][2] = -1; } draw(w, 0, p, 1); }        /* 13 の馬車でも芸人は同じ向き (9F87D) */
void pgGuest(PgWorld *w, PgGroup *g, int type, int dest) {
    PgPerson *p = P(0); int k = pgKind[type]; p->type = (int16_t)type; p->fl = (p->fl & ~(uint32_t)(0xC00 | F_MASK | F_POINT)) | (k & 1 ? 0 : 0x400u) | (k & 2 ? 0x800u : 0);
    p->seat = p->index = 0; p->motion = NONE; g->dest = dest < 0 || dest >= PG_NDROP[w->city] ? 0 : dest; g->timer = g->scare = 0; g->fl &= ~(uint32_t)(P_CHANGE | P_FOREIGN); g->state = 4; w->aboard = g; toShow(w, g);
}
void pgThrown(PgWorld *w, PgGroup *g, PgPerson *out) {
    static const uint32_t BYE[4][2] = { { 0x10400D5, 0x10400D8 }, { 0x1040201, 0x1040204 }, { 0x1040051, 0x1040054 }, { 0x1040165, 0x1040168 } };                /* 1A9D78 */
    *out = *P(0); play(out, 0x1842C, 105, 10); out->fl &= ~(uint32_t)F_SWAY; if (w->aboard == g) w->aboard = 0;
    pgEmit(w, PG_EV_STOP, 0, 0, 3, 0, 0); pgEmit(w, PG_EV_PASS, 0, 0, BYE[pgKind[out->type] & 3][pgRand(w) & 1], 0, out->hip);
}
int pgWalking(const PgGroup *g) { int i; for (i = 0; i < g->first; i++) if (g->p[g->who[i]].fl & F_LEAVING && g->p[g->who[i]].sub < 2) return 1; return 0; }

/* ---- 呼び出し口 */
void pgInit(PgWorld *w, int city, int driver, uint32_t seed, const float seat[6][3], PrpGround ground, PgRay ray, void *user) { memset(w, 0, sizeof *w); w->city = city; w->driver = driver % 12; w->rng = seed; w->ground = ground; w->ray = ray; w->user = user; w->scare = -1; memcpy(w->seat, seat, sizeof w->seat); }
void pgFrame(PgWorld *w, const PgCar *car) {                                                                 /* 8CC30, 8D0A0 */
    int i, j; w->car = *car; w->nev = 0; if (!w->started) { memcpy(w->q, car->foot, 12); w->started = 1; }
    for (j = 0; j < 3; j++) { float d = car->foot[j] - w->q[j], o = w->dv[j], p = car->foot[j], v; w->q[j] = p; w->dv[j] = v = o * .9f + d * .1f; w->dd[j] = v - o; for (i = 0; i < PG_PATH; i++) { w->path[i][j] = p; p += v; v += w->dd[j]; } }
    w->scare = -1;
    /* 元も1フレーム前の値を見る (2D3300) */
    if (w->hit & 0x80FFFFFEu) { float a = fabsf((float)dot(car->m[2], w->dd)); w->scare = a > .75f ? 2 : a > .5f ? 1 : a > .2f ? 0 : -1; } else if (w->hit & 0x1F000000u) w->scare = w->hit & 0x8000000u ? 1 : 0;
    w->hit = car->hit;
    if (w->scare >= 0 && w->aboard) pvBump(w, w->scare);
}
void pgPlace(PgWorld *w, PgGroup *g, int type, int n, const float pos[3], int notice) {                      /* 99190, 96F30 */
    float c[3], q[3] = { 0, 0, 0 }; int i, j, k, a = 0, b; float r; memset(g, 0, sizeof *g); n = n < 1 ? 1 : n > PG_PARTY ? PG_PARTY : n; if (type < 45 || type > 106) type = 45;
    g->count = g->first = n; g->dest = -1; g->fl = notice ? P_NOTICE : 0; memcpy(c, pos, 12);
    for (i = 0; i < PG_PARTY; i++) { g->who[i] = (uint8_t)i; g->p[i].motion = NONE; g->p[i].type = (int16_t)type; }
    for (i = 0; i < n; i++) {
        PgPerson *p = &g->p[i]; PrpVec v, u; float y; int attr;
        if (!i) memcpy(q, c, 12);
        else for (k = 0; k < 16; k++) {                                                                      /* 角度は試すたびに足されていく */
            r = (float)((pgRand(w) & 3) * 2 + 15); a += k ? (int)(pgRand(w) & 0xC00) : 0x10000 / n; b = a & 0xFFFF;
            q[0] = c[0] + r * cosf((float)b / TURN); q[1] = c[1]; q[2] = c[2] - r * sinf((float)b / TURN); v.x = q[0]; v.y = q[1]; v.z = q[2]; attr = w->ground ? w->ground(w->user, &v, 18.f, &y, &u) : -1;
            if (attr == -1 || attr == 0 || attr == 2 || attr == 4 || attr == 6) continue;
            v.y = y; { float t[3] = { v.x, v.y, v.z }; for (j = 0; j < i && !(dist2(t, g->p[j].m[3]) > 225); j++) ; }      /* 元のまま: 先の誰か1人から離れていればよい */
            if (j < i) { q[1] = y; memcpy(c, q, 12); break; }
        }
        p->index = p->seat = (int16_t)i; p->speed = 1; p->prop = p->sound = -1; p->m[0][0] = p->m[1][1] = p->m[2][2] = 1; attr = floorTo(w, q, p->m[3]); p->n[1] = 1; memcpy(p->home, q, 12);
        loop(p, 0x4BA50, 0, 0); k = pgKind[type]; p->fl = (k & 1 ? 0 : 0x400u) | (k & 2 ? 0x800u : 0) | (attr == 5 || attr == 14 ? F_MASK : 0);        /* 96FC5: 海の底ならシュノーケル */
    }
}
void pgBoard(PgWorld *w, PgGroup *g, int dest) {                                                             /* 96A10。よけている人が居れば立ち直るまで待つ (96960) */
    g->dest = dest < 0 || dest >= PG_NDROP[w->city] ? 0 : dest; g->result = 1; g->done = 0; g->fl = (g->fl & ~(uint32_t)(P_DONE | P_LATE | P_FLEE)) | P_WANT;
}
void pgAlight(PgWorld *w, PgGroup *g, int rating, int dest, int next_dest) {                                 /* 96A70 */
    int i; (void)next_dest; g->result = 2 - (rating < 0 ? 0 : rating > 2 ? 2 : rating); g->dest = dest < 0 || dest >= PG_NDROP[w->city] ? 0 : dest; g->next = 8; g->done = 0; g->fl = (g->fl & ~(uint32_t)(P_DONE | P_LATE)) | P_CHANGE; for (i = 0; i < g->count; i++) P(i)->fl &= ~(uint32_t)F_SEATED;
}
void pgFlee(PgWorld *w, PgGroup *g) { (void)w; g->fl |= P_FLEE; g->done = 0; if (g->state != PG_ANGRY) { g->next = PG_ANGRY - 1; g->fl |= P_CHANGE; } }
void pgTip(PgWorld *w, int tip, int combo) {                                                                 /* 96AD0 */
    PgGroup *g = w->aboard; int i; if (!g || g->state != PG_RIDING) return; for (i = 0; i < g->count; i++) if (P(i)->sub != 1) return;
    for (i = 0; i < g->count; i++) { P(i)->fl |= F_TIP; P(i)->tip = (int16_t)(tip < 0 ? 0 : tip > 3 ? 3 : tip); P(i)->tip_combo = (int16_t)combo; }
}
