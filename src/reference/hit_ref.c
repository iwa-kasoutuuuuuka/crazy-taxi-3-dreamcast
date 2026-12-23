/* Crazy Taxi 3 (Xbox default.xbe) 車どうし・物・IKENAI_SP の壁との衝突、その結果の反映、復帰地点検索の参照実装。
 * physics_ref.c をそのまま取り込み、型と数学を共用する。番地は元コード。定数はすべて元コードの値。
 * 検証: tools/hit_check.py。説明: docs/HIT.md
 *
 * 1フレームの順番(0x245F0): 車の更新 0x23850(冒頭で hitApply 0x22A10) → 他車の更新 → hitFrame 0x272A0 → カメラ
 * 省いたもの: 音と火花 0x84D30, 0x43390。
 */
#include "physics_ref.c"

/* 物体の向き。自車では車両の +34 から始まる欄そのもの */
typedef struct {
    Vec3 fwd, up;       /* 00 0C 単位ベクトル */
    Vec3 angVel;        /* 18 rad/frame。自車の yawRate は .y */
    int32_t near50;     /* 24 自車から50以内 */
    float closing;      /* 28 自車が近づく速さ */
    float lateral;      /* 2C 自車の進行方向と当たった面の向きの内積 */
} Orient;

/* 物体。元は 0x34 バイトで、自車では車両の先頭 */
typedef struct {
    Vec3 pos, disp;     /* 00 0C 位置と今フレームの移動量 */
    float dist;         /* 18 自車までの距離 */
    float push;         /* 1C 自車から受けた衝撃 */
    uint32_t hit;       /* 20 ビットN=種類Nの物体に当たった、30=柱、31=壁 */
    uint32_t near;      /* 24 ビットN=種類Nの物体が近い */
    uint32_t group;     /* 28 共通のビットを持つ同士は当てない。当たると0になる */
    Orient *o;          /* 2C 種類24以上では使わない */
    int32_t type;       /* 登録時の種類(元は 0x21CDD0 のリストが持つ) */
} HitObj;

/* 種類の表 0x1BFAB0。0..23=箱、24..28=点(半径つき)、29=自車までの距離だけ */
typedef struct {
    float near;         /* 00 */
    float radius;       /* 04 箱では hitInit が後ろの角から計算 */
    float wallH;        /* 08 壁の下端との比較に使う高さ */
    float mass;         /* 0C 重量 */
    float rest;         /* 10 反発 */
    float invMass;      /* 14 */
    float ang;          /* 18 回転への配分 */
    uint32_t mask;      /* 1C 下位16ビットが共通なら当てる。上位16ビットが共通なら当てない */
} HitType;
static HitType hitType[29] = {
#define T(n, r, m, k) {n, r, r, m, .8f, 1.f, .3333333f, k}
    {50.f, 0, 0, 2500.f, 1.f, 1.f, .7f, 3}, T(80,0,1500,3), T(80,0,1600,3), T(80,0,1600,3), T(80,0,1600,3), T(90,0,2800,3), T(85,0,2300,3), T(90,0,4000,3),
    T(90,0,4000,3), T(90,0,6000,3), T(95,0,2500,3), T(100,0,8000,2), T(80,0,8000,1), T(80,0,8000,1), T(120,0,8000,3), T(120,0,8000,3), T(110,0,8000,3),
    T(100,0,8000,3), T(160,0,8000,0x10003), T(160,0,8000,0x10003), T(120,0,8000,3), T(120,0,8000,3), T(120,0,8000,3), T(180,0,9000,3),
    T(0,.4f,60,3), T(0,6,30,3), T(0,12,60,3), T(0,9,1000,3), T(0,4,30,3)
#undef T
};
/* 箱の寸法 {半幅, 高さ, 前, 後}。種類別 0x1BFE50、自車の車種別 0x1BFFD0 */
static const float boxDim[24][4] = {
    {10,11,23.5f,-30},{7.5f,14,20,-19.5f},{8.5f,14.5f,23,-24},{9.5f,14.5f,26,-26},{8.5f,17,23,-24},{8.5f,15.5f,21.5f,-24},{9.5f,18,23,-25},{10,23,20,-28},
    {11,27,27,-30},{12,28,34.5f,-40},{9.5f,14.5f,41,-41},{15,43,43.5f,-45},{16,45,111,-24},{17,41,111,-24},{14.5f,33.4f,55,-71},{14.7f,45.5f,71,-68},
    {15,39.4f,40,-55},{13,35,42,-42},{12.5f,35,79.5f,-79.5f},{15,35,79.5f,-79.5f},{14.5f,33.4f,30,-30},{14.5f,33.4f,40,-45},{14.5f,33.4f,50,-60},{42.65f,104.93f,142.62f,-113.26f}};
static const float carDim[15][4] = {
    {10,11,25.5f,-30.5f},{10,11,23.5f,-22.5f},{10,12,23.5f,-26.5f},{10,11,26,-30},{10,11,23.5f,-30},{9.5f,10.5f,23.5f,-29.5f},{9.3f,10.5f,22.5f,-27.4f},{9.5f,11.7f,22.6f,-28},
    {9.78f,11.32f,23.9f,-28.65f},{10.05f,10.45f,24.86f,-29.25f},{10.36f,10.42f,23.5f,-28.53f},{9.72f,12.5f,23.36f,-28.4f},{12.8f,13.81f,18.33f,-21.03f},{14.5f,17,15.41f,-23.5f},{13.8f,13.81f,23.33f,-26.5f}};

typedef struct {        /* 0x21ECA0 + 0x78*種類 */
    Vec3 corner[8];     /* 中心からの位置。横と縦は寸法より2小さい */
    Vec3 center, half;
    Vec3 side[4];       /* 0x21FAC0 上下の角の中間(0=前+X 1=前-X 2=後-X 3=後+X) */
    Vec3 front, rear; float capR;   /* 0x21F818 柱用のカプセル */
} Box;
static Box hitBox[24];
#define FMAX 3.402823466e38f
static uint32_t bit(int n) { return (uint32_t)1 << n; }

/* 0x25570 と、0x28290 の後半 */
static void boxInit(int type, const float *d) {
    static const signed char sg[8][3] = {{1,0,1},{-1,0,1},{-1,0,-1},{1,0,-1},{1,1,1},{-1,1,1},{-1,1,-1},{1,1,-1}};  /* 0x131B30 */
    Box *b = &hitBox[type]; HitType *t = &hitType[type]; float len = (d[2] - d[3]) * .5f; int i;
    b->center = V(0, type ? 0 : -3.f, (d[2] + d[3]) * .5f); b->half = V(d[0], d[1], len); t->radius = 0;
    for (i = 0; i < 8; i++) {
        Vec3 c; float r; b->corner[i] = V(sg[i][0] * (d[0] - 2.f), sg[i][1] * d[1], sg[i][2] * (len - 2.f));
        c = add(b->corner[i], b->center); r = dot(c, c); if (t->radius < r) t->radius = sqrtf(r);     /* 半径と「距離の2乗」を比べているので、実際は最後の角(後ろ+X上)の距離になる(元コードどおり) */
    }
    t->wallH = type >= 9 && type <= 16 ? d[1] + 5.f : t->radius;
    t->invMass = 1.f / t->mass;
    for (i = 0; i < 4; i++) b->side[i] = add(mid(b->corner[i], b->corner[i+4]), b->center);
    b->front = mid(b->side[0], b->side[1]); b->front.z -= d[0]; b->rear = mid(b->side[2], b->side[3]); b->rear.z += d[0]; b->capR = d[0];
}
/* 0x27190: carId は車種 0..14 */
API void hitInit(int carId) { int i; for (i = 1; i < 24; i++) boxInit(i, boxDim[i]); boxInit(0, carDim[carId]); }

/* 0x71C80: 行 = up×fwd, up, fwd */
static Mtx hitMtx(const HitObj *h) {
    Vec3 f = h->o->fwd, u = h->o->up, s = V(u.y*f.z - u.z*f.y, u.z*f.x - u.x*f.z, u.x*f.y - u.y*f.x);
    Mtx m = {{{s.x, s.y, s.z}, {u.x, u.y, u.z}, {f.x, f.y, f.z}}, {0, 0, 0}}; m.t = h->pos; return m;
}
static Vec3 cross(Vec3 a, Vec3 b) { return V(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x); }
static Vec3 unit(Vec3 v) { return mul(v, 1.f / sqrtf(dot(v, v))); }

/* 0x26160: 前方約20度以内(cos>0.939)に居る相手だけ近接とする */
static void nearAhead(HitObj *a, const HitObj *b, int typeB) { if (dot(unit(sub(b->pos, a->pos)), a->o->fwd) > .939f) a->near |= bit(typeB); }

typedef struct { Vec3 p, n; float depth; } Contact;
/* 0x25AC0: B の角のうち A の箱に入ったものを平均し、A のどの面から入ったかを決める。0=離れている 1=外接箱だけ重なる 2=角が入った */
static int boxInBox(const HitObj *A, const Box *ba, const HitObj *B, const Box *bb, Contact *c) {
    Mtx ma = hitMtx(A), mb = hitMtx(B); Vec3 p[8], lo = V(FMAX, FMAX, FMAX), hi = V(-FMAX, -FMAX, -FMAX), avg = V(0, 0, 0), q, d, n = V(0, 0, 0); int i, cnt = 0; float t = -3.402823466e38f, s;
    ma.t = xform(&ma, ba->center); mb.t = xform(&mb, bb->center);
    for (i = 0; i < 8; i++) {
        p[i] = unrot(&ma, sub(xform(&mb, bb->corner[i]), ma.t));
        /* 最大を更新した角は最小の候補にしない(元コードどおり)。このため重なっていても 0 になることがある */
        if (hi.x < p[i].x) hi.x = p[i].x; else if (lo.x > p[i].x) lo.x = p[i].x;
        if (hi.y < p[i].y) hi.y = p[i].y; else if (lo.y > p[i].y) lo.y = p[i].y;
        if (hi.z < p[i].z) hi.z = p[i].z; else if (lo.z > p[i].z) lo.z = p[i].z;
    }
    if (lo.x > ba->half.x || hi.x < -ba->half.x || lo.y > ba->half.y || hi.y < -ba->half.y || lo.z > ba->half.z || hi.z < -ba->half.z) return 0;
    for (i = 0; i < 8; i++) if (fabsf(p[i].x) <= ba->half.x && fabsf(p[i].y) <= ba->half.y && fabsf(p[i].z) <= ba->half.z) { avg = add(avg, p[i]); cnt++; }
    if (!cnt) return 1;
    avg = mul(avg, 1.f / (float)cnt); q = unrot(&ma, sub(mb.t, ma.t)); d = sub(avg, q);     /* q = B の中心。q から avg への線が最後に横切る面 */
    if (d.x != 0) { s = ((d.x > 0 ? -ba->half.x : ba->half.x) - q.x) / d.x; if (s > t) { t = s; n = V(d.x > 0 ? -1.f : 1.f, 0, 0); } }
    if (d.z != 0) { s = ((d.z > 0 ? -ba->half.z : ba->half.z) - q.z) / d.z; if (s > t) { t = s; n = V(0, 0, d.z > 0 ? -1.f : 1.f); } }
    if (d.y != 0) { s = ((d.y > 0 ? -ba->half.y : ba->half.y) - q.y) / d.y; if (s > t) { t = s; n = V(0, d.y > 0 ? -1.f : 1.f, 0); } }
    c->depth = (1.f - t) * dot(n, d); c->n = rot(&ma, n); c->p = xform(&ma, avg); return 2;
}
/* 撃力 imp を接触点 ra に受けた物体の、回転へ回る割合。回した分だけ並進を減らす */
static float spinPart(int type, Vec3 n, Vec3 ra) { float s = dot(n, ra); return hitType[type].ang / hitType[type].radius * sqrtf(fabsf(dot(ra, ra) - s * s)); }

typedef struct { float dist, touch, nearA, nearB, ratio; } Pair;   /* 21F7E4 21EC9C 21CDC4 21EC18 21F7E0(相手の重さの割合) */

/* 火花の場所: 接触点 rel(物体の位置から)を車体の座標で高さ5にした点 */
static void knockBody(const HitObj *h, Vec3 rel, int n) { Mtx m = hitMtx(h); Vec3 q = unrot(&m, rel); q.y = 5.f; knockAt(xform(&m, q), n); }
/* 0x26430: 箱と箱 */
/* 別の関数のままにする。SH-4 用は -ffast-math なので、呼ぶ側へ埋め込まれると足し算の順が変わり、結果が最後の1ビットずれる */
#define APART __attribute__((noinline))
static APART void boxBox(HitObj *a, HitObj *b, const Pair *p) {
    int ta = a->type, tb = b->type, r1, r2; Contact c1, c2;
    if (ta == 0) {
        b->o->near50 = p->dist < hitType[0].near;
        if (b->o->near50) { float l = sqrtf(dot(a->disp, a->disp)); b->o->closing = l > 0 ? l - dot(mul(a->disp, 1.f / l), b->disp) : 0; }   /* 元は disp.x==0 で0除算になる */
    }
    if (p->dist < p->touch && (r1 = boxInBox(a, &hitBox[ta], b, &hitBox[tb], &c1)) != 0 && (r2 = boxInBox(b, &hitBox[tb], a, &hitBox[ta], &c2)) != 0) {
        Vec3 N = V(0, 0, 0), sep = N, P = N, ra, rb; float rel;
        if (r1 == 2) { N = c1.n; sep = mul(c1.n, c1.depth); P = c1.p; }
        if (r2 == 2) { N = sub(N, c2.n); sep = sub(sep, mul(c2.n, c2.depth)); P = add(P, c2.p); }
        if (r1 == 2 && r2 == 2) { sep = mul(sep, .5f); P = mul(P, .5f); N = unit(N); }
        ra = sub(P, a->pos); rb = sub(P, b->pos);
        rel = dot(N, a->disp) - dot(N, b->disp);
        if (rel > 0) {
            float J = rel * (hitType[ta].rest + hitType[tb].rest), k; Vec3 imp = mul(N, J * p->ratio);
            if (ta == 0) {
                float l = dot(unit(a->disp), N); int n = (int)fabsf(p->ratio * J * 2.f); b->push = p->ratio * J; b->o->lateral = l;
                if (l < .1f) n += (int)fabsf(l * 20.f) + 2;
                if (n > 0) knockBody(a, ra, n * 4);              /* 0x268B9..0x269A7: 火花。強い当たりと、横をこすった時 */
            }
            k = spinPart(ta, N, ra); a->disp = sub(a->disp, mul(imp, 1.f - k)); a->o->angVel = sub(a->o->angVel, mul(cross(ra, imp), hitType[ta].invMass * k));
            imp = mul(N, J * (1.f - p->ratio));
            k = spinPart(tb, N, rb); b->disp = add(b->disp, mul(imp, 1.f - k)); b->o->angVel = add(b->o->angVel, mul(cross(rb, imp), hitType[tb].invMass * k));
        }
        a->pos = add(a->pos, mul(sep, p->ratio)); b->pos = sub(b->pos, mul(sep, 1.f - p->ratio));
        a->hit |= bit(tb); b->hit |= bit(ta); a->group = b->group = 0; return;
    }
    if (p->dist < p->nearA) nearAhead(a, b, tb);
    if (p->dist < p->nearB) nearAhead(b, a, ta);
}
/* 0x26D90: 箱 a と点 b。点だけを動かして箱の外へ出す */
static APART void boxPoint(HitObj *a, HitObj *b, const Pair *p) {
    int ta = a->type, tb = b->type;
    if (p->dist < p->touch) {
        const Box *x = &hitBox[ta]; float r = hitType[tb].radius, best, v, lim = 2.f * r; Mtx m = hitMtx(a); Vec3 e = add(x->half, V(r, r, r)), q, n; int got = 0;
        m.t = xform(&m, x->center); q = unrot(&m, sub(b->pos, m.t));
        if (fabsf(q.x) < e.x && q.y > 0 && q.y < e.y && fabsf(q.z) < e.z) {
            float rel;
            best = e.x; n = V(0, 1.f, 0);
            v = e.x - fabsf(q.x); if (v < lim) { best = v; n = V(q.x > 0 ? 1.f : -1.f, 0, 0); got = 1; }
            /* 前後の面: 前は「直径より浅い」、後は「これまでの最小より浅い」という別々の条件(元コードどおり) */
            v = e.z - fabsf(q.z);
            if (q.z > 0 ? v < lim : v < best) { best = v; n = V(0, 0, q.z > 0 ? 1.f : -1.f); }
            else if (!got) best = e.y - q.y;
            n = rot(&m, n); b->pos = add(b->pos, mul(n, best));
            rel = dot(n, a->disp) - dot(n, b->disp);
            if (rel > 0) { rel *= hitType[ta].rest + hitType[tb].rest; a->disp = sub(a->disp, mul(n, p->ratio * rel)); b->disp = add(b->disp, mul(n, (1.f - p->ratio) * rel)); }
            if (ta == 0) b->push = p->ratio * rel;
            a->hit |= bit(tb); b->hit |= bit(ta); a->group = b->group = 0; return;
        }
    }
    if (p->dist < p->nearA) nearAhead(a, b, tb);
    if (p->dist < p->nearB) b->near |= bit(ta);
}
/* 0x261E0: 点と点 */
static APART void pointPoint(HitObj *a, HitObj *b, const Pair *p) {
    int ta = a->type, tb = b->type; Vec3 n; float pen, rel;
    if (p->dist == 0) { a->pos.x += hitType[ta].radius; b->pos.x -= hitType[tb].radius; return; }
    if (p->dist < p->touch) {
        n = unit(sub(b->pos, a->pos)); pen = p->touch - p->dist;
        a->pos = sub(a->pos, mul(n, p->ratio * pen)); b->pos = add(b->pos, mul(n, pen - p->ratio * pen));
        rel = dot(n, a->disp) - dot(n, b->disp);
        if (rel > 0) { rel *= hitType[ta].rest + hitType[tb].rest; a->disp = sub(a->disp, mul(n, p->ratio * rel)); b->disp = add(b->disp, mul(n, (1.f - p->ratio) * rel)); }
        a->hit |= bit(tb); b->hit |= bit(ta); a->group = b->group = 0; return;
    }
    if (p->dist < p->nearA) a->near |= bit(tb);
    if (p->dist < p->nearB) b->near |= bit(ta);
}

/* ---------------------------------------------------------------- IKENAI_SP の壁と柱 */
/* 格子の定数 AC 0x1322E8, LV 0x132328, SA 0x132368 */
typedef struct { int32_t minx, minz, nx, count; float size; const uint8_t *file; } Ikenai;
typedef struct { float nx, nz, x, z, d, top, bottom, len; } IkWall;     /* 内側 = n·p+d が正。top のビット0は「裏から抜けられる」印 */
typedef struct { float pad[2], x, z, r, top, bottom; } IkPole;
static int32_t rd32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static int rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

/* 0x27FE0: 壁か柱から受ける撃力。前後成分はそのまま、横成分の一部が回転になる。c は物体の位置からの接触点 */
static void wallImpulse(HitObj *h, float cx, float cz, float nx, float nz) {
    const HitType *t = &hitType[h->type]; float vn = h->disp.x*nx + h->disp.z*nz, ix, iz, fx = h->o->fwd.x, fz = h->o->fwd.z, l, s, px, pz, qx, qz, k;
    if (!(vn < 0)) return;
    vn *= -1.f - t->rest * .2f; ix = nx * vn; iz = nz * vn; l = sqrtf(fx*fx + fz*fz);
    if (l > 0) { fx /= l; fz /= l; s = fx*ix + fz*iz; px = fx*s; pz = fz*s; qx = ix - px; qz = iz - pz; }
    else { px = ix; pz = iz; qx = qz = 0; fx = nx; fz = nz; }
    s = fx*cx + fz*cz; k = t->ang / t->radius * sqrtf(fabsf(cx*cx + cz*cz - s*s));
    h->o->angVel.y += (qx*cz - qz*cx) * t->invMass * k;
    h->disp.x += qx * (1.f - k) + px; h->disp.z += qz * (1.f - k) + pz;
}
/* 0x27E00: 柱と、箱を前後に貫くカプセル */
static int capsulePole(Vec3 F, Vec3 R, float capR, const IkPole *w, float *nx, float *nz, float *depth) {
    float ux = R.x - F.x, uz = R.z - F.z, len = sqrtf(ux*ux + uz*uz), pr, x, z, l;
    ux /= len; uz /= len; pr = (w->z - F.z) * uz + (w->x - F.x) * ux;
    if (pr <= 0 || pr >= len) {
        if (pr <= 0) R = F;
        x = R.x - w->x; z = R.z - w->z; l = sqrtf(x*x + z*z); *depth = capR + w->r - l; if (!(*depth > 0)) return 0;
        *nx = x / l; *nz = z / l; return 1;
    }
    l = ux * (w->z - F.z) - uz * (w->x - F.x);
    if (l < 0) { *depth = l + w->r + capR; *nx = -uz; *nz = ux; } else { *depth = w->r + capR - l; *nx = uz; *nz = -ux; }
    return *depth > 0;
}
/* 0x28CC5, 0x2941E: 自車だけ。下端の値のビット0が1の壁と柱だけ、火花と音と振動が出る。他は黙って止める */
static void wallKnock(const HitObj *h, float bottom, float cx, float cz) {
    uint32_t raw; memcpy(&raw, &bottom, 4);
    if (h->type == 0 && raw & 1) { knockLoud = 1; knockBody(h, V(cx, 0, cz), 7); }
}
/* 0x28760: 戻り値 0x80000000=壁 0x40000000=柱 */
API uint32_t hitWalls(const Ikenai *k, HitObj *h) {
    const HitType *t = &hitType[h->type]; const Box *bx = &hitBox[h->type]; float inv = 1.f / k->size, r = t->radius; uint32_t ret = 0;
    int idx = ((int)floorf(h->pos.z * inv) - k->minz) * k->nx - k->minx + (int)floorf(h->pos.x * inv), i, j, off, nw, np, n = 0, solid = 0, skip = 0, bc = 0;
    const uint8_t *c; const IkWall *list[16], *bw = 0; Mtx m; Vec3 p[4]; float best = 3.402823466e38f, d;
    if (idx < 0 || idx >= k->count || (off = rd32(k->file + rd32(k->file) + 4*idx)) == -1) return 0;
    c = k->file + off; nw = rd16(c); np = rd16(c + 2); c += 4;
    for (i = 0; i < nw && n < 16; i++) {                                                    /* 0x27BF0 */
        const IkWall *w = (const IkWall *)(const void *)(k->file + rd32(c + 4*i)); float along; uint32_t raw;
        if (w->top < h->pos.y || w->bottom - t->wallH > h->pos.y) continue;
        d = w->nx * h->pos.x + w->nz * h->pos.z + w->d; if (!(d < r && d > -r)) continue;
        along = (w->x - h->pos.x) * w->nz - (w->z - h->pos.z) * w->nx;
        if (along < 0) { float x = h->pos.x - w->x, z = h->pos.z - w->z; if (!(along > -r && sqrtf(x*x + z*z) < r)) continue; }
        else if (!(along < w->len)) continue;
        memcpy(&raw, &w->top, 4);
        if (d < 0 && raw & 1 && skip++ == 0) continue;      /* 最初の1枚は通す */
        if (d >= 0) { if (!solid) { solid = 1; n = 0; } } else if (solid) continue;         /* 内側に居る壁が見つかったら、それだけを残す */
        list[n++] = w;
    }
    m = hitMtx(h);
    for (i = 0; i < np; i++) {                                                              /* 0x27D30 */
        const IkPole *w = (const IkPole *)(const void *)(k->file + rd32(c + 4*(nw + i))); float x, z, nx, nz, dep;
        if (w->top < h->pos.y || w->bottom - r > h->pos.y) continue;
        x = h->pos.x - w->x; z = h->pos.z - w->z; if (!(r + w->r > sqrtf(x*x + z*z))) continue;
        if (!capsulePole(xform(&m, bx->front), xform(&m, bx->rear), bx->capR, w, &nx, &nz, &dep)) continue;
        h->pos.x += nx * dep; h->pos.z += nz * dep;
        wallImpulse(h, w->x - h->pos.x + nx * w->r, w->z - h->pos.z + nz * w->r, nx, nz);
        wallKnock(h, w->bottom, w->x - h->pos.x + nx * w->r, w->z - h->pos.z + nz * w->r);
        ret = 0x40000000u; break;
    }
    if (!n) return ret;
    m = hitMtx(h);
    for (j = 0; j < 4; j++) p[j] = xform(&m, bx->side[j]);
    for (j = 0; j < 4; j++) for (i = 0; i < n; i++) {
        const IkWall *w = list[i]; float along;
        if (w->top < p[j].y || w->bottom - r > p[j].y) continue;
        along = (w->x - p[j].x) * w->nz - (w->z - p[j].z) * w->nx; if (!(along > 0 && along < w->len)) continue;
        d = w->nx * p[j].x + w->nz * p[j].z + w->d; if (d < best && d < 0) { best = d; bw = w; bc = j; }
    }
    if (!bw) return ret;
    h->pos.x -= bw->nx * best; h->pos.z -= bw->nz * best;
    wallImpulse(h, p[bc].x - h->pos.x, p[bc].z - h->pos.z, bw->nx, bw->nz);
    wallKnock(h, bw->bottom, p[bc].x - h->pos.x, p[bc].z - h->pos.z);
    if (skip == 2) { h->disp.x *= .6f; h->disp.z *= .6f; h->disp.y += .5f; h->pos.y += 1.f; }   /* 印つきの壁2枚に裏から挟まれた時だけ */
    return ret | 0x80000000u;
}

#ifdef REF_TEST
API int knockGet(Vec3 *p, int *n) { int i, k = nKnock; for (i = 0; i < k; i++) { p[i] = knock[i].p; n[i] = knock[i].n; } nKnock = 0; return k; }      /* tools/hit_check.py */
#endif
/* 0x272A0: 全物体の衝突。obj は登録順。最初の種類0が自車 */
static float distOf(const HitObj *a, const HitObj *b) { Vec3 d = sub(a->pos, b->pos); return sqrtf(dot(d, d)); }
static void hitPair(HitObj *a, HitObj *b, float ratio, int player) {
    const HitType *A = &hitType[a->type], *B = &hitType[b->type]; Pair p; float range; uint32_t k = A->mask & B->mask;
    if (k & 0xffff0000u || !(k & 0xffff)) return;       /* 種類29以上は呼び出し側で除く */
    p.dist = distOf(a, b); p.touch = A->radius + B->radius; p.nearA = A->near + B->radius; p.nearB = A->radius + B->near; p.ratio = ratio;
    if (player) b->dist = p.dist; else if (a->group & b->group) return;
    range = p.nearA > p.nearB ? p.nearA : p.nearB; if (p.touch > range) range = p.touch;
    if (!(p.dist < range)) return;
    if (a->type >= 24) pointPoint(a, b, &p); else if (b->type >= 24) boxPoint(a, b, &p); else boxBox(a, b, &p);
}
/* 元コードは種類の組ごとに全物体を見る。物が200個近くなると遅いので、先に種類別(登録順)に並べ、届くかもしれない組だけを拾い、元と同じ順番に並べて判定する。
 * 拾い方: 物ごとに「届く距離」の幅で x と z を32のますに分け、ますごとに居る物の印を作る。両方のますを共有しない組は、平方根まで行っても必ず届かない。
 * 共通の group を持つ組(止まっている車どうし、止まっている物どうし)も拾わない。
 * 判定の途中で物が動く(押し戻し)か、group が 0 になったら、その続きから拾い直す。だから判定の順番と結果は元と同じ(tools/hit_order_check.py)。 */
#define HIT_MAX 512
#define HIT_PAIRS 1024
#define HIT_CELL 128.f
enum { HIT_WORDS = HIT_MAX / 32 };
static uint32_t hitGrid[64 * HIT_WORDS];                            /* x の32ます、z の32ます。ますは32個(4096)で一周する */
static struct { float x, z; uint32_t group; float reach; int32_t x0, xn, z0, zn; } hitAt[HIT_MAX];       /* 拾った時の値。reach = 届く距離 */
static uint32_t hitPairs[HIT_PAIRS];
#define HIT_PAD 4.f                                                 /* 拾い直さずに動いてよい距離 */
/* 一番下の1の位置(x は0でない)。SH-4 には命令が無いので浮動小数点数の指数から読む */
static inline int hitBit(uint32_t x) { union { float f; uint32_t u; } k = { (float)(int32_t)(x & -x) }; return (int)(k.u >> 23 & 255) - 127; }
/* it[from..n-1] の組を拾って番号順に並べる。番号の順 = 元の順: 違う種類の組(種類、種類、登録、登録)の後に同じ種類の組。戻り値 -1 = 多すぎる */
#define HIT_KEY(ta, tb, i, j) ((uint32_t)((ta) == (tb)) << 28 | (uint32_t)(ta) << 23 | (uint32_t)(tb) << 18 | (uint32_t)(i) << 9 | (uint32_t)(j))
static int hitFind(HitObj **obj, const int16_t *it, int from, int n) {
    int W = (n - from + 31) >> 5, sh = W <= 4 ? 2 : W <= 8 ? 3 : 4, i, k, w, got = 0; uint32_t rest[HIT_WORDS], still[HIT_WORDS]; float reach[29];
    if (n - from < 2) return 0;
    for (k = 0; k < 29; k++) reach[k] = hitType[k].near > hitType[k].radius ? hitType[k].near : hitType[k].radius;
    memset(hitGrid, 0, sizeof hitGrid[0] * 64 << sh); memset(rest, 0, sizeof rest); memset(still, 0, sizeof still);
    for (i = from; i < n; i++) {                                    /* v-r から v+r までのますに印 */
        const HitObj *o = obj[it[i]]; float r = reach[o->type], x = o->pos.x, z = o->pos.z; uint32_t b = 1u << ((i - from) & 31), *g = hitGrid + ((i - from) >> 5);
        hitAt[i].x = x; hitAt[i].z = z; hitAt[i].group = o->group; hitAt[i].reach = r;
        if (fabsf(x) < 1e6f && fabsf(z) < 1e6f) {
            int x1, z1; r = (r + HIT_PAD + .5f) * (1.f / HIT_CELL); x = x * (1.f / HIT_CELL) + 16384.f; z = z * (1.f / HIT_CELL) + 16384.f;
            hitAt[i].x0 = (int)(x - r); x1 = (int)(x + r); hitAt[i].z0 = (int)(z - r); z1 = (int)(z + r);
            hitAt[i].xn = x1 - hitAt[i].x0 + 1; hitAt[i].zn = z1 - hitAt[i].z0 + 1;
        } else { hitAt[i].x0 = hitAt[i].z0 = 0; hitAt[i].xn = hitAt[i].zn = 32; }
        for (k = 0; k < hitAt[i].xn; k++) g[((hitAt[i].x0 + k) & 31) << sh] |= b;
        g += 32 << sh; for (k = 0; k < hitAt[i].zn; k++) g[((hitAt[i].z0 + k) & 31) << sh] |= b;
        if (o->group & 1) rest[(i - from) >> 5] |= b;
        if (o->group & 2) still[(i - from) >> 5] |= b;
    }
    for (i = from; i < n; i++) {                                    /* 止まっている物(group 1)は相手の側から見つかる */
        float r = hitAt[i].reach + 2 * HIT_PAD + 1.f;
        if (hitAt[i].group & 1) continue;
        for (w = 0; w < W; w++) {
            const uint32_t *g = hitGrid + w; uint32_t x = 0, z = 0, m = w > (i - from) >> 5 ? ~0u : w < (i - from) >> 5 ? 0 : ~0u << ((i - from) & 31) << 1;
            m |= rest[w]; if (hitAt[i].group & 2) m &= ~still[w];
            if (!m) continue;
            for (k = 0; k < hitAt[i].xn; k++) x |= g[((hitAt[i].x0 + k) & 31) << sh];
            if (!(x &= m)) continue;
            g += 32 << sh; for (k = 0; k < hitAt[i].zn; k++) z |= g[((hitAt[i].z0 + k) & 31) << sh];
            for (x &= z; x; x &= x - 1) {
                int j = from + w * 32 + hitBit(x), a, b; uint32_t key, q; float dx = hitAt[i].x - hitAt[j].x, dz = hitAt[i].z - hitAt[j].z, l = r + hitAt[j].reach;
                if (dx*dx + dz*dz > l*l) continue;
                a = i < j ? i : j; b = i < j ? j : i; key = HIT_KEY(obj[it[a]]->type, obj[it[b]]->type, a, b);
                if (got == HIT_PAIRS) return -1;
                for (k = got++; k > 0 && (q = hitPairs[k - 1]) > key; k--) hitPairs[k] = q;
                hitPairs[k] = key;
            }
        }
    }
    return got;
}
static int hitMoved(const HitObj *o, int i) { return !(fabsf(o->pos.x - hitAt[i].x) <= HIT_PAD && fabsf(o->pos.z - hitAt[i].z) <= HIT_PAD) || o->group != hitAt[i].group; }
static void hitOne(HitObj **obj, const int16_t *it, uint32_t key) {
    int ta = key >> 23 & 31, tb = key >> 18 & 31;
    hitPair(obj[it[key >> 9 & 511]], obj[it[key & 511]], ta == tb ? .5f : hitType[tb].mass / (hitType[ta].mass + hitType[tb].mass), 0);
}
/* 動いた物 m の組だけを拾い直す。hitPairs[p] までは済んでいる。戻り値は新しい数、-1 = 多すぎる */
static int hitAgain(HitObj **obj, const int16_t *it, int from, int n, int m, int p, int got) {
    const HitObj *o = obj[it[m]]; uint32_t after = hitPairs[p], group = o->group; float x = o->pos.x, z = o->pos.z, r = hitAt[m].reach + 2 * HIT_PAD + 1.f; int j, k, w = p + 1;
    for (k = w; k < got; k++) { uint32_t q = hitPairs[k]; if ((int)(q >> 9 & 511) != m && (int)(q & 511) != m) hitPairs[w++] = q; }
    hitAt[m].x = x; hitAt[m].z = z; hitAt[m].group = group;
    for (j = from; j < n; j++) {
        float dx = hitAt[j].x - x, dz = hitAt[j].z - z, l = r + hitAt[j].reach; int a, b; uint32_t key, q;
        if (dx*dx + dz*dz > l*l || hitAt[j].group & group & 3 || j == m) continue;
        a = m < j ? m : j; b = m < j ? j : m; key = HIT_KEY(obj[it[a]]->type, obj[it[b]]->type, a, b); if (key <= after) continue;
        if (w == HIT_PAIRS) return -1;
        for (k = w++; k > p + 1 && (q = hitPairs[k - 1]) > key; k--) hitPairs[k] = q;
        hitPairs[k] = key;
    }
    return w;
}
static void hitRest(HitObj **obj, const int16_t *it, const int *first) {        /* 自車のほかの全部の組。種類 1..28 */
    uint32_t after = 0; int from = first[1], end = first[29], n = hitFind(obj, it, from, end), p, ta, tb, i, j;
    for (p = 0; p < n; p++) {
        after = hitPairs[p]; hitOne(obj, it, after); i = after >> 9 & 511; j = after & 511;
        if (hitMoved(obj[it[i]], i)) n = hitAgain(obj, it, from, end, i, p, n);
        if (n > 0 && hitMoved(obj[it[j]], j)) n = hitAgain(obj, it, from, end, j, p, n);
    }
    if (n >= 0) return;
    for (ta = 1; ta < 29; ta++) for (tb = ta + 1; tb < 29; tb++) for (i = first[ta]; i < first[ta + 1]; i++) for (j = first[tb]; j < first[tb + 1]; j++) if (HIT_KEY(ta, tb, i, j) > after) hitOne(obj, it, HIT_KEY(ta, tb, i, j));
    for (ta = 1; ta < 29; ta++) for (i = first[ta]; i < first[ta + 1]; i++) for (j = i + 1; j < first[ta + 1]; j++) if (HIT_KEY(ta, ta, i, j) > after) hitOne(obj, it, HIT_KEY(ta, ta, i, j));
}
API void hitFrame(const Ikenai *k, HitObj **obj, int count) {
    int i, j, ta, tb, first[31]; int16_t it[HIT_MAX]; HitObj *me = 0;
    if (count > HIT_MAX) count = HIT_MAX;
    memset(first, 0, sizeof first);
    for (i = 0; i < count; i++) { int t = obj[i]->type; obj[i]->hit = obj[i]->near = 0; if (!me && t == 0) me = obj[i]; if (t >= 0 && t < 30) first[t + 1]++; }
    for (i = 0; i < 30; i++) first[i + 1] += first[i];
    { int at[30]; memcpy(at, first, sizeof at); for (i = 0; i < count; i++) { int t = obj[i]->type; if (t >= 0 && t < 30) it[at[t]++] = (int16_t)i; } }
    if (me) for (tb = 1; tb < 29; tb++) if (first[tb + 1] > first[tb]) {
        const HitType *A = &hitType[0], *B = &hitType[tb]; uint32_t m = A->mask & B->mask; float ratio = B->mass / (A->mass + B->mass), r = A->radius + B->radius;
        if (m & 0xffff0000u || !(m & 0xffff)) continue;
        if (A->near + B->radius > r) r = A->near + B->radius;
        if (A->radius + B->near > r) r = A->radius + B->near;
        r *= 1.001f;                                    /* 届かない物は距離を書くだけ。元と同じ */
        for (j = first[tb]; j < first[tb + 1]; j++) { HitObj *b = obj[it[j]]; b->dist = distOf(me, b); if (!(b->dist > r)) hitPair(me, b, ratio, 1); }
    }
    if (me) for (j = first[29]; j < first[30]; j++) obj[it[j]]->dist = distOf(me, obj[it[j]]);
    hitRest(obj, it, first);
    if (k) for (ta = 0; ta < 24; ta++) for (i = first[ta]; i < first[ta + 1]; i++) obj[it[i]]->hit |= hitWalls(k, obj[it[i]]);
}

/* 自車と HitObj の受け渡し。元コードは車両の先頭 0x54 バイトをそのまま HitObj/Orient として使う。
 * fwd, up は描画行列の作成(0x1A380 ほか)が車体の行列から入れる値で、ここでは姿勢から作る */
API void hitFromCar(const Car *c, HitObj *h, Orient *o) {
    Mtx m = rotm(c->rot[0], c->rot[1], c->rot[2]);
    memset(h, 0, sizeof *h); memset(o, 0, sizeof *o);
    h->pos = c->colPos; h->disp = c->disp; h->o = o; o->angVel.y = c->yawRate;
    o->up = V(m.m[1][0], m.m[1][1], m.m[1][2]); o->fwd = V(m.m[2][0], m.m[2][1], m.m[2][2]);
}
API void hitToCar(const HitObj *h, Car *c) { c->colPos = h->pos; c->disp = h->disp; c->hitFlags = h->hit; c->yawRate = h->o->angVel.y; }

/* 0x22A10: 次のフレームの車の更新の冒頭で、衝突の結果を速度と向きへ移す。stuck = 0x21C7C0 */
API void hitApply(Car *c, int32_t *stuck) {
    uint32_t hit = c->hitFlags; Vec3 e = sub(c->colPos, c->pos); float d2 = dot(e, e), s; int dir, a;
    if (!(hit & 0xccfffffeu)) { *stuck = 0; return; }       /* 種類24,25,28(小物)だけなら何もしない */
    if (d2 > 256.f && *stuck < 4) {                         /* 16以上ずれた: 15だけ動かして様子を見る(4フレームまで) */
        c->speed *= .9f; c->vel.y *= .9f; setVelFromHeading(c); c->speedRpm = toRpm(c, c->speed);
        c->pos.x += 225.f / d2 * e.x; c->pos.z += 225.f / d2 * e.z; c->prevPos.y = c->pos.y; c->prevVel = c->vel; ++*stuck; return;
    }
    c->pos.x = c->colPos.x; c->pos.z = c->colPos.z;
    if (c->disp.x == 0 && c->disp.z == 0) c->speed = 0;
    else {
        dir = atanAng(c->disp.x, c->disp.z); s = .97f * sqrtf(c->disp.x*c->disp.x + c->disp.z*c->disp.z); if (s > 12.f) s = 12.f;
        if (hit & 0xfffffeu) { c->speed = s; c->heading = dir; c->rYaw = (int16_t)angDiffScaled(.01f, dir, c->rot[1]); }    /* 種類1..23 = 車など */
        else {
            if (hit & 0x80000000u) { s *= s > 7.f ? .85f : .95f; c->vel.y *= .95f; }
            c->rYaw = (int16_t)(int)(c->yawRate * 6258.137f);
            if (hit & 0x40000000u) {                        /* 柱: 向きは変えず、逆へ跳ね返ったら速度の符号を変える */
                a = (c->heading - dir) & 0xffff; a = a > 0x4000 && a < 0xc000;
                c->speed = c->speed < 0 ? (a ? s : -s) : (a ? -s : s);
            } else if (fabsf(c->speed) > 2.f) { c->speed = s; c->heading = dir; c->rYaw += (int16_t)angDiffScaled(.02f, dir, c->rot[1]); }
            else {
                a = angDiffScaled(1.f, c->heading, dir) & 0xffff;
                a = c->speed > 0 ? a >= 0x4000 && a <= 0xc000 : a > 0x4000 && a < 0xc000;
                c->speed = a ? -s : s; c->heading = a ? dir + 0x8000 : dir; c->rYaw += (int16_t)angDiffScaled(.015f, c->heading, c->rot[1]);
            }
        }
    }
    c->speedRpm = toRpm(c, c->speed);
    if (hit & 0x88fffffeu) c->dash = 0;
    setVelFromHeading(c); c->prevVel = c->vel; c->prevPos = c->pos;
}

/* ---------------------------------------------------------------- 復帰地点 */
/* 経路は D:\Media\Spline\SPL_xx.bin の点列。経路ごとの {点列, 点数} の位置は exe の表 0x18CC68(AC) 0x18E108(LV) 0x18EC70(SA) が持つ */
typedef struct { const Vec3 *pt; int32_t n; } Path;
/* 0x3B400: 経路 first..first+count-1 の全点から最も近い点を選び、pos に書いて距離を返す。
 * 範囲は 0x189F3C の表: AC=1,283 LV=1,160 SA=1,323 */
API float respawnPoint(const Path *path, int first, int count, Vec3 *pos) {
    float best = 3.402823466e38f, d; const Vec3 *hit = 0; int i, j;
    for (i = first; i < first + count; i++) for (j = 0; j < path[i].n; j++) {   /* 0x3A7A0(0, i, ..) */
        Vec3 e = sub(*pos, path[i].pt[j]); d = dot(e, e); if (d < best) { best = d; hit = &path[i].pt[j]; }
    }
    if (hit) *pos = *hit;
    return sqrtf(best);
}
/* 0x2251C..0x225E2: 4輪とも下に地面が無い時(recover の戻り値1)。向きと傾きは変えない */
API void respawn(Car *c, const Path *path, int first, int count) {
    respawnPoint(path, first, count, &c->pos); c->pos.y += 30.f; c->prevPos = c->pos;
    c->speed = c->speedRpm = 0; c->vel = c->prevVel = V(0, 0, 0);
}

/* ---------------------------------------------------------------- 技の判定。チップの計算 0x553C0 は docs/GAMEDATA.md の8章 */
/* 0x47900 のジャンプとドリフトの部分(他はタイヤ痕と音)。戻り値: 種類<<8 | 段。0=成立なし。1=ジャンプ 2=ドリフト */
typedef struct { int32_t airT, driftT, airLv, driftLv, touched; } Trick;   /* 2B8A10 2B89A0 2B89AC 2B8980 2B8940 */
API int trickFrame(Trick *s, const Car *c, int mode) {
    int d = (c->rot[1] - c->heading) & 0xffff, r = c->rot[2] & 0xffff, slide = 0, air = 0, i, out = 0; float v2 = dot(c->vel, c->vel);
    if (r < 0x800 || r > 0xf800) {      /* 横に11.25度以上傾いている間は数えない。速さは2乗のまま比べる */
        if (d > 0x1800 && d < 0xe800 && v2 > 2.f) slide = 2; else if (d > 0x1000 && d < 0xf000 && v2 > 1.f) slide = 1;
    }
    for (i = 0; i < 4; i++) air += c->w[i].attr < 0 && mode != 3;           /* mode = 0x2BA394 */
    if (air == 4) {
        s->driftT = 30; s->driftLv = 1;
        if (--s->airT == 0 && !s->touched) { out = 1 << 8 | s->airLv++; s->airT = 20; }
        if (c->hitFlags & 0x80fffffeu) s->touched = 1;                      /* 空中で車か壁に触れたら、着地まで成立しない */
        return out;
    }
    s->airT = 40; s->touched = 0; s->airLv = 1;
    if (slide == 2) { if (--s->driftT == 0) { out = 2 << 8 | s->driftLv++; s->driftT = 15; } }
    else { s->driftT = 20; s->driftLv = 1; }
    return out;
}
/* 0x75EF0: すり抜け。他車1台ごとに毎フレーム、hitFrame の後で呼ぶ。state は他車の +124(最初は0)。
 * 戻り値: 段(1以上)=成立、-1=衝突でコンボが切れた、0=なし */
API int throughFrame(int32_t *state, const HitObj *h) {
    const Orient *o = h->o; int out = 0;
    if (h->hit & 1 && (o->lateral > .05f || o->lateral < -.1f)) { *state = -1; out = -1; }     /* ほぼ真横をこすっただけなら切れない(振動だけ) */
    if (*state == -1) { if (!o->near50) *state = 0; return out; }
    if (o->near50) { *state = o->closing > 2.5f ? 1 : -1; return out; }     /* 50以内に居る間、近づく速さが2.5を超え続けること */
    if (*state) { *state = 0; out = (int)(o->closing * .2f + .5f) + 1; }
    return out;
}
