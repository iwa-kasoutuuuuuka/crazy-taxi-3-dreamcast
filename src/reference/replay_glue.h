/* replay_glue.h - drive.c の中の World / Car / カメラと replay_ref.c をつなぐ。drive.c の最後で #include する(CT3_COL2 の時だけ)。手順: docs/REPLAY.md */
#include "replay_ref.h"
static int rgGround(void *u, const float p[3], float tol, float *y) { (void)u; return groundAt(&W, V(p[0], p[1], p[2]), tol, y) != -1; }
static void rgSweep(void *u, float p[3], float d[3], float radius, int bounce) {
    static const float none[27]; World w = W; Vec3 a = V(p[0], p[1], p[2]), b = V(d[0], d[1], d[2]); (void)u;
    if (!bounce) w.bounce = none;
    sweep(&w, &a, &b, radius); memcpy(p, &a, 12); memcpy(d, &b, 12);
}
static int rgCast(void *u, const float p[3], const float d[3], float *t) { (void)u; return cast(&W, V(p[0], p[1], p[2]), V(d[0], d[1], d[2]), 0, t) != -1; }
static int rgPath(void *u, const float p[3], float o[3]) {   /* 元の 0x4F120 は路線の組を選ぶ。ここでは復帰地点と同じ全部の点から選ぶ */
    float best = FMAX; int i, k = -1; (void)u;
    for (i = 0; i < nSpot; i++) { Vec3 e = sub(V(p[0], p[1], p[2]), V(spot[i*3], spot[i*3+1], spot[i*3+2])); float d = dot(e, e); if (d < best) { best = d; k = i; } }
    if (k < 0) return 0;
    for (i = 0; i < 3; i++) o[i] = spot[k*3+i];
    return 1;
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
