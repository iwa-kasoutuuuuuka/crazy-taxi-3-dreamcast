/* Crazy Taxi 3 (Xbox default.xbe) 自車物理の参照実装。
 * 各関数の先頭の番地が元コード。定数はすべて元コードの値(推測の定数は無い)。
 * 検証: tools/phys_check.py が元コードをエミュレーター(tools/phys_emu.py)で動かし、関数ごとに比較する。
 *
 * 単位: 1フレーム = 1/60秒、約10単位 = 1m、角度 0x10000 = 1周、質量 = 重量/9.8。
 * 座標: +Y上、前方 = (sin yaw, 0, cos yaw)、車体座標 +X側の車輪が偶数番。行ベクトル v*M。
 * 省いた処理: 音 0x11090/0x43390、振動 0x9FC80、描画 0x1A380系、他車・物・IKENAI_SP の壁との衝突 0x272A0 とその反映 0x22A10、
 *   復帰地点検索 0x3B400。動く床で車を運ぶ所(0x23DA4)は drive.c の側。該当箇所に番地を書いた。
 *   これらを使う場面では元コードと一致しない。
 */
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API
#endif

typedef struct { float x, y, z; } Vec3;
typedef struct { float m[3][3]; Vec3 t; } Mtx;

/* 車輪 0x84バイト。並び: 0=前+X 1=前-X 2=後+X 3=後-X */
typedef struct {
    int32_t attr;       /* 00 接地面の属性。-1=浮いている/壁 */
    int32_t pad04;
    float   susLoad;    /* 08 サスペンションに掛ける荷重 */
    float   pad0c;
    float   load;       /* 10 タイヤ荷重 */
    float   gripMax;    /* 14 グリップ上限 */
    float   traction;   /* 18 前後方向の摩擦力 */
    float   drive;      /* 1C 駆動力 */
    float   side;       /* 20 横力 */
    float   split;      /* 24 駆動配分 */
    float   mu;         /* 28 */
    float   roll;       /* 2C 転がり抵抗 */
    float   sus;        /* 30 サスペンション位置 */
    float   susV;       /* 34 その速度 */
    float   gap;        /* 38 地面との差 */
    float   vforce;     /* 3C 上下力(毎フレーム×0.01で減衰) */
    float   over;       /* 40 グリップ超過率 */
    Vec3    fBody;      /* 44 車体座標の力 x=横 z=縦 */
    Vec3    fHead;      /* 50 進行方向座標の力 */
    Vec3    pt5c;       /* 5C */
    Vec3    hub;        /* 68 前位置の角 → 後段では車輪の上端 */
    Vec3    err;        /* 74 新位置の角 → 後段では衝突のずれ(車体座標) */
    int16_t steer;      /* 80 */
    int16_t spin;       /* 82 */
} Wheel;

/* 車両 0x450バイト(元の番地 0x21C820)。ポインター欄は元の番地のまま保持し、ここでは使わない */
typedef struct {
    Vec3 colPos;            /* 000 */
    Vec3 disp;              /* 00C 今フレームの移動量 */
    int32_t pad18[2];
    uint32_t hitFlags;      /* 020 他車・物との衝突 */
    int32_t pad24[11];
    float yawRate;          /* 050 rad/frame */
    int32_t pad54;
    int32_t state;          /* 058 0=停止 1=開始 2=走行 3=初期化 */
    int32_t pad5c[5];
    uint32_t hitMask;       /* 070 触れた属性のビット */
    uint32_t pWheelPos, pCorner, pModel, pad80;
    Vec3 pos;               /* 084 */
    int32_t rot[3];         /* 090 pitch, yaw, roll */
    Vec3 prevPos;           /* 09C */
    int32_t prevRot[3];     /* 0A8 */
    int32_t padb4[7];
    float world[16];        /* 0D0 */
    int32_t heading;        /* 110 速度の向き */
    int32_t corr[3];        /* 114 pitch, yaw, roll の補正(0x21A00→次フレーム) */
    Vec3 vel;               /* 120 */
    Vec3 prevVel;           /* 12C */
    int16_t steer; int16_t pad13a;  /* 138 */
    float accel, brake;     /* 13C 140 */
    int32_t gear;           /* 144 0=後退 1..5 */
    int32_t engaged;        /* 148 */
    float mass, radius;     /* 14C 150 */
    float cgFront, cgRear, cgShift; /* 154 158 15C */
    float length, width, height;    /* 160 164 168 */
    float invPitch, invYaw, invRoll;/* 16C 170 174 */
    float torque, rpm;      /* 178 17C */
    float speed;            /* 180 単位/frame 符号付き */
    float speedRpm;         /* 184 */
    int32_t pad188;
    float axleF, axleR;     /* 18C 190 */
    float overAvg;          /* 194 */
    int32_t pad198[3];
    float slipF, muF;       /* 1A4 1A8 */
    int32_t pad1ac;
    float slipR, muR;       /* 1B0 1B4 */
    float muAvg;            /* 1B8 */
    int16_t rYaw, rRoll, rPitch, pad1c2;  /* 1BC 1BE 1C0 */
    Wheel w[4];             /* 1C4 */
    int32_t dash;           /* 3D4 0=無 1=D直後 2=ダッシュ 3=R直後 4=ドリフト */
    int32_t dashT;          /* 3D8 */
    float accelAtShift;     /* 3DC */
    int32_t hop;            /* 3E0 0 / 2=溜め / 4=空中 */
    float hopT;             /* 3E4 */
    int32_t grounded;       /* 3E8 */
    int32_t pad3ec[25];
} Car;
_Static_assert(sizeof(Wheel) == 0x84 && sizeof(Car) == 0x450, "layout");
_Static_assert(offsetof(Car, pos) == 0x84 && offsetof(Car, vel) == 0x120 && offsetof(Car, muAvg) == 0x1b8 && offsetof(Car, dash) == 0x3d4, "layout");

/* サスペンション定数(0x21C6B4..0x21C70C) と車種データ */
typedef struct {
    int32_t id;                     /* 0x2BA380 */
    float susMin, susMax;           /* 21C6B4 21C6E8 */
    float restF, restR;             /* 21C6B8 21C6EC 毎フレーム変わる */
    float kF, kR, dampF, dampR;     /* 21C6C4 21C70C 21C6F8 21C6DC */
    int32_t liftCount;              /* 21C7C4 */
    Vec3 wheel[4], corner[4];       /* car_74 / car_78 の先 */
} Tune;

/* 操作(0x2BA26A..)。press/release はそのフレームの変化 */
typedef struct {
    uint8_t steer, accel, brake, pad;
    int16_t d, dPress, r, rPress, hop, hopPress, hopRelease;
} Pad;

/* COL の面 0x4Cバイト。nv==3 の三角形は v[1],v[2],v[3]。v[0] は半径 rad の外接円の中心にだけ使う */
typedef struct { Vec3 n; float d, rad; Vec3 v[4]; int32_t attr; int32_t nv; } Face;
typedef struct { int32_t nGround, nAll; const int32_t *face; } Cell; /* 元の +8 / +A / +C。上向き検索は先頭nGround件だけ */
typedef struct { int32_t x0, z0, nx, count; float size; const Cell *cell; const Face *face; const float *bounce; } World;

#define ANG 9.58738e-05f            /* 0x12A718 */
#define RAD2ANG 10430.37806021874  /* 0x12D580、倍精度。ANG との積がちょうど1なので、atanAng と dp の切り捨てが1単位変わる。floatでは合わない */
#define BAD(a) ((a) == 2 || (a) == 4 || (a) == 6)   /* 壁・障害物・進入不可 */
#define BADMASK 0x54u

static float surfMu[27]   = {1.1f,1.05f,.6f,.94f,.7f,.94f,.5f,.92f,.96f,.94f,1.02f,.98f,1.1f,1.02f,.97f,.28f,1.1f,1.02f,1.1f,1.02f,1.02f,1.02f,1.1f,.94f,1.1f,1.1f,.98f}; /* 0x12DC4C */
static float surfRoll[27] = {.01f,.023f,.25f,.025f,.2f,.031f,.2f,.03f,.028f,.028f,.022f,.024f,.01f,.023f,.04f,.0005f,.01f,.022f,.01f,.022f,.023f,.023f,.2f,.028f,.01f,.01f,.015f}; /* 0x12DCC4 */
static const float gearRatio[2][6] = {
    {-11.505f, 13.5228f, 8.3544f, 6.3012f, 4.6374f, 3.54f},     /* 0x12DC14 */
    {-4.602f, 12.8148f, 8.0358f, 5.9472f, 4.2834f, 3.186f}};    /* 0x12DC2C 車13 */

static Vec3 V(float x, float y, float z) { Vec3 v = {x, y, z}; return v; }
static Vec3 add(Vec3 a, Vec3 b) { return V(a.x+b.x, a.y+b.y, a.z+b.z); }
static Vec3 sub(Vec3 a, Vec3 b) { return V(a.x-b.x, a.y-b.y, a.z-b.z); }
static Vec3 mul(Vec3 a, float s) { return V(a.x*s, a.y*s, a.z*s); }
static Vec3 mid(Vec3 a, Vec3 b) { return mul(add(a, b), .5f); }
static float dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static float angf(int a) { return (float)(a & 0xffff) * ANG; }
static int s16(int a) { return (int16_t)a; }

/* 0xA9A50/0xA9690: v * Rz(roll) * Rx(pitch) * Ry(yaw) */
static Mtx __attribute__((noinline)) rotmMake(int pitch, int yaw, int roll) {
    float sx = sinf(angf(pitch)), cx = cosf(angf(pitch)), sy = sinf(angf(yaw)), cy = cosf(angf(yaw)), sz = sinf(angf(roll)), cz = cosf(angf(roll));
    Mtx m = {{{cz*cy + sz*sx*sy, sz*cx, -cz*sy + sz*sx*cy},
              {-sz*cy + cz*sx*sy, cz*cx, sz*sy + cz*sx*cy},
              {cx*sy, -sx, cx*cy}}, {0, 0, 0}};
    return m;
}
/* 同じ角度で何度も呼ばれる(1台の4輪、表示、当たり)。最近の16個を覚えておき、同じ角度なら計算済みの行列をそのまま返す */
static Mtx __attribute__((noinline)) rotm(int pitch, int yaw, int roll) {
    static struct { int32_t a, b, pad[2]; Mtx m; } memo[16];
    int32_t a = (int32_t)((uint32_t)(pitch & 0xffff) | (uint32_t)roll << 16), b = (yaw & 0xffff) | 0x10000;                /* b は0にならない: 空の欄と区別 */
    unsigned h = (unsigned)(pitch ^ pitch >> 5 ^ yaw ^ yaw >> 4 ^ yaw >> 9 ^ roll * 3 ^ roll >> 6) & 15;
    if (memo[h].a != a || memo[h].b != b) { memo[h].m = rotmMake(pitch, yaw, roll); memo[h].a = a; memo[h].b = b; }
    return memo[h].m;
}
static Vec3 rot(const Mtx *m, Vec3 v) {
    return V(v.x*m->m[0][0] + v.y*m->m[1][0] + v.z*m->m[2][0], v.x*m->m[0][1] + v.y*m->m[1][1] + v.z*m->m[2][1], v.x*m->m[0][2] + v.y*m->m[1][2] + v.z*m->m[2][2]);
}
static Vec3 unrot(const Mtx *m, Vec3 v) {   /* 逆回転 */
    return V(v.x*m->m[0][0] + v.y*m->m[0][1] + v.z*m->m[0][2], v.x*m->m[1][0] + v.y*m->m[1][1] + v.z*m->m[1][2], v.x*m->m[2][0] + v.y*m->m[2][1] + v.z*m->m[2][2]);
}
static Vec3 xform(const Mtx *m, Vec3 v) { return add(rot(m, v), m->t); }
static int atanAng(float x, float z) { return (int)((double)atan2f(x, z) * RAD2ANG); }  /* 0x71FB0(-x,z) */
static int angDiffScaled(float k, int a, int b) {   /* 0x720C0: 近い側の (a-b)*k */
    int d = s16(a - b); if (d == -0x8000) d = 0x8000;
    return s16((int)((float)d * k));
}
static void angApproach(float k, int target, int32_t *a, int full) {  /* 0x72050: 差がfull未満なら一致、以上なら差*k */
    int d = s16(target - *a), n = d < 0 ? -d : d;
    if (n >= full) n = (int)((float)n * k) & 0xffff;
    *a += d < 0 ? -n : n;
}
static float toRpm(const Car *c, float v) { return v * 3600.f / (c->radius * 6.283f); }
static void setVelFromHeading(Car *c) { c->vel.x = sinf(angf(c->heading)) * c->speed; c->vel.z = cosf(angf(c->heading)) * c->speed; }

/* ---------------------------------------------------------------- 衝突 */
typedef struct { const Face *f; float dn, t; } Hit;

/* 0x29550: 半径radiusの球(実際は平面を法線方向へradiusずらした面)と線分。裏面は当たらない */
static int hitFace(Vec3 p, Vec3 d, float radius, float len, const Face *f, Hit *h) {
    float dn = dot(d, f->n), t; Vec3 a, b, c0; int i, first; float r2;
    if (dn >= 0) return 0;
    t = -((dot(p, f->n) + f->d) - radius) / dn;
    if (t >= h->t || t < -radius / len) return 0;
    /* 進行方向に垂直な面へ投影して判定 */
    a = sub(f->v[0], p); r2 = dot(a, a) - dot(a, d) * dot(a, d) / (len * len);
    if (f->rad * f->rad < r2) return 0;
    first = f->nv == 3 ? 1 : 0; c0 = sub(f->v[first], p); a = c0;
    for (i = first + 1; i <= 4; i++) {
        b = i == 4 ? c0 : sub(f->v[i], p);
        if ((a.y*b.z - a.z*b.y)*d.x + (a.z*b.x - a.x*b.z)*d.y + (a.x*b.y - a.y*b.x)*d.z < 0) return 0;
        a = b;
    }
    h->f = f; h->dn = dn; h->t = t; return 1;
}
/* 0x2A0E0 + 0x29AA0: 格子を最大15個たどって最も近い面 */
static int nearest(const World *w, Vec3 p, Vec3 d, float radius, Hit *h) {
    float len = sqrtf(dot(d, d)), tmax = h->t, tx, tz, bx, bz; int found = 0, n, i;
    int cx, cz, ex, ez, sx, sz, row, col;
    if (len == 0) return 0;
    cx = (int)floorf(p.x / w->size); cz = (int)floorf(p.z / w->size);
    ex = (int)floorf((p.x + d.x) / w->size); ez = (int)floorf((p.z + d.z) / w->size);
    sx = ex > cx ? 1 : ex < cx ? -1 : 0; sz = ez > cz ? 1 : ez < cz ? -1 : 0;
    bx = (float)(cx + (sx > 0)) * w->size; bz = (float)(cz + (sz > 0)) * w->size;
    tx = sx ? (bx - p.x) / d.x : 3.402823466e38f; tz = sz ? (bz - p.z) / d.z : 3.402823466e38f;
    col = cx - w->x0; row = cz - w->z0;
    for (n = 0; n < 15; n++) {
        int idx = col + w->nx * row; float exit; const Cell *c;
        if (idx < 0 || idx >= w->count) break;
        c = &w->cell[idx];
        if (!c->face) break;    /* 空の格子で打ち切る(元コードどおり) */
        if (tx < tz) { exit = tx; bx += sx * w->size; tx = (bx - p.x) / d.x; col += sx; }
        else { exit = tz; if (sz) { bz += sz * w->size; tz = (bz - p.z) / d.z; } row += sz; }
        if (exit > 1.f) exit = 3.402823466e38f;
        for (i = 0; i < c->nAll; i++) {
            const Face *f = &w->face[c->face[i]]; Vec3 q = sub(p, f->v[0]); float r = len + radius + f->rad;
            if (dot(q, q) < r * r) found |= hitFace(p, d, radius, len, f, h);
        }
        if (tmax * exit >= h->t || exit > 1.f) break;
    }
    return found;
}
typedef struct { uint32_t mask; float t0; } Sweep;
/* 0x2A520: 面に沿って滑らせながら進める(最大50回)。属性2と6はbounce=1で跳ね返る。p,dを結果で上書き */
static Sweep sweep(const World *w, Vec3 *p, Vec3 *d, float radius) {
    Sweep s = {0, 1.f}; Hit h = {0, 0, 1.f}; float remain = 1.f; int guard = 50, first = 1;
    while (nearest(w, *p, *d, radius, &h)) {
        if (h.t == 0 && --guard <= 0) return s;
        *p = add(*p, mul(*d, h.t));
        *d = add(*d, mul(h.f->n, -(w->bounce[h.f->attr] + 1.f) * h.dn));
        if (first) { s.t0 = h.t; first = 0; }
        s.mask |= 1u << h.f->attr;
        remain -= h.t; h.t = remain;
    }
    /* 元コードは1回以上当たった後は残り分、当たらなければ全量進む */
    *p = add(*p, mul(*d, first ? 1.f : h.t));
    return s;
}
/* 0x2A7D0: 最初に当たる面だけ。当たらなければ属性-1 */
static int cast(const World *w, Vec3 p, Vec3 d, float radius, float *t) {
    Hit h = {0, 0, 1.f}; if (!nearest(w, p, d, radius, &h)) return -1;
    *t = h.t; return h.f->attr;
}
/* 0x297F0: 真上から見た内外判定と高さ */
static int faceY(const Face *f, Vec3 p, float *y) {
    float dx = f->v[0].x - p.x, dz = f->v[0].z - p.z, ax, az, bx, bz, cx, cz; int i, first = f->nv == 3 ? 1 : 0;
    if (f->rad * f->rad < dx*dx + dz*dz) return 0;
    cx = ax = f->v[first].x - p.x; cz = az = f->v[first].z - p.z;
    for (i = first + 1; i <= 4; i++) {
        bx = i == 4 ? cx : f->v[i].x - p.x; bz = i == 4 ? cz : f->v[i].z - p.z;
        if (ax*bz - bx*az < 0) return 0;
        ax = bx; az = bz;
    }
    *y = -(f->n.x*p.x + f->n.z*p.z + f->d) / f->n.y; return 1;
}
/* 0x2A2D0: 足元の地面。p.y以下で最も高い面から始め、tol以内で上に重なる面へ繰り上げる。属性13は見ない */
API int groundAt(const World *w, Vec3 p, float tol, float *yOut) {
    int idx = (int)floorf(p.x / w->size) - w->x0 + w->nx * ((int)floorf(p.z / w->size) - w->z0), i, n = 0, below = 0, best = -1, cur;
    float yb = -3.402823466e38f, lo = 3.402823466e38f, y, ys[160]; int at[160]; const Cell *c;
    if (idx < 0 || idx >= w->count || !(c = &w->cell[idx])->face) return -1;
    for (i = 0; i < c->nGround && n < 160; i++) {
        const Face *f = &w->face[c->face[i]];
        if (!faceY(f, p, &y) || f->attr == 13) continue;    /* 属性は構造体の端にあるので、ほとんどの面が落ちる内外判定の後で見る */
        if (y > yb && y <= p.y) { yb = y; below = n; }
        if (y > yb || y <= p.y) { }
        if (y < lo) { lo = y; best = n; }
        ys[n] = y; at[n++] = f->attr;
    }
    if (!n) return -1;
    if (yb < lo) cur = best; else { lo = p.y; cur = below; }
    for (;;) {
        int prev = cur;
        for (i = n - 1; i >= 0; i--) if (ys[i] > lo && lo + tol >= ys[i]) { lo = ys[i]; cur = i; }
        if (cur == prev) break;
    }
    *yOut = ys[cur]; return at[cur];
}

/* ---------------------------------------------------------------- 入力 */
API void padApply(Car *c, const Pad *p) {   /* 0x227B0 */
    float s = ((float)p->steer - 128.f) * .0078125f, y; int v;
    if (s > 1) s = 1; if (s < -1) s = -1;
    if (s > 0)      { y = -(s - .04f); if (y > 0) y = 0; if (y > -.06f) y = y*y*-16.66667f; }
    else if (s < 0) { y = -(s + .04f); if (y < 0) y = 0; if (y < .06f)  y = y*y*16.66667f; }
    else y = 0;
    v = (int)(y * 4500.f); c->steer = (int16_t)(v > 0x1100 ? 0x1100 : v < -0x1100 ? -0x1100 : v);
    c->accel = (float)p->accel / 255.f * 1.2f - .2f; c->brake = (float)p->brake / 255.f * 1.3f - .3f;
    c->accel = c->accel < 0 ? 0 : c->accel > 1 ? 1 : c->accel; c->brake = c->brake < 0 ? 0 : c->brake > 1 ? 1 : c->brake;
}

/* 0x1EAE0: ホップ、ダッシュ/ドリフトの状態遷移、サスペンション基準位置 */
API void tricks(Car *c, Tune *t, const Pad *p) {
    int i;
    c->grounded = 0;
    for (i = 0; i < 4; i++) { if (c->w[i].attr != -1 && !BAD(c->w[i].attr)) c->grounded = 1; c->w[i].vforce *= .01f; }

    if (c->hop == 0 && p->hopPress && c->grounded) { c->hop = 2; c->hopT = 0; }         /* 音4 */
    if (c->hop == 2) {
        if (p->hop) c->hopT += 1.f;
        if (!c->grounded || p->hopRelease || c->hopT >= 13.f) {
            float b = fabsf(c->speed) * .1428571f + .7f; if (b > 1) b = 1;
            c->vel.y += b * (c->hopT < 4 ? 3.f : c->hopT < 7 ? 3.3f : c->hopT < 10 ? 3.6f : 3.9f);
            c->w[0].vforce += c->hopT * 2.153846f + 28.f; c->w[1].vforce += c->hopT * 2.153846f + 28.f;
            c->hop = 4;                                                                 /* 振動、音0 */
        }
    } else if (c->hop == 4 && c->grounded) {
        for (i = 0; i < 4; i++) if (!BAD(c->w[i].attr)) { c->hop = 0; break; }          /* 音1 */
    }
    if (c->hop == 2) { t->restF = 3.f - c->hopT * .1923077f; t->restR = c->hopT * .1769231f + 3.f; }

    switch (c->dash) {
    case 0:
        if (p->dPress)      { c->dashT = 10; c->accelAtShift = c->accel; c->dash = 1; }
        else if (p->rPress) { c->dashT = 10; c->accelAtShift = c->accel; c->dash = 3; }
        break;
    case 1: case 3:     /* D直後: 残り3以上でアクセル急増 → 90フレーム。R直後: 残り4以上 → 60フレーム */
        if (c->dashT <= 0) { c->dash = 0; break; }
        if (c->dashT > (c->dash == 1 ? 2 : 3) && c->accel - c->accelAtShift > .8f) { c->dashT = c->dash == 1 ? 90 : 60; c->dash = 2; break; }
        if (c->dash == 1 ? p->r : p->d) c->dash = 4;                                     /* 反対のギア → ドリフト、音7 */
        c->dashT--; break;
    case 2:
        if (!c->grounded && c->gear != 0 && fabsf(c->speed) < 4.5f) {
            c->speed += .25f;
            c->vel.x += sinf(angf(c->rot[1])) * .25f; c->vel.z += cosf(angf(c->rot[1])) * .25f;
            c->heading = atanAng(c->vel.x, c->vel.z); c->speedRpm = toRpm(c, c->speed);
        }
        if (--c->dashT <= 0) c->dash = 0;
        break;
    case 4: if (!p->d && !p->r) c->dash = 0; break;
    }
    if (c->dash == 2) for (i = 0; i < 4; i++) if (BAD(c->w[i].attr)) c->dash = 0;
    /* 注意: ここで基準位置は常に上書きされる。上の溜め中の値は dash==2 以外でも残らない(0x1F1A0) */
    if (c->dash != 2) { t->restF = t->restR = 3.f; }
    else if (c->dashT > 60) { t->restF = 8.f; t->restR = 0; }
    else { t->restF = .08333334f * (float)c->dashT + 3.f; t->restR = 3.f - (float)c->dashT * .05f; }
}

/* ---------------------------------------------------------------- 駆動 */
static float slipRatio(float a, float b) {  /* 0x1DC00 */
    float m = a < b ? b : a, o = a < b ? a : b, s;
    if (m == 0) s = fabsf(o * .01333333f);
    else { s = fabsf((m - o) / m); if (fabsf(m) < 80.f) s *= fabsf(m * .01333333f); }
    return s > 1 ? 1 : s;
}
static float slipMu(float s) {              /* 0x1DE60 */
    float m = s < .01f ? 1.07f - s*21.f : s < .06f ? (s - .01f)*2 + .86f : s < .11f ? (s - .06f)*2 + .96f : s < .21f ? 1.06f - (s - .11f)*1.5f : .91f - (s - .21f)*.425f;
    return m < .72f ? .72f : m;
}
API void slip(Car *c) {                     /* 0x1F1D0 */
    Mtx m = rotm(c->rot[0], c->rot[1] - c->heading, c->rot[2]); float lon = rot(&m, V(0, 0, c->speedRpm)).z;
    c->slipF = c->w[0].attr == -1 && c->w[1].attr == -1 ? 0 : slipRatio(c->axleF, lon);
    c->slipR = c->w[2].attr == -1 && c->w[3].attr == -1 ? 0 : slipRatio(c->axleR, lon);
    c->muF = slipMu(c->slipF); c->muR = slipMu(c->slipR);
}
static float torqueCurve(int id, float r) { /* 0x1CE80 */
    if (r <= 2000.f) return r * .006f;
    if (id == 12) return r > 5000.f ? 14.5f - (r - 5000.f)*.009666666f : (r - 2000.f)*.0008333334f + 12.f;
    if (id < 12)  return r > 6000.f ? 15.f - (r - 6000.f)*.006f : (r - 2000.f)*.00075f + 12.f;
    if (id == 13) return r > 6000.f ? 15.f - (r - 6000.f)*.005f : (r - 2000.f)*.00075f + 12.f;
    return r > 6000.f ? 17.5f - (r - 6000.f)*.0035f : (r - 2000.f)*.00125f + 12.f;
}
API void engine(Car *c, const Tune *t, const Pad *p) {  /* 0x1CF90 */
    const float *g = gearRatio[t->id == 13]; float ratio = g[c->gear], w, cur; int dashGear = t->id == 12 ? 3 : 4;
#define NET(r) (torqueCurve(t->id, r) - (r)*.001375f)
    c->torque = (torqueCurve(t->id, c->rpm < 2900.f ? 2900.f : c->rpm) + 3.f) * c->accel;
    if (c->torque < 0) c->torque = 0;
    c->torque -= c->rpm * .001375f;
    if (c->gear != 0 && p->r && !p->d) c->gear = 0;     /* 音2 */
    if (c->gear == 0) { if (p->d) c->gear = 1; }        /* 音3 */
    else if (!c->engaged || c->axleR < 0) c->gear = 1;
    else {
        w = fabsf(c->axleR); cur = NET(w * ratio);      /* ratioは変速前の値 */
        if (c->gear > 1 && NET(w * g[c->gear-1]) * 1.6f > cur) c->gear--;
        if (c->dash == 2 && c->gear >= dashGear) c->gear = dashGear;    /* ダッシュ中の上限 */
        else if ((c->dash == 2 || c->gear < (t->id == 12 ? 4 : 5)) && NET(w * g[c->gear+1]) * .4f > cur) c->gear++;
    }
    if (!c->engaged) { c->rpm += c->torque * 9.358318f; c->torque = 0; }
    else c->rpm += (ratio * c->axleR - c->rpm) * (fabsf(c->speed) < 14.f ? .03395f : .03115f);
}

/* ---------------------------------------------------------------- タイヤ */
static void steerWheels(Car *c, const Tune *t) {    /* 0x1D280 */
    int s = c->steer, r, i;
    if (t->id == 13) { r = (int)((float)s * .1f); c->w[0].steer = c->w[1].steer = (int16_t)r; c->w[2].steer = c->w[3].steer = (int16_t)-s; return; }
    r = s < 0x500 && s > -0x500 ? (int)((float)s * .25f) : s > 0 ? (int)(320. - (double)(s - 0x500)*(double).1f) : (int)(-320. - (double)(s + 0x500)*(double).1f); /* 倍精度が要る: 最大舵で元は15、単精度だと16 */
    for (i = 0; i < 4; i++) c->w[i].steer = (int16_t)(i < 2 ? s : r);
}
static void loads(Car *c) {                         /* 0x1D440 */
    Mtx m = rotm(0, -c->rot[1], 0); Vec3 a = rot(&m, sub(c->vel, c->prevVel)); float lon, lat, v = fabsf(c->speed); int i;
    if (c->hitFlags & 0x9ffffffe) a = mul(a, .195f);
    /* |Δv|^2 > 0.25 で振動 0x9FC80 */
    lon = c->height * c->mass * a.z * 1.5f / (c->cgFront + c->cgRear); lon = lon > 160.f ? 160.f : lon < -200.f ? -200.f : lon;
    if (lon > 0)      { c->cgShift = lon / c->mass * c->cgRear;  if (c->cgShift > c->cgRear * .7f)   c->cgShift = c->cgRear * .7f; }
    else if (lon < 0) { c->cgShift = lon / c->mass * c->cgFront; if (c->cgShift < c->cgFront * -.7f) c->cgShift = c->cgFront * -.7f; }
    else c->cgShift = 0;
    lat = c->height * c->mass * a.x * 1.5f / c->width; lat = lat > 200.f ? 200.f : lat < -200.f ? -200.f : lat;
    c->prevVel = c->vel;
    if (c->state == 0 || c->state == 3) lon = lat = 0;
    c->muAvg = 0;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i]; float fs = i < 2 ? -1.f : 1.f, ls = i & 1 ? 1.f : -1.f; int k = w->attr;
        w->susLoad = c->mass*.25f + fs*lon*1.5f + ls*lat*.75f;
        w->load    = c->mass*.25f + fs*lon*.89f + ls*lat*.15f;
        w->pad0c = 0;
        /* 属性-1の時、元コードは表の1つ前(0x12DC48 / 0x12DCC0)を読む。どちらも0 = 浮いた車輪は摩擦なし */
        w->mu = (k < 0 ? 0.f : surfMu[k]) * (i < 2 ? c->muF : c->muR);
        c->muAvg += w->mu * .25f;
        w->roll = (k < 0 ? 0.f : surfRoll[k]) * w->load * c->radius;
        w->gripMax = w->mu * w->load * c->radius * (i < 2 ? .1775f : .1988f);
        if (v > 11.f) { float q = v * .09090909f; w->roll *= q*q*q; q = 11.f / v; w->gripMax *= q*q*q; }
    }
}
static float dragCurve(float x) { x *= .006f; return x <= 100.f ? x*.002f + 1.f : x <= 170.f ? (x - 100.f)*.007142857f + 1.2f : (x - 170.f)*.001428571f + 1.7f; } /* 0x1DE00 */
static float cornering(int a, float L) {            /* 0x1DAB0: スリップ角×荷重 → 横力 */
    float f, g, d; a = s16(a);
    if (a >= -0x480 && a <= 0x480) f = (float)a * .0002249465f;
    else { d = (float)(a > 0 ? a - 0x480 : -a - 0x480); f = d * (1.f - atanf(.0001860119f*d)*6.103516e-05f) * 8.033805e-05f + .2591384f; if (a < 0) f = -f; }
    if (L < 30.61224f) g = L * .2f;
    else if (L < 51.02041f) g = (1.f - atanf(.049f*(L - 30.61224f))*6.103516e-05f) * ((L - 30.61224f)*.2f) + 6.122449f;
    else g = 8.163265f - (L - 51.02041f)*.2f;
    g *= .995f; if (g < .15f) g = .15f;
    return f * g;
}
API void wheelForces(Car *c, const Tune *t) {       /* 0x1DF20 */
    float sumF = 0, sumR = 0, sumZ = 0, tq, R = c->radius; int i;
    steerWheels(c, t); loads(c);
    tq = gearRatio[t->id == 13][c->gear] * c->torque;
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i]; int rear = i >= 2, a; Mtx m; Vec3 lv; float om = rear ? c->axleR : c->axleF, bf = c->brake * (rear ? -39.75f : -26.5f), s, dv, rr, br, lr, F2, F, k;
        w->drive = tq * w->split * (c->grounded ? 1.f : .4f);
        a = c->speed >= 0 ? w->steer - c->heading + c->rot[1] : c->heading - w->steer - c->rot[1];
        w->side = cornering(a, w->load) * (rear ? 1.02f : 1.f);
        if (fabsf(c->speed) < .35f) w->side *= fabsf(c->speed) * 2.857f;
        w->side *= R;
        if (c->dash == 2) { w->side *= .8f; if (rear) w->drive *= 3.f; }

        m = rotm(c->rot[0], c->heading - w->steer - c->rot[1], c->rot[2]); lv = rot(&m, V(0, 0, c->speedRpm));
        dv = om - lv.z;
        s = om == 0 ? 0 : om < 0 ? bf * -2.f : bf * 2.f;                    /* 車軸のブレーキ */
        if (w->attr != -1 && dv != 0) {
            rr = dragCurve(fabsf(dv * R * 6.283f)) * w->roll * 2.f;
            s += dv > 0 ? -rr : rr;
            s -= dv * .0002777778f * w->load * w->mu * R * 2.5f;
            if (c->dash == 4) s *= .65f;
        }
        s = (s + w->drive) * .1591551f; if (rear) sumR += s; else sumF += s;

        w->traction = dv * w->load * w->mu * R * (c->dash == 2 ? .003611111f : c->dash == 4 ? .0007638889f : .001527778f);
        if (c->gear == 0 ? w->traction > 0 : w->traction < 0) w->traction = 0;
        br = lv.z == 0 ? 0 : lv.z > 0 ? bf : -bf;                           /* 車体へのブレーキ */
        rr = lv.z == 0 ? 0 : dragCurve(fabsf(lv.z * R * 6.283f)) * w->roll * (lv.z > 0 ? -1.5f : 1.5f);
        lr = lv.x == 0 ? 0 : dragCurve(fabsf(lv.x * R * 6.283f)) * w->roll * (c->dash == 2 ? 32.f : c->dash == 4 ? 1.25f : 7.f) * (lv.x > 0 ? -1.f : 1.f);

        F2 = (br + w->drive)*(br + w->drive) + w->side*w->side;             /* 摩擦円 */
        F = w->drive == 0 && w->side == 0 ? 0 : sqrtf(F2);
        if (w->gripMax == 0) { w->over = 1.f; br = w->side = w->traction = 0; }
        else {
            w->over = F == w->gripMax ? 1.f : (F - w->gripMax) / w->gripMax;
            if (F > w->gripMax) {
                k = w->gripMax / F;
                if (c->dash == 2) { w->traction *= k*1.95f; w->side *= k*.06f; br *= k*1.95f; }
                else { w->traction *= k; w->side *= k; br *= k; }
            }
        }
        c->overAvg += w->over;
        m = c->dash == 2 ? rotm(0, 0, 0) : rotm(c->rot[0], w->steer, c->rot[2]);
        w->fBody = rot(&m, V(w->side, 0, w->traction * (fabsf(c->speed) <= 3.f ? .9f : .6f)));
        m = rotm(c->rot[0], w->steer - c->heading + c->rot[1], c->rot[2]);
        w->fHead = rot(&m, V(lr + w->side, 0, rr + w->traction + br));
        sumZ += w->fHead.z * .1591551f;
    }
    c->overAvg *= .25f; if (c->overAvg > 1) c->overAvg = 1;
    c->axleF += sumF; c->axleR += sumR;
    { float old = c->speedRpm, nw = old + sumZ; c->speedRpm = (old > 0 && nw < 0) || (old < 0 && nw > 0) ? 0 : nw; }
    c->speed = c->speedRpm * R * .001745278f;
}

/* ---------------------------------------------------------------- 姿勢 0x1F430 */
static void angleLimit(int32_t *a, int16_t *rate, int32_t *corr) {
    int v = s16(*a), n;
#define SCL(x, k) ((int)((float)((x) < 0 ? -(x) : (x)) * (k)))
    if (v > 0x2800)       { *a = 0x2800;  *rate = (int16_t)(-16 - SCL(*rate, .65f)); *corr = s16(SCL(*corr, -.65f)) - 16; }
    else if (v < -0x2800) { *a = -0x2800; *rate = (int16_t)(16 - SCL(*rate, -.65f)); *corr = s16(SCL(*corr, .65f)) + 16; }
    v = s16(*a);
    if (v > 0x2200)       { *corr -= s16(SCL(*corr, .45f)); n = SCL(*rate, .45f);  *rate = (int16_t)(*rate - n); }
    else if (v < -0x2200) { *corr += s16(SCL(*corr, .45f)); n = SCL(*rate, -.45f); *rate = (int16_t)(*rate - n); }
}
API void orientation(Car *c) {
    const Wheel *w = c->w; float k, F, r; int d, dy, dp; Mtx a, b; Vec3 f; float moment;
    moment = (w[1].fBody.x + w[0].fBody.x)*(c->cgFront + c->cgShift) - (w[3].fBody.x + w[2].fBody.x)*(c->cgRear - c->cgShift);
    d = (int)(moment * c->invYaw * 10430.23f);
    a = rotm(0, d, 0); b = rotm(c->rot[0], c->rot[1], c->rot[2]); f = rot(&b, rot(&a, V(0, 0, 1)));     /* 車体軸まわりに回した前方 */
    dp = (int)((double)atan2f(f.y, sqrtf(f.x*f.x + f.z*f.z)) * RAD2ANG) + (c->rot[0] & 0xffff);
    dy = atanAng(f.x, f.z) - (c->rot[1] & 0xffff);
    if (dy > 1 || dy < -1) c->rYaw = (int16_t)(c->rYaw + (dy & ~1));
    c->rPitch = (int16_t)(c->rPitch - dp);
    c->rRoll = (int16_t)(s16(dy) > 0 ? c->rRoll - dp : c->rRoll + dp);
    k = (1.f - c->muAvg) * .1f; if (k < 0) k = 0;
    k = c->dash == 4 ? .9f + (k > .06f ? .06f : k) : .75f + (k > .09f ? .09f : k);     /* 旋回の残り方。ドリフト中は長く残る */
    c->rYaw = (int16_t)(int)(k * (float)c->rYaw);
    c->yawRate = (float)c->rYaw * 9.587372e-05f;
    /* 0x2BA370==1 かつ停止状態なら rYaw と corr[1] を0にする(0x1F647) */
    c->rot[1] += c->corr[1] + c->rYaw; c->rot[0] += c->rPitch + c->corr[0]; c->rot[2] += c->rRoll + c->corr[2];
    c->corr[0] = c->corr[1] = c->corr[2] = 0;
    angleLimit(&c->rot[0], &c->rPitch, &c->corr[0]); angleLimit(&c->rot[2], &c->rRoll, &c->corr[2]);

    F = w[1].fHead.x + w[0].fHead.x; r = w[3].fHead.x + w[2].fHead.x;                   /* 速度の向きの変化 */
    F = c->dash == 4 ? F*.75f + r*.75f : F + r;
    if (F != 0) {
        r = c->speed*c->speed*c->mass*2.15f / F; if (r >= 0 && r < 60.f) r = 60.f; else if (r < 0 && r > -60.f) r = -60.f;
        c->heading += s16((int)(c->speed / (r*6.28318f) * 65535.f));
    }
}

/* ---------------------------------------------------------------- 動く床(属性25)
 * 0x21CC0C (car_3EC): 0=属性25はただの地面 / 2=車輪ごとの印 0x21CC10 (car_3F0) が2の車輪だけに有る地面。印の無い車輪は通り抜ける。
 * 2-A は足場の上の車輪だけに印を付け(0x6303C)、2-C は4輪全部に付ける(0x63705)。どちらも毎フレーム書き、車の処理が使った後に消す(0x23E38) */
static int floorMode; static uint8_t floorOn[4];
#define FLOOR_THRU(i, a) ((a) == 25 && floorMode == 2 && floorOn[i] != 2)
static int floorAll(void) { return floorMode == 2 && floorOn[0] == 2 && floorOn[1] == 2 && floorOn[2] == 2 && floorOn[3] == 2; }

/* 0x43390 へ渡る接触: 場所と火花の数。車体の点が地面や建物の面に触れた所(0x207C0, 0x20BE6)と、壁・柱・他車(hit_ref.c)。loud = 音と振動も出る */
#define KNOCKS 8
static struct { Vec3 p; int n; } knock[KNOCKS]; static int nKnock, knockLoud;
static void knockAt(Vec3 p, int n) { if (nKnock < KNOCKS) { knock[nKnock].p = p; knock[nKnock++].n = n; } }

/* ---------------------------------------------------------------- 車体の衝突・サスペンション・位置 0x1FBF0 */
API void collideAndIntegrate(Car *c, const Tune *t, const World *wd) {
    Mtx prev = rotm(c->prevRot[0], c->prevRot[1], c->prevRot[2]), cur = rotm(c->rot[0], c->rot[1], c->rot[2]), next = cur;
    Vec3 p0[6], p1[6], move = {0,0,0}, nsum = {0,0,0}, gl; float up = 0, lift = 0, air = 0, best = 0, raise; int i, walls = 0, ceil = 0;
    c->hitMask = 0; nKnock = knockLoud = 0; gl = rot(&cur, V(0, -.11f, 0));                    /* 重力 0x1BDF74。使うのはyだけ */
    prev.t = c->prevPos; next.t = add(c->pos, c->vel);
    for (i = 0; i < 4; i++) { p0[i] = xform(&prev, t->corner[i]); p1[i] = xform(&next, t->corner[i]); }
    for (i = 0; i < 2; i++) {   /* 左右の側面中央。車体座標で1上げる 0xA8E00(0,1,0) */
        Vec3 u0 = rot(&prev, V(0, 1, 0)), u1 = rot(&next, V(0, 1, 0));
        p0[4+i] = add(mid(p0[i], p0[i+2]), u0); p1[4+i] = add(mid(p1[i], p1[i+2]), u1);
    }
    for (i = 0; i < 6; i++) {
        Vec3 d = sub(p1[i], p0[i]), d0 = d, p = p0[i], e; float dd; Sweep s = sweep(wd, &p, &d, 3.f);
        if (s.mask & 1u << 25 && FLOOR_THRU(i & 3, 25)) { p = add(p0[i], d0); d = d0; s.mask = 0; }     /* 0x206BA、側面(印は0と1) 0x20ACA */
        else if (s.t0 < 0 && !(s.mask & BADMASK)) { uint32_t m = s.mask; p = p0[i]; d = d0; s = sweep(wd, &p, &d, 0); s.mask |= m; }
        c->hitMask |= s.mask;                                           /* 音 0x43390 */
        if (s.mask & 0x3c57u && fabsf(c->speed) > .1f) knockAt(p, s.mask & 0x854u ? 4 : 7);     /* 属性 2,4,6,11 は4本、0,1,10,12,13 は7本 */
        if (s.mask & 1u << 22) { ceil = 1; up -= fabsf(c->vel.y) * (i < 4 ? .192f : .3f); }
        if (d0.y < 0 && d.y >= 0) up += fabsf(c->vel.y) * .0625f;
        e = unrot(&cur, sub(p1[i], p)); dd = dot(e, e);
        if (i < 4) c->w[i].err = e;
        if (dd >= best && dd < 324.f) {                                 /* 一番大きく直された点が車全体の移動量になる */
            move = sub(p, p0[i]); best = dd;
            if (s.mask & BADMASK) { walls++; nsum = add(nsum, e); }
        }
    }
    raise = ceil ? 4.f : 0;
    { Mtx m = cur; m.t = add(c->pos, move);
      for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i]; float k = i < 2 ? t->kF : t->kR;
        w->sus += w->susV;
        if (w->sus > t->susMax) { w->sus = t->susMax; w->susV *= -.05f; }
        else if (w->sus < t->susMin) { w->vforce += (t->susMin - w->sus) * k * .1f; w->sus = t->susMin; w->susV *= -.1f; }
        w->hub = xform(&m, V(t->wheel[i].x, raise + c->radius - .7f, t->wheel[i].z));
      } }
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i]; float h = raise + c->radius + w->sus, tt = 1.f; int a = cast(wd, w->hub, rot(&cur, V(0, -(h + .5f), 0)), 0, &tt);
        if (a == -1 || FLOOR_THRU(i, a)) { w->gap = 0; w->attr = -1; }     /* 0x211D4 */
        else if (BAD(a)) {
            /* 0x211C5-0x2122E: 属性2だけ sus を直し、4と6は最初の分岐で同じ処理へ合流する */
            w->gap = 0; w->sus += (h + .5f) * tt - h; w->attr = -1;
        } else { w->gap = (h + .5f) * tt - h; w->attr = a; }
    }
    for (i = 0; i < 4; i++) {
        Wheel *w = &c->w[i]; float k = i < 2 ? t->kF : t->kR, rest = i < 2 ? t->restF : t->restR, s;
        w->sus += w->gap;
        if (w->sus < t->susMin) {                                       /* 底突き */
            float o = t->susMin - w->sus;
            w->vforce -= k * w->gap * .5f; if (!ceil) lift += o;
            w->sus = t->susMin; up += .25f * o; w->err.y += o; w->susV = fabsf(w->susV) * .1f;
        }
        s = (w->sus - rest) * k; if (w->attr != -1) s += w->susLoad * .8f;
        w->susV -= s / k;
        w->susV *= (i < 2 ? t->dampF : t->dampR) * (w->susV < 0 ? 1.f : .85f);
        if (w->attr != -1) { w->vforce += k * w->susV * .9f; up += w->susV * .25f; }
        else { air -= .0275f; w->susV -= gl.y * 1.1f; w->vforce += gl.y * c->mass * ((t->id == 12) == (i >= 2) ? .295f : .25f); }
    }
    if (walls > 0) {
        float vv = c->speed > 7.f ? .89f : .99f; int a;
        move.x *= .7f; move.z *= .7f; move.y *= move.y > 0 ? .6f : .8f;
        c->speed *= vv - (float)walls * .0144f; c->speedRpm = toRpm(c, c->speed); setVelFromHeading(c);
        a = atanAng(nsum.x, nsum.z); if (c->speed < 0) a += 0x8000;
        c->rYaw = (int16_t)angDiffScaled(.008f, 0, a);
        if (c->vel.y > 0) c->vel.y *= .95f - (float)walls * .024f;
    }
    c->vel.y += rot(&cur, V(0, up, 0)).y;
    c->pos = add(c->pos, add(move, rot(&cur, V(0, up + lift, 0))));
    c->vel.y += air;
    {   const Wheel *w = c->w; float mp = ((w[1].vforce + w[0].vforce)*t->wheel[1].z + (w[3].vforce + w[2].vforce)*t->wheel[3].z) * c->invPitch;
        float mr = ((w[3].vforce + w[1].vforce)*t->wheel[1].x + (w[2].vforce + w[0].vforce)*t->wheel[0].x) * c->invRoll;
        c->rPitch = (int16_t)(int)((float)s16(c->rPitch - (int)(mp * 10430.23f)) * .87f);
        c->rRoll  = (int16_t)(int)((float)s16(c->rRoll - (int)(mr * -10430.23f)) * .87f); }
}
/* 0x21A00: 四隅のずれ → 次フレームの角度補正 */
API void cornerCorrection(Car *c, const Tune *t) {
    const Wheel *w = c->w; float L = t->corner[1].z - t->corner[3].z, W = t->corner[0].x - t->corner[1].x;
    c->corr[1] += atanAng(-((w[1].err.x + w[0].err.x)*.5f - (w[3].err.x + w[2].err.x)*.5f), L);
    c->corr[0] -= atanAng(-((w[0].err.y + w[1].err.y)*.5f - (w[3].err.y + w[2].err.y)*.5f), L);
    c->corr[2] -= atanAng(-((w[3].err.y + w[1].err.y)*.5f - (w[0].err.y + w[2].err.y)*.5f), W);
}

/* 0x21B10: フレーム先頭の補正(めり込み、腹つかえ、奈落、速度上限)。戻り値1=復帰地点へ戻すべき(0x3B400は未移植) */
API int recover(Car *c, Tune *t, const World *wd) {
    Mtx m = rotm(c->rot[0], c->rot[1], c->rot[2]); Vec3 upP[4], A, B; float push = 0, tt, ta = 0, tb = 0, y; int i, roofs = 0, deep = 0, none = 0, a, b, ret = 0;
    m.t = c->pos;
    for (i = 0; i < 4; i++) {
        Vec3 w = t->wheel[i], lo = xform(&m, V(w.x, c->radius - c->w[i].sus - .7f, w.z)); int roof;
        roof = cast(wd, xform(&m, V(w.x, 0, w.z)), V(0, 20.f, 0), 10.f, &tt) == 22; roofs += roof;
        upP[i] = xform(&m, V(w.x, 3.f, w.z));
        a = groundAt(wd, lo, 20.f, &y);
        if (a == -1) { none++; continue; }
        if (FLOOR_THRU(i, a)) continue;     /* 0x21DE3 */
        if (y > lo.y && !roof) {
            float s = y - lo.y; deep++;
            if (push < s) {
                s += 1.f;
                if (s >= 25.f && t->liftCount <= 20) t->liftCount++;
                else { push = s; c->rRoll = c->rYaw = c->rPitch = 0; t->liftCount = 0; }
            }
        }
    }
    if (deep > 0) {
        if (roofs >= 3) { push = 0; t->liftCount = 0; }
        else { c->rRoll = c->rYaw = c->rPitch = 0; c->vel.y *= .1f; c->speed *= .1f; }
    } else {
        A = mid(upP[0], upP[1]); B = mid(upP[2], upP[3]);
        a = cast(wd, A, sub(B, A), 0, &ta);
        if (a == 22) { c->rPitch = (int16_t)(c->rPitch - (int)(roofs > 0 ? (1.f - ta)*64.f + 64.f : (1.f - ta)*32.f + 32.f)); c->vel.y += (1.75f - ta)*.11f; }
        else {
            b = cast(wd, B, sub(A, B), 0, &tb);
            if (b == 22) { c->rPitch = (int16_t)(c->rPitch + (int)(roofs > 0 ? (1.f - tb)*64.f + 64.f : (1.f - tb)*32.f + 32.f)); c->vel.y += (1.75f - tb)*.11f; }
            else {      /* 前後の車輪の間に地面が出ている = 腹つかえ */
                int fa = a != -1 && (a != 25 || floorAll()), fb = b != -1 && (b != 25 || floorAll()); float s;
                if (fa || fb) {
                    if (fa && (!fb || !(ta < tb))) {
                        float r = fb ? tb : ta;     /* 0x2220D は tb、0x22269 は ta */
                        if (c->speed < 2.f) c->speed += .002f;
                        if (c->rPitch < 384) c->rPitch = (int16_t)(c->rPitch + (int)((1.f - r)*16.f + 32.f));
                        s = 1.f - r;
                    } else {
                        float r = fa ? ta : tb;
                        if (c->speed > -2.f) c->speed -= .005f;
                        if (c->rPitch > -384) c->rPitch = (int16_t)(c->rPitch - (int)((1.f - r)*16.f + 32.f));
                        s = 1.f - r;
                    }
                    c->vel.y += (s + 1.f)*.7f*.11f; setVelFromHeading(c); c->prevVel = c->vel; c->speedRpm = toRpm(c, c->speed);
                }
            }
        }
        t->liftCount = 0;
    }
    if (push > 0) { t->liftCount = 0; c->pos.y += push; c->prevPos.y = c->pos.y; }
    if (none > 3) ret = 1;      /* 4輪とも下に地面が無い: 0x3B400の地点+30へ戻し、速度0 */
    if (fabsf(c->vel.y) > 15.5f) { c->vel.y = c->vel.y > 18.f ? 18.f : c->vel.y < -18.f ? -18.f : c->vel.y*.98f; c->prevVel.y = c->vel.y; }
    if (fabsf(c->speed) > 14.5f) {
        c->speed = c->speed > 18.f ? 18.f : c->speed < -18.f ? -18.f : c->speed*.9f;
        setVelFromHeading(c); c->prevVel = c->vel; c->speedRpm = toRpm(c, c->speed);
    }
    return ret;
}

/* ---------------------------------------------------------------- 1フレーム 0x23850 */
static void flipHeading(Car *c) {   /* 車体と進行方向が90度を超えて離れたら、逆向きの負速度として扱う */
    unsigned d = (unsigned)(c->heading - c->rot[1]) & 0xffff;
    if (d > 0x4000 && d < 0xc000) { c->heading = (c->heading - 0x8000) & 0xffff; c->speed = -c->speed; c->speedRpm = -c->speedRpm; }
}
API int carFrame(Car *c, Tune *t, const World *w, const Pad *p) {
    int respawn = recover(c, t, w);
    padApply(c, p);
    if (c->state == 0 || c->state == 3) c->engaged = 0; else if (c->state == 1) { c->engaged = 1; c->state = 2; }
    tricks(c, t, p);
    if (c->state == 0) c->accel *= .01f;
    /* 0x22A10: 他車・物との衝突結果(hitFlags, colPos, disp)の反映。未移植 */
    flipHeading(c); slip(c); flipHeading(c);
    engine(c, t, p); wheelForces(c, t); orientation(c);
    if (fabsf(c->speed) <= .25f) angApproach(.27f, c->rot[1], &c->heading, 0x1800);
    if (c->state != 0 && c->state != 3) setVelFromHeading(c);
    else { c->speed = c->vel.x = c->vel.z = c->speedRpm = c->axleR = c->axleF = 0; c->hop = 0; }
    collideAndIntegrate(c, t, w); cornerCorrection(c, t);
    c->colPos = c->pos;             /* この後に動く床の移動量(car_3EC)が入る */
    c->disp = sub(c->pos, c->prevPos);
    c->prevPos = c->pos; memcpy(c->prevRot, c->rot, sizeof c->rot);
    return respawn;
}

/* ---------------------------------------------------------------- 初期化 0x22FA0 / 0x1F330 / 0x1EA40 */
typedef struct { float mass, radius, height, front, rear, length, dampF, dampR, kF, kR, susMax, susInit, splitF, splitR; } Spec;
static const Spec spec[4] = {   /* 車0-11 / 12 / 13 / 14 */
    {193.8775f, 2.87f, 15, 15.5f, 17.5f, 45, .064f, .064f, 37, 37, 4.8f, 3, .115f, .385f},
    {173.4694f, 3.6f, 7, 13, 13, 50, .04f, .05f, 27, 26, 2.5f, 2, .09f, .41f},
    {142.8571f, 2.58f, 15, 14, 9, 23, .085f, .075f, 24, 25, 2.8f, 2.3f, .24f, .26f},
    {244.898f, 3.6f, 20, 16, 14, 50, .06f, .07f, 25, 26, 3.2f, 2, .18f, .32f}};
static const float wheelTab[15][5] = {  /* 前x, 半径位置y, 前z, 後x, 後z (0x1BE64C) */
    {7.7f,2.5f,16,7.7f,-16},{7.4f,2.8f,14,7.4f,-14},{7.2f,3,15,7.8f,-15},{7.5f,2.5f,16,7.5f,-16},{6.66f,2.96f,15.82f,6.66f,-15.76f},{7.2f,2.96f,15.68f,7.2f,-15.6f},
    {6.94f,2.96f,15.82f,6.94f,-15.18f},{6.8f,3.28f,16.5f,6.8f,-16.6f},{6.9f,2.84f,15.5f,6.5f,-15.5f},{6.9f,2.84f,15.25f,6.5f,-15.25f},{6.6f,2.84f,14.6f,6.9f,-14.6f},{6.8f,2.84f,14.5f,7.1f,-14.5f},
    {7.5f,3.6f,13.6f,8.5f,-11},{10.3f,2.58f,5.1f,10.3f,-5.1f},{8.25f,3.6f,12.5f,8.5f,-12.1f}};
static const float cornerTab[15][5] = { /* 前x, y, 前z, 後x, 後z (0x1BE688) */
    {8.2f,4,16.5f,8.2f,-20.5f},{7.9f,4,15,7.9f,-18},{7.7f,4,16,8.3f,-19.5f},{8,4,17,8,-20.5f},{7.4f,4,16,7,-20},{7.4f,4,16.25f,7,-19.75f},
    {6.9f,4,15,6.9f,-17},{7.1f,4,15,7.1f,-17.5f},{7.4f,4,16,7,-20},{7.4f,4,16.25f,7,-19.75f},{6.9f,4,15,6.9f,-17},{7.1f,4,15,7.1f,-17.5f},
    {7.8f,4,18.5f,8.8f,-17.5f},{10.6f,3.2f,9,10.6f,-9},{8.5f,6.2f,14,8.8f,-17}};
API void carInit(Car *c, Tune *t, int id) { /* 位置・向きは呼ぶ側が設定する(元は 0x1FB00) */
    const Spec *s = &spec[id < 12 ? 0 : id - 11]; int i;
    memset(c, 0, sizeof *c); memset(t, 0, sizeof *t); t->id = id;
    c->mass = s->mass; c->radius = s->radius; c->height = s->height; c->cgFront = s->front; c->cgRear = s->rear; c->length = s->length; c->width = 25.f;
    c->invYaw   = 1.f / ((c->length*c->length + c->width*c->width) * c->mass / 12.f);
    c->invPitch = 1.f / ((c->height*c->height + c->length*c->length) * c->mass / 12.f);
    c->invRoll  = 1.f / ((c->height*c->height + c->width*c->width) * c->mass / 12.f);
    t->susMax = s->susMax; t->restF = t->restR = s->susInit; t->kF = s->kF; t->kR = s->kR; t->dampF = s->dampF; t->dampR = s->dampR;
    c->gear = 1; c->grounded = 1; c->muF = c->muR = c->muAvg = 1.f;
    for (i = 0; i < 4; i++) {
        const float *a = wheelTab[id], *b = cornerTab[id]; int r = i >= 2 ? 3 : 0, z = i >= 2 ? 4 : 2; float sg = i & 1 ? -1.f : 1.f;
        t->wheel[i] = V(sg*a[r], a[1], a[z]); t->corner[i] = V(sg*b[r], b[1], b[z]);
        c->w[i].split = i < 2 ? s->splitF : s->splitR; c->w[i].sus = s->susInit; c->w[i].attr = 1; c->w[i].susLoad = c->w[i].load = c->mass * .25f;
    }
}
API int carSize(void) { return (int)sizeof(Car); }
