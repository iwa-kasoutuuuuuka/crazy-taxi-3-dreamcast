/* replay_glue.h - drive.c の中の World / Car / カメラと replay_ref.c をつなぐ。drive.c の最後で #include する(CT3_COL2 の時だけ)。手順: docs/REPLAY.md */
#ifndef REPLAY_GLUE_H         /* tools/replay_test.c も読むので */
#define REPLAY_GLUE_H
#include "replay_ref.h"
#include "crazyx_play.h"
static int rgGround(void *u, const float p[3], float tol, float *y) { (void)u; return groundAt(&W, V(p[0], p[1], p[2]), tol, y) != -1; }
static void rgSweep(void *u, float p[3], float d[3], float radius, int bounce) {
    static const float none[27]; World w = W; Vec3 a = V(p[0], p[1], p[2]), b = V(d[0], d[1], d[2]); (void)u;
    if (!bounce) w.bounce = none;
    sweep(&w, &a, &b, radius); memcpy(p, &a, 12); memcpy(d, &b, 12);
}
static int rgCast(void *u, const float p[3], const float d[3], float *t) { (void)u; return cast(&W, V(p[0], p[1], p[2]), V(d[0], d[1], d[2]), 0, t) != -1; }
static float nearSpot2(int first, int n, float q[3]) {       /* 2つ目の組から一番近い点を q に入れ、距離の2乗を返す */
    float best = FMAX; int i, k = -1;
    for (i = first; i < first + n; i++) { Vec3 e = sub(V(q[0], q[1], q[2]), V(spot2[i*3], spot2[i*3+1], spot2[i*3+2])); float d = dot(e, e); if (d < best) { best = d; k = i; } }
    if (k >= 0) for (i = 0; i < 3; i++) q[i] = spot2[k*3+i];
    return best;
}
/* 0x4F120: 街の道(復帰地点と同じ組)と2つ目の組(AC 0x1C、LV 0x1D、SA 0x1E。海の底や脇道)の近い方。同じ距離なら街の道。
 * SA で地面の属性(0x21C6D8 = 最初に地面へ着いた車輪)が 0x11..0x15 なら 0x35 を先に見て、0x1E はその点から測る(元のとおり) */
static int rgPath(void *u, const float p[3], float o[3]) {
    int i, k = nearSpot(V(p[0], p[1], p[2])), a = -1; float q[3], best = FMAX; (void)u; memcpy(q, p, 12);
    for (i = 0; i < 4 && a == -1; i++) a = C.w[i].attr;
    if (nSpot2[0] && a >= 0x11 && a <= 0x15) best = nearSpot2(0, nSpot2[0], q);
    if (nSpot2[1]) { float r[3], d; memcpy(r, q, 12); d = nearSpot2(nSpot2[0], nSpot2[1], r); if (d < best) { best = d; memcpy(q, r, 12); } }
    if (k >= 0) { Vec3 e = sub(V(p[0], p[1], p[2]), V(spot[k*3], spot[k*3+1], spot[k*3+2])); if (dot(e, e) <= best) { for (i = 0; i < 3; i++) o[i] = spot[k*3+i]; return 1; } }
    if (best == FMAX) return 0;
    memcpy(o, q, 12); return 1;
}
static const RpyWorld rpyWorld = { NULL, rgGround, rgSweep, rgCast, rgPath };
/* 今の自車を記録用の形にする。drive_step の直後に呼ぶ。aux は呼ぶ側が入れる */
void drive_replay_get(RpyCar *o) {
    int i; memset(o, 0, sizeof *o); o->car = T.id; memcpy(o->pos, &C.pos, 12); memcpy(o->rot, C.rot, 12);
    for (i = 0; i < 4; i++) { o->sus[i] = C.w[i].sus; o->attr[i] = C.w[i].attr; }
    o->axle[0] = C.axleF; o->axle[1] = C.axleR; o->rpm = C.rpm; o->slip[0] = C.slipF; o->slip[1] = C.slipR; o->steer = C.steer; o->accel = (int)(C.accel * 255.f); o->brake = (int)(C.brake * 255.f);
    o->gear = C.gear; o->dash = C.dash; o->dashLeft = C.dashT; o->hop = C.hop; o->grounded = C.grounded;
    o->hit = (C.hitFlags & 0xfffffeu ? RPY_HIT_CAR : 0) | (C.hitFlags & 0x3f000000u ? RPY_HIT_PROP : 0) | (C.hitFlags & 0x40000000u ? RPY_HIT_POLE : 0) | (C.hitFlags & 0x80000000u ? RPY_HIT_WALL : 0);
}
/* 再生した状態を自車に入れる。以後 drive_pose, drive_wheel, drive_info, drive_camera がそのまま使える。
 * 物理は動かさない。cut=1: 場面の切れ目(追従カメラを初期化)。再生の後に遊ぶ時は drive_start からやり直す */
void drive_replay_set(const RpyCar *q, int cut) {
    int i; if (cut || T.id != q->car) { T.id = q->car; carInit(&C, &T, q->car); cut = 1; }
    memcpy(&C.pos, q->pos, 12); C.prevPos = C.colPos = C.pos; C.rot[0] = (int16_t)q->rot[0]; C.rot[1] = q->rot[1] & 0xffff; C.rot[2] = (int16_t)q->rot[2];     /* the camera takes a fifth of the roll, so its sign counts */ memcpy(&C.vel, q->vel, 12); C.heading = q->heading; C.speed = q->speed; C.rYaw = (int16_t)q->yawRate; C.state = 2;
    for (i = 0; i < 4; i++) { C.w[i].sus = q->sus[i]; C.w[i].attr = q->attr[i]; }
    C.axleF = q->axle[0]; C.axleR = q->axle[1]; C.rpm = q->rpm; C.slipF = q->slip[0]; C.slipR = q->slip[1]; C.steer = (int16_t)q->steer; C.accel = (float)q->accel / 255.f; C.brake = (float)q->brake / 255.f;
    C.gear = q->gear; C.dash = q->dash; C.dashT = q->dashLeft; C.hop = q->hop; C.grounded = q->grounded; memcpy(spin, q->spin, 8);
    C.hitFlags = (q->hit & RPY_HIT_CAR ? 2u : 0) | (q->hit & RPY_HIT_PROP ? 0x2000000u : 0) | (q->hit & RPY_HIT_POLE ? 0x40000000u : 0) | (q->hit & RPY_HIT_WALL ? 0x80000000u : 0);
    if (cut) camReset(&cam);
    camChase(&cam, &chase, &C, &T, &W, cut); camApply(&cam);    /* 元と同じく、描く車から決めた目標へ寄せる */
}
/* 再生カメラ。追従なら drive_replay_set が動かした元のカメラを返す。角度は画面の縦(度) */
void drive_replay_camera(RpyCam *k, const RpyCar *q, const RpyPlay *p, float eye[3], float target[3], float *roll, float *fov) {
    if (!rpyCamStep(k, q, p, &rpyWorld)) { drive_camera(eye, target, roll); *fov = 60.f; return; }
    memcpy(eye, k->eye, 12); memcpy(target, k->target, 12); *roll = angf(k->roll); *fov = k->fov;
}
/* ---- ほかの車(replay_act.h) */
static int actsGet(RpaCar *o, int max) {
    int k, n = 0; if (!haveTraf) return 0;
    for (k = 0; k < traf.count && n < max; k++) {
        const TfCar *c = &traf.car[traf.order[k]]; RpaCar *q = &o[n]; if (!(c->flags & TF_ALIVE)) continue;
        q->id = c->serial; q->type = (uint8_t)c->type; q->variant = (int8_t)c->variant; q->color = (int16_t)c->color; memcpy(q->pos, &c->pos, 12); memcpy(q->fwd, &c->o.fwd, 12); memcpy(q->up, &c->o.up, 12);
        q->flags = (uint8_t)((c->brake > .01f ? RPA_BRAKE : 0) | (c->flags & (TF_BLINK1 | TF_LANE_L) ? RPA_BLINK1 : 0) | (c->flags & (TF_BLINK2 | TF_LANE_R) ? RPA_BLINK2 : 0) | (c->flags & TF_LIGHTS ? RPA_LIGHTS : 0) | (c->flags & (TF_TUMBLE | TF_TILTED) ? RPA_FREE : 0)); n++;
    }
    return n;
}
/* 記録した車を traf に並べる。hitFrame と描画はいつもの車と同じ物を見る */
static void actsSet(RpaPlay *p, float tick) {
    static RpaCar l[RPA_MAX]; int n, k;
    if (!p || !p->count || !haveTraf) { actsOn = 0; return; }
    if (!actsOn) { memset(traf.car, 0, sizeof traf.car); traf.count = 0; actsOn = 1; }
    n = rpaAt(p, tick, l, RPA_MAX);
    { uint64_t was = 0, now = 0; for (k = 0; k < traf.count; k++) was |= 1ull << (traf.order[k] & 63); for (k = 0; k < n; k++) now |= 1ull << l[k].id; for (k = 0; k < RPA_MAX; k++) if ((was & ~now) >> k & 1) traf.car[k].flags = 0; }
    traf.count = n;
    for (k = 0; k < n; k++) {
        const RpaCar *q = &l[k]; TfCar *c = &traf.car[q->id]; uint32_t f = TF_ALIVE | TF_DYNAMIC | TF_INHIT | (q->flags & RPA_BRAKE ? TF_BRAKE : 0) | (q->flags & RPA_BLINK1 ? TF_BLINK1 : 0) | (q->flags & RPA_BLINK2 ? TF_BLINK2 : 0) | (q->flags & RPA_LIGHTS ? TF_LIGHTS : 0) | (q->flags & RPA_FREE ? TF_TUMBLE : 0);
        float y, v2 = q->vel[0]*q->vel[0] + q->vel[2]*q->vel[2];
        traf.order[k] = (uint8_t)q->id;
        if (!(c->flags & TF_ALIVE) || c->type != q->type || c->color != q->color) tfShow(c, q->type, q->color, q->variant, f);
        c->flags = f; c->brake = q->flags & RPA_BRAKE ? 1.f : 0; memcpy(&c->pos, q->pos, 12); memcpy(&c->vel, q->vel, 12); memcpy(&c->o.fwd, q->fwd, 12); memcpy(&c->o.up, q->up, 12); c->o.angVel = (TfVec){ 0, 0, 0 };
        c->groundY = c->pos.y; c->normal = (TfVec){ 0, 1.f, 0 };
        if (groundAt(&W, V(c->pos.x, c->pos.y + 4.f, c->pos.z), 0, &y) != -1) {
            memcpy(&c->normal, &groundN, 12); c->groundY = y;
            if (!(q->flags & RPA_FREE)) {
                if (c->pos.y - y < 5.f) c->pos.y = y;
                Vec3 up = groundN, r = cross(up, V(q->fwd[0], 0, q->fwd[2])), g; float m = dot(r, r); if (m > .01f) { r = mul(r, 1.f / sqrtf(m)); g = cross(r, up); memcpy(&c->o.fwd, &g, 12); memcpy(&c->o.up, &up, 12); }
            }
        }
        c->speed = c->vel.x*c->o.fwd.x + c->vel.y*c->o.fwd.y + c->vel.z*c->o.fwd.z; c->wheel += c->speed * .2f; c->wheel -= 6.2831853f * floorf(c->wheel * (1.f / 6.2831853f)); if (!(c->wheel >= 0 && c->wheel < 6.3f)) c->wheel = 0;
        c->hit.pos = c->pos; c->hit.disp = c->vel; c->hit.group = v2 < .0001f && !(q->flags & RPA_FREE) ? 2 : 0; c->hit.hit = c->hit.near = 0; c->o.near50 = 0;
    }
}
#endif
