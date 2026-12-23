/* Crazy Taxi 3 (Xbox default.xbe) 係留された船 0x32090 と周遊船 0x38810 の参照実装。番地は元コード、定数は元コードの値。検証: tools/boat_check.py。説明: docs/RAIL.md */
#include <math.h>
#include <string.h>
#include "boat_ref.h"

#define A2R 9.58738e-05f

/* 0x1C57D8, 0x1C5B18, 0x1C5F78: 種類、揺れの速さ、向き、場所 */
static const struct { int16_t type, speed; uint16_t yaw; float at[3]; } boat[60] = {
    {6,20,0x3a50,{11940,-1235,12330}}, {5,120,0x3a50,{11930,-1235,12502}}, {13,10,0x3a50,{11895,-1235,12648}}, {8,70,0x3a50,{11867,-1235,12906}},
    {6,50,0xba51,{12126,-1235,12360}}, {7,60,0xba51,{12114,-1235,12455}}, {8,80,0xba51,{12092,-1235,12615}}, {9,50,0xba51,{12070,-1235,12774}},
    {10,90,0xba51,{12040,-1235,13000}}, {10,70,0xbddf,{12645,-1235,12426}}, {8,60,0xbddf,{12644,-1235,12503}}, {11,20,0xbddf,{12643,-1235,12597}},
    {7,80,0xbddf,{12623,-1235,12826}}, {12,30,0xbddf,{12623,-1235,12913}}, {9,90,0x45b0,{12990,-1235,12400}}, {8,70,0x45b0,{13020,-1235,12633}},
    {12,40,0x45b0,{13037,-1235,12786}}, {10,60,0x45b0,{13060,-1235,12950}}, {5,110,0xc667,{13160,-1235,12375}}, {6,50,0xc667,{13180,-1235,12455}},
    {11,10,0xc667,{13210,-1235,12603}}, {9,70,0xc667,{13234,-1235,12859}},
    {13,20,0x8ef0,{-12695,-50,-4720}}, {6,30,0x8ef0,{-12860,-50,-4670}}, {5,90,0x8ef0,{-12975,-50,-4645}}, {10,50,0x8ef0,{-13245,-50,-4525}},
    {9,50,0x8ef0,{-13335,-50,-4490}}, {10,40,0xef0,{-12840,-50,-5050}}, {12,10,0xef0,{-12970,-50,-5000}}, {8,30,0xef0,{-13170,-50,-4920}},
    {11,20,0xef0,{-13385,-50,-4840}}, {7,40,0xef0,{-13535,-50,-4780}}, {11,30,0x8ef0,{-13040,-50,-5295}}, {5,100,0x8ef0,{-13195,-50,-5255}},
    {13,10,0x8ef0,{-13340,-50,-5190}}, {9,60,0x8ef0,{-13510,-50,-5110}}, {6,50,0x8ef0,{-13635,-50,-5065}}, {9,40,0xef0,{-12990,-50,-5685}},
    {12,120,0xef0,{-13095,-50,-5645}}, {10,30,0xef0,{-13235,-50,-5595}}, {8,20,0xef0,{-13600,-50,-5450}}, {7,50,0xef0,{-13730,-50,-5400}},
    {8,70,0x527e,{-13600,-50,-5635}}, {4,1250,0x238e,{-15078.7139f,-950,1850.8662f}}, {4,1170,0x238e,{-15053.9346f,-950,1925.2063f}}, {4,1130,0x238e,{-15016.7646f,-950,2111.0564f}},
    {4,1100,0x238e,{-15004.374f,-950,2197.7864f}}, {4,1160,0x238e,{-14892.8643f,-950,2371.2463f}}, {4,1190,0x238e,{-14843.3047f,-950,2433.1963f}}, {4,1140,0x238e,{-14818.5244f,-950,2507.5364f}},
    {4,1180,0x238e,{-14793.7441f,-950,2569.4863f}}, {4,1100,0x238e,{-14756.9092f,-950,2604.7866f}},
    {1,0,0x5000,{-1462,-2,-4200}}, {2,20,0x4bc0,{-1367,-2,-4203}}, {3,40,0x1987,{-1367,-2,-4092}}, {2,60,0xf800,{-1336,-2,-4114}},
    {1,0,0x2345,{-1432,-2,-4070}}, {0,20,0x5950,{-592,-2,-3929}}, {0,40,0x187a,{-186,-2,-4531}}, {0,60,0xb2a1,{-96,-2,-3747}}
};
static const int16_t firstOf[4] = {0,22,52,60};
static const float centre[3][2][2] = {{{12540,12610},{1e7f,1e7f}}, {{-12700,-5000},{-14900,2200}}, {{-760,-4000},{1e7f,1e7f}}};      /* 0x189B08 */
static const uint32_t MODEL[14] = {0x7000180,0x7000181,0x7000182,0x7000183,0x48000003,0x7000184,0x7000188,0x7000189,0x700018a,0x700018b,0x700018c,0x7000185,0x7000186,0x7000187};     /* 0x189A98 */
static const uint8_t HIT[14] = {26,26,26,26,26,10,14,14,14,14,14,15,15,15};     /* 0x189AD0 */

/* 0x1C60D8, 0x1C6178: t0 < 時計 < t1 の間、毎フレーム足す。what: 0=横の速さ 2=前の速さ(スクリューの回転も決める)3=旋回 */
static const struct { int32_t t0, t1, what; float add; } plan[2][9] = {
    {{3600,3900,0,-0.002f}, {3660,4200,2,0.001f}, {3720,3840,3,-0.08f}, {3840,4500,3,-0.13f}, {4500,6300,2,0.003f}, {4500,6000,3,-0.14f}, {6300,1000000,2,0.009f}, {7800,8700,3,0.13f}, {9180,10500,3,-0.13f}},
    {{3600,3900,0,-0.002f}, {3660,4200,2,0.001f}, {3720,3840,3,-0.08f}, {3840,4500,3,-0.13f}, {4500,4800,2,0.004f}, {4800,1000000,2,0.009f}, {6300,7200,3,0.13f}, {7680,8700,3,-0.13f}}
};
static const float port[2][3] = {{-14886,-10,-1206},{564,25,8680}};     /* 0x189B50 */
static const int32_t portYaw[2] = {0x26ac,0};

static float wave(int a) { return sinf((float)(a & 0xffff)*A2R); }
static void turn(float m[3][3], int a, int i, int j) {      /* m の前に、軸 i, j の面の回転を掛ける */
    float s = wave(a), c = cosf((float)(a & 0xffff)*A2R); int k;
    for (k = 0; k < 3; k++) { float p = m[i][k], q = m[j][k]; m[i][k] = p*c + q*s; m[j][k] = q*c - p*s; }
}
static void pose(float m[3][3], int pitch, int yaw, int roll) { memset(m, 0, 36); m[0][0] = m[1][1] = m[2][2] = 1; turn(m, roll, 0, 1); turn(m, yaw, 2, 0); turn(m, pitch, 1, 2); }      /* 0x71D60: ヘリコプターと違い X, Y, Z の順 */
static float flat2(const float *a, float x, float z) { x -= a[0]; z -= a[2]; return x*x + z*z; }

/* 船 i の揺れ。戻り値: 上下のずれ */
static float sway(const Boats *b, int i, float m[3][3]) {
    float p = wave((int)((uint32_t)(boat[i].speed + 400)*b->frame)), q = wave((int)((uint32_t)(boat[i].speed + 220)*b->frame));
    pose(m, (int)(p*256.f), boat[i].yaw, (int)(q*767.f)); return q;
}
static int loose(const Boats *b) { return b->city == 0 ? firstOf[1] : b->city == 1 ? firstOf[2] - BOAT_PUSH : firstOf[2]; }        /* 押せる船(種類0-4)は、AC に無く、LV では表の終わり、SA では全部 */
static int pushed(const Boats *b, int k) { return k - loose(b); }
static void home(Boats *b) { int k, i = loose(b); for (k = i; k < b->first + b->n; k++) { b->moved[k - i][0] = boat[k].at[0]; b->moved[k - i][1] = boat[k].at[2]; } }
static void place(const Boats *b, int k, float p[3]) { int i = pushed(b, k); memcpy(p, boat[k].at, 12); if (i >= 0) { p[0] = b->moved[i][0]; p[2] = b->moved[i][1]; } }

void boatInit(Boats *b, int city) {     /* 0x32010, 0x324A0 */
    memset(b, 0, sizeof *b); b->city = city; b->first = firstOf[city]; b->n = firstOf[city + 1] - b->first; home(b);
    b->at[0] = b->at[1] = b->at[2] = 1e6f; if (city) b->rot[1] = portYaw[city - 1];       /* 最初の3分間は居ない */
}

static void ship(Boats *b, const float eye[3]) {        /* 0x38810 */
    int c = b->city - 1, i; float m[3][3], v, t; const float *p = port[c]; b->horn = 0;
    if (b->told ? b->told == 2 : b->timer > 0x2a30 && flat2(b->at, eye[0], eye[2]) > 3.6e7f && flat2(p, eye[0], eye[2]) > 3.6e7f) {
        memcpy(b->at, p, 12); memset(b->vel, 0, 12); b->turn = b->throttle = b->screw = 0; b->rot[0] = b->rot[2] = 0; b->rot[1] = portYaw[c]; b->angle = b->timer = 0;
    }
    b->throttle = 0;
    for (i = 0; i < 9 && plan[c][i].t1; i++) if (plan[c][i].t0 < b->timer && b->timer < plan[c][i].t1) {
        if (plan[c][i].what == 3) b->turn += plan[c][i].add; else { b->vel[plan[c][i].what] += plan[c][i].add; if (plan[c][i].what == 2) b->throttle = plan[c][i].add; }
    }
    b->turn *= .99f; for (i = 0; i < 3; i++) b->vel[i] *= .99f;
    b->rot[1] += (int)b->turn; b->screw += b->throttle*70.f - b->screw*.03f; b->angle += (int)(b->screw*800.f);
    pose(m, 0, b->rot[1], 0); for (i = 0; i < 3; i++) b->at[i] += b->vel[0]*m[0][i] + b->vel[1]*m[1][i] + b->vel[2]*m[2][i];
    t = (float)(b->frame % 500); v = wave((int)(t*.002f*65535.f)); b->rot[0] = (int)(v*32.f);
    t = (float)((b->frame + 87) % 520); v = wave((int)(t*.001923077f*65535.f)); b->rot[2] = (int)(v*96.f);
    t = (float)((b->frame + 54) % 510); b->at[1] = wave((int)(t*.001960784f*65535.f)) + p[1] - 40.f;
    b->timer++; b->horn = b->timer > 0x708 && b->timer % 1000 == 0 && flat2(b->at, eye[0], eye[2]) <= 3.6e7f;
}

void boatStep(Boats *b, const float eye[3]) {
    int k; b->frame++; b->near = 0;
    for (k = 0; k < 2; k++) { float x = eye[0] - centre[b->city][k][0], z = eye[2] - centre[b->city][k][1]; b->near |= x*x + z*z < 1.6e7f; }
    if (!b->near) home(b);
    if (b->city) ship(b, eye);
}

static TfHit *slot(Boats *b, int who, int type, const float at[3], float m[3][3]) {
    TfHit *h = &b->hit[b->hits]; TfOrient *o = &b->o[b->hits]; memset(h, 0, sizeof *h); memset(o, 0, sizeof *o); b->who[b->hits++] = (int16_t)who;
    memcpy(&h->pos, at, 12); memcpy(&o->fwd, m[2], 12); memcpy(&o->up, m[1], 12); h->o = o; h->type = type; return h;
}
int boatHits(Boats *b, const float car[3], TfHit **list) {      /* 元は near の間ずっと全部を登録したまま。遠い物は当たらないので出さない */
    int k; float m[3][3], p[3], x = car[0] - b->was[0], z = car[2] - b->was[1];
    if (b->held >= 120) { if (flat2(b->at, car[0], car[2]) > 4e4f) b->held = 0; }
    else if (b->hits && b->who[b->hits - 1] < 0 && b->hit[b->hits - 1].hit & 1 && x*x + z*z < 1.f) b->held++; else b->held = 0;
    b->was[0] = car[0]; b->was[1] = car[2]; b->hits = 0;
    if (b->near) for (k = b->first; k < b->first + b->n && b->hits < BOAT_HITS; k++) {
        place(b, k, p); if (flat2(p, car[0], car[2]) > 4e4f || fabsf(p[1] - car[1]) > 200.f) continue;
        sway(b, k, m); list[b->hits] = slot(b, k, HIT[boat[k].type], p, m);
    }
    if (b->city && b->held < 120 && b->hits < BOAT_HITS && flat2(b->at, car[0], car[2]) < 1.6e5f) { memcpy(p, b->at, 12); p[1] -= 30.f; pose(m, b->rot[0], b->rot[1], b->rot[2]); list[b->hits] = slot(b, -1, 23, p, m); }
    return b->hits;
}
void boatMoved(Boats *b, TfGround ground, void *user, BoatWalls walls, void *wallUser) {        /* 0x32273 */
    int i;
    for (i = 0; i < b->hits; i++) {
        int k = b->who[i], j = k < 0 ? -1 : pushed(b, k); TfVec q, n; float p[3], y;
        if (j < 0 || (b->hit[i].pos.x == b->moved[j][0] && b->hit[i].pos.z == b->moved[j][1])) continue;
        p[0] = b->hit[i].pos.x; p[1] = boat[k].at[1] - 10.f; p[2] = b->hit[i].pos.z; if (walls) walls(wallUser, p, 25.f);
        q.x = p[0]; q.y = boat[k].at[1]; q.z = p[2];
        if (ground(user, &q, .1f, &y, &n) != -1 && y < q.y) { b->moved[j][0] = p[0]; b->moved[j][1] = p[2]; }
    }
}

static FlyPart *put(FlyPart *o, uint32_t id, float m[3][3], const float at[3], float x, float y, float z) {
    int k; o->id = id; memcpy(o->m, m, 36); for (k = 0; k < 3; k++) o->m[3][k] = at[k] + x*m[0][k] + y*m[1][k] + z*m[2][k]; return o + 1;
}
static int seen(const Boats *b, const float eye[3], int zone) { return flat2(b->at, eye[0], eye[2]) <= 3.6e7f && (b->city != 2 || (zone >= 0x4f && zone <= 0x63) || (zone >= 0xd0 && zone <= 0xd6)); }      /* 0x39690 */
int boatParts(const Boats *b, const float eye[3], int zone, FlyPart *out) {
    FlyPart *o = out; float m[3][3], w[3][3], p[3], x, y, z; int k;
    if (b->near) for (k = b->first; k < b->first + b->n; k++) { place(b, k, p); p[1] += sway(b, k, m); o = put(o, MODEL[boat[k].type], m, p, 0, 0, 0); }
    if (!b->city || !seen(b, eye, zone)) return (int)(o - out);
    pose(m, b->rot[0], b->rot[1], b->rot[2]); o = put(o, b->city == 1 ? 0x4800003d : 0x4700002f, m, b->at, 0, 0, 0);
    if (b->city == 1) { memcpy(w, m, 36); turn(w, (int)((float)b->angle*.04f), 1, 2); o = put(o, 0x4800003f, w, b->at, 0, 0, 0); x = 13.5f; y = -8.5f; z = -67.5f; } else { x = 19.3f; y = -17.f; z = -82.5f; }
    for (k = -1; k < 2; k += 2) { put(o, b->city == 1 ? 0x4800003e : 0x47000030, m, b->at, (float)k*x, y, z); memcpy(w, m, 36); turn(w, 0xf8e5, 1, 2); turn(w, k*b->angle, 0, 1); memcpy(o->m, w, 36); o++; }
    return (int)(o - out);
}

static float srnd(BoatSpray *s) { s->seed = s->seed*0x41c64e6du + 0x3039; return (float)(s->seed >> 16 & 0x7fff); }      /* 0xE581F */
float sprayAlpha(const BoatSpray *s, int i) { int h = s->b[i].life/2, m = s->b[i].life - h; return m < s->b[i].age ? 1.f - (float)(s->b[i].age - h)/(float)m : 1.f; }
void boatSpray(BoatSpray *s, const Boats *b, const float eye[3], int zone, int below) {
    int i, j, k, n; float m[3][3], w[3][3], x, y, z, u, f;
    for (i = n = 0; i < s->n; i++) {
        float *v = s->b[i].v, d; if (s->b[i].age >= s->b[i].life) continue;
        s->b[n] = s->b[i]; v = s->b[n].v; for (k = 0; k < 3; k++) s->b[n].p[k] += v[k];
        v[1] += .07f; d = 1.f - .05f*sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]); for (k = 0; k < 3; k++) v[k] *= d; s->b[n++].age++;
    }
    s->n = n; if (!b->city || !below || b->frame & 3 || b->screw <= .3f || !seen(b, eye, zone)) return;
    pose(m, b->rot[0], b->rot[1], b->rot[2]); if (b->city == 1) { x = 13.5f; y = -8.5f; z = -67.5f; } else { x = 19.3f; y = -17.f; z = -82.5f; }
    for (k = -1; k < 2; k += 2) for (i = 0; i < ((int)srnd(s) & 15); i++) {
        float a[3], v[3]; memcpy(w, m, 36); turn(w, 0xf8e5, 1, 2); turn(w, k*b->angle, 0, 1); turn(w, (int)(srnd(s)*.0109866634f*182.044449f + .5f), 0, 1);      /* 向きは1度刻みでない乱数 */
        a[0] = 0; a[1] = b->city == 1 ? -4.8f : -8.1f; a[2] = b->city == 1 ? -23.5f : -43.5f;
        u = srnd(s)*3.05185094e-5f; f = srnd(s)*3.05185094e-5f; v[0] = f*.4f - .2f; v[1] = u - .5f; v[2] = (srnd(s)*-9.155553e-6f - 1.f)*b->screw*.2f;
        j = (int)srnd(s) % 10 + 10; if (s->n == SPRAY_MAX) return;
        for (n = 0; n < 3; n++) { s->b[s->n].p[n] = b->at[n] + (float)k*x*m[0][n] + y*m[1][n] + z*m[2][n] + a[1]*w[1][n] + a[2]*w[2][n]; s->b[s->n].v[n] = v[0]*w[0][n] + v[1]*w[1][n] + v[2]*w[2][n]; }
        s->b[s->n].life = (int16_t)j; s->b[s->n++].age = 0;
    }
}
