/* Crazy Taxi 3 (Xbox default.xbe) 追従カメラの参照実装。physics_ref.c をそのまま取り込み、型と衝突判定を共用する。
 * 番地は元コード。定数はすべて元コードの値。検証: tools/cam_check.py。説明: docs/CAMERA.md
 *
 * 1フレームの順番(0x245F0): camApply(前フレームの目標へ寄せて描画行列を作る) → 車の更新 → 衝突 → camChase(次の目標を決める)
 * 省いたもの: 追従以外の視点(0x4F2C0, 0x4F480, 0x4F740, 0x4FB40, 0x91F20..)、モード1,3,4,6、描画側への設定 0xA7430/0xA7500。
 */
#include "physics_ref.c"

/* 元の 0x21A0A0.. のうち追従カメラが使う欄 */
typedef struct {
    int32_t mode;                       /* 21A118 2=直接指定 5=目標へ寄せる */
    Vec3 eye, eyeVel, eyeGoal;          /* 21A0DC 21A0F4 21A100 */
    Vec3 target, targetVel, targetGoal; /* 21A124 21A0A0 21A0D0 */
    int32_t roll, rollVel, rollGoal;    /* 21A14C 21A0F0 21A140 */
    float eyeGain, eyeKeep;             /* 21A0C0 21A0B4 */
    float targetGain, targetKeep;       /* 21A10C 21A0BC */
    float rollGain, rollKeep;           /* 21A134 21A114 */
    float fov, aspect, nearZ, farZ;     /* 21A0B8 21A110 21A11C 21A120 fovは縦の角度(度) */
    float view[16];                     /* 21A160 行ベクトル用、右手系 */
} Cam;

/* 追従カメラだけが持つ状態 */
typedef struct {
    int32_t pitch, yaw, dir;            /* 2B9960 2B9964 2B9924 遅れて付いていく角度 */
    float rate;                         /* 2B9938 ドリフト中に0→0.13 */
    int32_t rev, back;                  /* 2B9884 2B9888 */
    float dist, distV;                  /* 2B98A8 2B9988 速度に応じて離れる量 */
    int32_t initF;                      /* 2B9898 開始直後の40フレーム */
} Chase;

/* 視点と注視点の最小距離の2乗。車種別 0x1C9378 */
static const float camMinD2[15] = {2162.25f,1849.f,2025.f,2162.25f,2116.f,2116.f,2025.f,1980.25f,2116.f,2116.f,2025.f,2025.f,1722.25f,1681.f,1980.25f};

/* 0x150A0 */
API void camReset(Cam *k) {
    memset(k, 0, sizeof *k);
    k->target.z = -1.f; k->eyeGain = k->targetGain = k->rollGain = 1.f;
    k->fov = 60.f; k->aspect = 1.333333f; k->nearZ = .1f; k->farZ = 10000.f;
}

/* 0x71FF0: 近い側へ差のk倍だけ動かす */
static void angMove(float k, int target, int32_t *a) {
    uint16_t up = (uint16_t)(target - *a), dn = (uint16_t)(*a - target);
    if (up < dn) *a += (uint16_t)(int)((float)up * k); else *a -= (uint16_t)(int)((float)dn * k);
}

/* 0x14F40(右手系 LookAt、上=+Y) の後に 0x14ED0(Z回転) */
static void camView(Cam *k) {
    Vec3 z = sub(k->eye, k->target), x, y; float s = sinf(angf(k->roll)), c = cosf(angf(k->roll)), r[3][3], t[3]; int i;
    z = mul(z, 1.f / sqrtf(dot(z, z)));
    x = V(z.z, 0, -z.x); x = mul(x, 1.f / sqrtf(dot(x, x)));                    /* (0,1,0)×z */
    y = V(z.y*x.z - z.z*x.y, z.z*x.x - z.x*x.z, z.x*x.y - z.y*x.x);              /* z×x */
    r[0][0] = x.x; r[1][0] = x.y; r[2][0] = x.z; r[0][1] = y.x; r[1][1] = y.y; r[2][1] = y.z; r[0][2] = z.x; r[1][2] = z.y; r[2][2] = z.z;
    t[0] = -dot(x, k->eye); t[1] = -dot(y, k->eye); t[2] = -dot(z, k->eye);
    for (i = 0; i < 4; i++) {
        const float *q = i < 3 ? r[i] : t;
        k->view[i*4] = q[0]*c - q[1]*s; k->view[i*4+1] = q[0]*s + q[1]*c; k->view[i*4+2] = q[2]; k->view[i*4+3] = i == 3;
    }
}

/* 0x16330 → モード2は0x15820、モード5は0x15D30。フレームの最初に呼ぶ */
API void camApply(Cam *k) {
    if (k->mode == 5) {
        k->eyeVel = add(mul(k->eyeVel, k->eyeKeep), mul(sub(k->eyeGoal, k->eye), k->eyeGain)); k->eye = add(k->eye, k->eyeVel);
        k->targetVel = add(mul(k->targetVel, k->targetKeep), mul(sub(k->targetGoal, k->target), k->targetGain)); k->target = add(k->target, k->targetVel);
        k->rollVel = (int)((float)k->rollVel * k->rollKeep + (float)s16(k->rollGoal - k->roll) * k->rollGain);
        k->roll = (k->roll + k->rollVel) & 0xffff;
    }
    camView(k);
}

/* 0x4E4E0: 次の目標を決める。車の更新と衝突の後に呼ぶ。init=1は視点の切り替え直後 */
API void camChase(Cam *k, Chase *s, const Car *c, const Tune *t, const World *w, int init) {
    static const float noBounce[27];
    World w0 = *w; Mtx m; Vec3 T, E, p, v, q; float bob = 0, vyN, spd, h, up, n2, x, z; int i;
    w0.bounce = noBounce;       /* 0x2A520 の第3引数が0 = どの面でも跳ね返らず滑るだけ */
    for (i = 0; i < 4; i++) bob += c->w[i].sus - 3.f;
    bob *= .1f;
    if (init) {
        s->pitch = c->rot[0]; s->yaw = s->dir = c->rot[1]; s->rate = s->dist = s->distV = 0; s->rev = s->back = 0; s->initF = 40;
        m = rotm(s->pitch, s->yaw, 0); m.t = V(c->pos.x, c->pos.y - bob, c->pos.z);
        k->eye = c->pos; k->target = xform(&m, V(0, 5, 17)); k->roll = c->rot[2]; k->mode = 2;      /* 0x15370 */
    }
    /* 横の向き: 普段は車体の向き、ドリフト中は進む向きへ最大13%/フレームで寄る */
    angMove(.13f, c->rot[1], &s->yaw);
    if (c->dash == 4 && s->rate == 0) s->rev = c->speed > -.1f && c->gear != 0;
    if (c->dash == 4 && (c->speed > 0 || c->gear != 0)) { s->rate += .01f; if (s->rate > .13f) s->rate = .13f; }
    else { s->rate -= .01f; if (s->rate < 0) s->rate = 0; }
    if ((c->speed > -.1f && c->speed < .1f) || s->rate == 0) angMove(.13f, c->heading, &s->dir);
    else s->dir = c->speed < 0 && s->rev ? c->heading + 0x8000 : c->heading;
    angMove(s->rate, s->dir, &s->yaw);
    /* 縦の向き: 車体の傾きからサスペンションの沈みを引く */
    x = (c->w[0].sus + c->w[1].sus) * .5f - (c->w[2].sus + c->w[3].sus) * .5f; z = t->wheel[0].z - t->wheel[2].z;
    angMove(.1f, c->rot[0] - atanAng(-x, z), &s->pitch);
    /* 距離: 前進は速度へばねで追従、後退は逆向きの式 */
    if (s->rate == 0) {
        if (s->back) { if (c->gear != 0 && c->speed >= -.1f) s->back = 0; }
        else if (c->gear == 0 && c->speed < .1f) s->back = 1;
    }
    if (!s->back) { spd = c->speed > 0 ? c->speed : 0; s->distV = (spd - s->dist) * .2f + s->distV * .3f; s->dist += s->distV; }
    else { spd = c->speed < 0 ? c->speed : 0; s->dist += (5.f - spd * 5.f - s->dist) * .2f; }

    m = rotm(s->pitch, s->yaw, 0); m.t = V(c->pos.x, c->pos.y - bob, c->pos.z);
    vyN = c->vel.y < 0 ? c->vel.y : 0;      /* 落下中だけ、視点を上げて注視点を下げる */
    if (!s->back) { T = xform(&m, V(0, 5.f + .3f*vyN, 17)); E = xform(&m, V(0, 15.f - vyN + s->dist*.3333333f, -.1f*vyN - (s->dist + 60.f))); }
    else { T = xform(&m, V(0, 5, 17.f + 4.f*spd)); E = xform(&m, V(0, 15.f + s->dist*.4666667f, 3.f*spd - (s->dist + 60.f))); }

    /* 壁よけ: 注視点から視点へ半径8の球を動かし、壁に沿って滑らせる。その後、天井と床から離す */
    q = sub(E, T); p = add(T, mul(q, .05f)); v = mul(q, .95f);
    sweep(&w0, &p, &v, 8.f);
    up = p.y < E.y ? E.y + 10.f - p.y : 10.f; p.y -= 5.f;
    if (cast(w, p, V(0, up, 0), 0, &h) != -1) p.y += up * h - 10.f; else p.y += 5.f;
    p.y += 5.f;
    if (cast(w, p, V(0, -10.f, 0), 0, &h) != -1) p.y += 5.f; else p.y -= 5.f;
    q = sub(p, T); n2 = dot(q, q);
    if (n2 < camMinD2[t->id]) p = add(T, mul(q, camMinD2[t->id] / n2));         /* 2乗の比をそのまま掛ける(元コードどおり) */

    if (s->initF > 0) { k->eyeGain = k->targetGain = s->initF >= 10 ? .1f : .2f; k->eyeKeep = k->targetKeep = 0; s->initF--; }
    else { k->eyeGain = .43f; k->eyeKeep = .1f; k->targetGain = .78f; k->targetKeep = .28f; }
    k->fov = 60.f; k->aspect = 1.333333f; k->nearZ = .1f; k->farZ = 1e6f; k->rollGain = k->rollKeep = .125f;
    if (k->mode != 5) { k->eyeVel = k->targetVel = V(0, 0, 0); k->rollVel = 0; k->mode = 5; }       /* 0x15470 */
    k->eyeGoal = p; k->targetGoal = T; k->rollGoal = (int)((float)c->rot[2] * .2f);
}
