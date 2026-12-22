"""docs/DETAIL.md の項目を今のソースへ当てる(どの項目も単独で当てられる)。元のファイルは変えず、変えた写しと差分を --out に書く。
usage: apply_detail.py --root ROOT --out DIR ITEM..      ITEM = gesture camera time tips stages   (things は passenger_ref/passenger の差分 things.diff)
当てる場所が見付からなければ、その場所を出して止まる(何も書かない)。"""
import sys, os, difflib
V, D, DH, MK, UC, UH, GC, GH = "src/dc/viewer/viewer.c", "src/dc/viewer/drive.c", "src/dc/viewer/drive.h", "src/dc/viewer/Makefile", "src/dc/ui.c", "src/dc/ui.h", "src/reference/game_ref.c", "src/reference/game_ref.h"
XC, XH = "src/reference/crazyx_ref.c", "src/reference/crazyx_ref.h"
OBJ = "passenger_ref.o passenger_voice.o prp_ground.o"
I = {}
I["gesture"] = [
 (V, '#include "passenger.h"\n', '#include "passenger.h"\n#include "driver_ref.h"\n'),
 (V, 'mot = whole_file("/cd/lite.mot", &nt);', 'if(!(mot = whole_file("/cd/man.mot", &nt))) mot = whole_file("/cd/lite.mot", &nt);'),
 (V, "static void pose_man(int steps) {\n", """/* the driver's gestures while customers get in, tip and get out (docs/DETAIL.md) */
static Pas pas;
static int have_pass;
static DrMan dg;
static const ct_motion *man_find(uint32_t id, const ct_motions **s) {       /* man.mot has what every ride needs, the group's file its own farewells */
    const ct_motion *m = ct_motion_find(*s = &mots, id);
    if(!m && pas.mot[2].count) m = ct_motion_find(*s = &pas.mot[2], id);
    return m;
}
static int man_frames(void *u, uint32_t id) { const ct_motions *s; const ct_motion *m = man_find(id, &s); (void)u; return m ? (int)m->frames : 0; }
static int man_gesture(float *a, int *rig) {                                /* channels, 0 = only steering */
    const ct_motions *s, *s2; const ct_motion *m, *m2; float b[CT_MAX_CH];
    if(!have_pass || !(m = man_find(dg.p_motion, &s))) return 0;
    int n = ct_motion_eval(s, m, dg.p_time, CT_MAX_CH, a), n2;
    *rig = m->rig;
    if(dg.p_next != 0xffffffffu && dg.p_blend > 0 && (m2 = man_find(dg.p_next, &s2)) != NULL && (m2->rig == CT_RIG_FK39) == (*rig == CT_RIG_FK39) && (n2 = ct_motion_eval(s2, m2, dg.p_next_time, CT_MAX_CH, b)) >= 30) {
        ct_motion_blend(a, b, dg.p_blend, n < n2 ? n : n2, *rig);           /* 0x95940: the channels both have, the others become 0 */
        if(n2 > n) { int t = n; n = n2; n2 = t; *rig = m2->rig; }
        for(int i = n2; i < n; i++) a[i] = 0;
    }
    return n < 30 ? 0 : n;
}
static void pose_man(int steps) {
"""),
 (V, "    int n = ct_motion_eval(&mots, m, man_t, CT_MAX_CH, ch);\n", "    int rig = m->rig, n = man_gesture(ch, &rig);\n    if(!n) { rig = m->rig; n = ct_motion_eval(&mots, m, man_t, CT_MAX_CH, ch); }\n"),
 (V, "    ct_pose(ch, n, m->rig, (const ct_mtx *)&root, node);", "    ct_pose(ch, n, rig, (const ct_mtx *)&root, node);"),
 (V, "    pas_ask = 0; have_pass = 1;\n", "    pas_ask = 0; have_pass = 1;\n    drInit(&dg, man_frames, NULL); dg.voices = 1;\n"),
 (V, "c.reverse = drive_reverse();\n    c.driver", "c.reverse = dg.state == DR_REVERSE;\n    c.driver"),
 (V, "    vo_events(&vo, &pas.w);\n", "    drStep(&dg, &pas.w, drive_steer(), !drive_reverse(), eye);\n    vo_events(&vo, &pas.w);\n"),
 (V, "    for(int i = 0; i < go.nsound; i++) if(", "    if(have_pass) for(int i = 0; i < go.nsound; i++) if(go.sound[i] == 0x1010065) drEmpty(&dg);        /* PICK UP A CUSTOMER: he looks around */\n    for(int i = 0; i < go.nsound; i++) if("),
 (MK, " " + OBJ, " driver_ref.o " + OBJ), (MK, " " + OBJ + ": KOS_CFLAGS", " driver_ref.o " + OBJ + ": KOS_CFLAGS"),
 (MK, "+", "\ndriver_ref.o viewer.o: driver_ref.h driver_vtab.h passenger_ref.h\n")]
I["camera"] = [
 (V, '#include "passenger.h"\n', '#include "passenger.h"\n#include "pass_cam.h"\n'),
 (V, "static int pass_open(void) {", """/* the camera while customers get in and out, 0x8FB90-0x91DC0 (docs/DETAIL.md) */
static PassCam pcam;
static int pcam_on;
static void pcam_now(PcView *v) { memset(v, 0, sizeof(*v)); drive_camera_state(v->eye, v->eye_v, v->eye_goal, v->target, v->target_v, v->target_goal, &v->roll); v->roll_goal = v->roll; }
static void pcam_off(void) { pcInit(&pcam, drive_ray_at, prpGroundCol2, drive_col2()); pcam_on = 0; drive_camera_hold(0); }
static int pass_open(void) {"""),
 (V, "    pas_ask = 0; have_pass = 1;\n", "    pas_ask = 0; have_pass = 1;\n    pcam_off();\n"),
 (V, "    pasStep(&pas, &c, &game, &go, in);\n", """    pcam_on = pcStep(&pcam, &c, go.phase == GP_BOARDING || go.phase == GP_ALIGHT);
    pasStep(&pas, &c, &game, &go, in);
    if(pas.cur && !pcam_on && cx_now < 0) {                   /* 0x911B0, 0x91220: not in Crazy X */
        PcView v;
        pcam_now(&v);
        if(go.rating >= 0 && go.phase == GP_ALIGHT) pcAlight(&pcam, &pas.cur->g, &v);
        else for(int i = 0; i < pas.w.nev; i++) if(pas.w.ev[i].op == PG_EV_BOARD) pcBoard(&pcam, &pas.cur->g, &v);
    }
    drive_camera_hold(pcam.view != 0);
"""),
 (V, "    if(placed) fx_reset();\n", "    if(placed && have_pass) pcam_off();\n    if(placed) fx_reset();\n"),
 (V, "drive_camera(eye, r[0], &roll);\n", "drive_camera(eye, r[0], &roll);\n            if(have_pass && pcam_on) { memcpy(eye, pcam.v.eye, sizeof(eye)); memcpy(r[0], pcam.v.target, sizeof(r[0])); roll = pcam.v.roll * (6.2831853f / 65536.0f); }\n"),
 (D, "    camApply(&cam);\n#endif\n", "    if (!camHold) camApply(&cam);\n#endif\n"),
 (D, "    if (bad && nSpot) { camChase(", "    if (bad && nSpot) { camHold = 0; camChase("),
 (D, "#ifdef CT3_HIT\n    camChase(&cam, &chase, &C, &T, &W, 0);\n#endif\n    return 0;", "#ifdef CT3_HIT\n    if (!camHold) camChase(&cam, &chase, &C, &T, &W, 0);\n#endif\n    return 0;"),
 (D, "hitStuck = 0; camReset(&cam);", "hitStuck = 0; camHold = 0; camReset(&cam);"),
 (D, "static Cam cam; static Chase chase;\n", "static Cam cam; static Chase chase; static int camHold;       /* 1 = another camera is shown, the chase camera waits (docs/DETAIL.md) */\n"),
 (D, "int drive_ray(void *u,", """int drive_ray_at(void *u, const float from[3], const float d[3], float at[3]) { float t; int i; (void)u; if (cast(&W, V(from[0], from[1], from[2]), V(d[0], d[1], d[2]), 0, &t) == -1) return 0; for (i = 0; i < 3; i++) at[i] = from[i] + d[i] * t; return 1; }
void drive_camera_state(float eye[3], float eyeVel[3], float eyeGoal[3], float target[3], float targetVel[3], float targetGoal[3], float *roll) {
    memcpy(eye, &cam.eye, 12); memcpy(eyeVel, &cam.eyeVel, 12); memcpy(eyeGoal, &cam.eyeGoal, 12);
    memcpy(target, &cam.target, 12); memcpy(targetVel, &cam.targetVel, 12); memcpy(targetGoal, &cam.targetGoal, 12); *roll = (float)cam.roll;
}
void drive_camera_hold(int on) { if (camHold && !on) { memset(&cam.eyeVel, 0, 12); memset(&cam.targetVel, 0, 12); cam.rollVel = 0; } camHold = on; }
int drive_ray(void *u,"""),
 (DH, "int  drive_steer(void);", """int  drive_ray_at(void *unused, const float from[3], const float d[3], float at[3]);   /* the same with the place of the hit */
void drive_camera_state(float eye[3], float eyeVel[3], float eyeGoal[3], float target[3], float targetVel[3], float targetGoal[3], float *roll);   /* roll: 65536 = full turn */
void drive_camera_hold(int on);                             /* 1 = the chase camera stands still while another one is shown */
int  drive_steer(void);"""),
 (MK, " " + OBJ, " pass_cam.o " + OBJ), (MK, " " + OBJ + ": KOS_CFLAGS", " pass_cam.o " + OBJ + ": KOS_CFLAGS"),
 (MK, "+", "\npass_cam.o viewer.o: pass_cam.h passenger_ref.h\n")]
I["time"] = [       # passenger.c/.h の head, hip (things.diff) が要る
 (UH, "    float cust_x, cust_y; ", "    int   cust_near;                /* 1 = cust_x/y は客の頭、cust_hx/hy は腰を投影した点 (0x98290 の動きをする)。0 = 前の置き方 */\n    float cust_hx, cust_hy;\n    float cust_x, cust_y; "),
 (UC, "    int dest_t, big_t, ndest,", "    int cu, cu_b, cu_old, cu_v; float cu_x, cu_y, cu_vx, cu_k, cu_s, cu_f;      /* 客の残り時間: 0 なし 1 近付く 2 付いて行く、色 */\n    int dest_t, big_t, ndest,"),
 (UC, "    int n = clampi(s->ndest, 0, 4), same =", "    cust_step(s);\n    int n = clampi(s->ndest, 0, 4), same ="),
 (UC, "void hud_step(const hud_state_t *s) {\n", """static void cust_step(const hud_state_t *s) {   /* 0x98290: 腰の所から頭の右上へ回りながら飛び、後は付いて行く */
    static const float A[5] = { 1, 1.12f, 1.24f, 1.12f, 1 }, B[5] = { 1, 1.16f, 1.28f, 1.16f, 1 };
    float tx = s->cust_x + 28, ty = s->cust_y - 28, dx, dy, d; int f = s->cust_time, r = clampi(f, 0, 999 * 60), b = f <= 0 ? 4 : f < 180 ? 3 : f > s->cust_fast ? 0 : f > s->cust_slow ? 1 : 2;
    if(!s->cust_on || !s->cust_near) { if(!s->cust_on) H.cu = 0; return; }
    if(!(fabsf(s->cust_x) < 4000 && fabsf(s->cust_y) < 4000 && fabsf(s->cust_hx) < 4000 && fabsf(s->cust_hy) < 4000)) return;
    if(!H.cu) { H.cu = 1; H.cu_x = s->cust_hx; H.cu_y = s->cust_hy; H.cu_s = 15; H.cu_k = 1; H.cu_b = H.cu_old = b; H.cu_f = 1; }
    dx = tx - H.cu_x; dy = ty - H.cu_y; d = fsqrt(dx * dx + dy * dy);
    if(H.cu == 1 && d < 5) { H.cu = 2; H.cu_vx = 1; }
    if(H.cu == 1) { dx /= d; dy /= d; H.cu_x += .9f * dx + H.cu_s * dy; H.cu_y += .9f * dy - H.cu_s * dx; H.cu_s *= .94f; if(++H.cu_v > 300) { H.cu = 2; H.cu_vx = 1; } }
    else { H.cu_vx += (tx - H.cu_x - H.cu_vx) * .18f; H.cu_x += H.cu_vx; H.cu_y += (ty - H.cu_y) * .25f; H.cu_v = 0; }
    if(b != H.cu_b) { H.cu_old = H.cu_b; H.cu_b = b; H.cu_f = 0; } else if(H.cu_f < 1) { H.cu_f += .075f; if(H.cu_f > 1) H.cu_f = 1; }
    if(f > s->cust_slow || f <= 0) H.cu_k = 1;
    else if(f < 180) H.cu_k = B[r % 30 % 5];
    else if(r % 60 >= 45) H.cu_k = A[r % 60 % 5];
    else if(r % 60 >= 30) H.cu_k -= (H.cu_k - 1) * .02f;
    else H.cu_k += .02f;
    if(H.cu_k > 1.6f) H.cu_k = 1.6f;
}

void hud_step(const hud_state_t *s) {
"""),
 (UC, "    if(x == 0 && y == 0) { x = 420; y = 250; }\n", "    if(H.cu && s->cust_near) { cust_draw(t); return; }\n    if(x == 0 && y == 0) { x = 420; y = 250; }\n"),
 (UC, "static void draw_cust(const hud_state_t *s) {", """static void cust_draw(int t) {                  /* 0x981C0 の後半: 数字の左 = x+15,40,65 (1桁は28) - 幅/2 */
    static const uint16_t S[10] = { S_SMALL0, S_SMALL1, S_SMALL2, S_SMALL3, S_SMALL4, S_SMALL5, S_SMALL6, S_SMALL7, S_SMALL8, S_SMALL9 };
    int d[3], n = 0; float x = H.cu_x, y = H.cu_y - 10 - 16 * H.cu_k; x = x < -5 ? -5 : x > 545 ? 545 : x; y = y < 40 ? 40 : y > 430 ? 430 : y;
    if(t >= 100) d[n++] = t / 100;
    if(t >= 10) d[n++] = t / 10 % 10;
    d[n++] = t % 10;
    for(int i = 0; i < n; i++) {
        const ui_spr_t *g = &SPR[S[d[i]]]; float l = floorf(x + (float)(n == 1 ? 28 : 15 + 25 * i) - (float)g->w * .5f);
        if(H.cu_f < 1) spr_to(S[d[i]], H.cu_old, l, floorf(y), g->w * H.cu_k, g->h * H.cu_k, WHITE);
        spr_to(S[d[i]], H.cu_b, l, floorf(y), g->w * H.cu_k, g->h * H.cu_k, fade(WHITE, H.cu_f));
    }
}
static void draw_cust(const hud_state_t *s) {"""),
 (V, "    hs.cust_x = 320.0f + FOCAL * dot(d, rgt) / f; hs.cust_y = 240.0f - FOCAL * dot(d, upv) / f;\n", """    hs.cust_x = 320.0f + FOCAL * dot(d, rgt) / f; hs.cust_y = 240.0f - FOCAL * dot(d, upv) / f;
    if(cx_now >= 0) hs.cust_on = 0;                             /* 0x9835B: not in Crazy X */
    if((hs.cust_near = have_pass && pas.have_head) != 0) for(int k = 0; k < 2; k++) {        /* the remaining time floats beside the customer's head */
        for(int i = 0; i < 3; i++) d[i] = (k ? pas.head : pas.hip)[i] - eye[i];
        f = dot(d, fwd); if(f < 1.0f) f = 1.0f;
        *(k ? &hs.cust_x : &hs.cust_hx) = 320.0f + FOCAL * dot(d, rgt) / f; *(k ? &hs.cust_y : &hs.cust_hy) = 240.0f - FOCAL * dot(d, upv) / f;
    }
"""),
 (V, "    drive_hold(!go.can_drive);\n", "    if(cx_now < 0 && go.phase == GP_CARRY && go.ride % 60 == 1 && go.ride > 60 && go.ride <= game.slow && go.time >= 600) sound_play(0x30016);       /* 0x98290: the customer's seconds */\n    drive_hold(!go.can_drive);\n")]
I["tips"] = [
 (GH, "    int combo, tip_now, tip_combo;", "    int tip_kind, tip_level;      /* tip_now の技 0 すり抜け 1 ジャンプ 2 ドリフト (0x553C0 の第1引数)、段階 (コインの色) */\n    int combo, tip_now, tip_combo;"),
 (GC, "static void tip(Game *g, GameOut *o, int level) {", "static void tip(Game *g, GameOut *o, int kind, int level) {"),
 (GC, "o->tip_combo = g->combo;\n", "o->tip_combo = g->combo; o->tip_kind = kind; o->tip_level = level;\n"),
 (GC, "tip(g, o, g->air_lv)", "tip(g, o, 1, g->air_lv)"), (GC, "tip(g, o, g->drift_lv)", "tip(g, o, 2, g->drift_lv)"), (GC, "tip(g, o, (int)(in->near_miss", "tip(g, o, 0, (int)(in->near_miss"),
 (UH, "    int   rating;  ", "    int   tip_level, tip_count;     /* 技の段階 (コインの色: 1 銅 2 銀 3以上 金)、乗っている人数 (コインの数。Crazy X は 0 = 言葉だけ、0x55407) */\n    int   rating;  "),
 (UC, "struct { int t, cents; float x, y, vx, vy; } coin[4]; int ncoin;", "struct { int t, cents, level, n; float x, y, vy; } coin[8]; int ncoin, tip_last;"),
 (UC, "for(int i = 0; i < 4; i++) { H.coin[i].t = -1; H.dest[i] = -1; }", "H.tip_last = 99; for(int i = 0; i < 8; i++) H.coin[i].t = -1; for(int i = 0; i < 4; i++) H.dest[i] = -1;"),
 (UC, "        H.tip_t = 0; H.slide = 100; H.tip_kind = s->tip_kind;", "        H.word = s->tip_kind == H.tip_last ? 0 : 100; H.tip_last = s->tip_kind;        /* 言葉は前と違う技の時だけ滑って入る (0x2BB164) */\n        H.tip_t = 0; H.slide = 100; H.tip_kind = s->tip_kind;"),
 (UC, "tip_cents; float slide;", "tip_cents; float slide, word;"),
 (UC, "        int k = H.ncoin++ & 3; H.coin[k].t = 0; H.coin[k].cents = clampi(s->tip, 0, 99999); H.coin[k].x = 306; H.coin[k].y = 480; H.coin[k].vy = -11.5f - (float)k * .6f;\n",
"""        for(int i = 0, n = clampi(s->tip_count, 0, 4); i < n; i++) {                   /* 0x53540: 1人に1枚 */
            int k = H.ncoin++ & 7; H.coin[k].t = 0; H.coin[k].cents = clampi(s->tip, 0, 99999); H.coin[k].level = s->tip_level; H.coin[k].n = i ? 0 : n;
            H.coin[k].x = 320 - (float)((n - 1) * 5 + i * 10); H.coin[k].y = 240 + 8 * (float)i; H.coin[k].vy = 12 + (float)(H.ncoin * 5 & 7) * .2f;
        }
"""),
 (UC, "H.slide *= .7f; if(++H.tip_t >= 84) H.tip_t = -1; }", "H.slide *= .7f; H.word *= .7f; if(++H.tip_t >= 84) { H.tip_t = -1; H.tip_last = 99; } }"),
 (UC, "    for(int i = 0; i < 4; i++) if(H.coin[i].t >= 0) { H.coin[i].t++; H.coin[i].y += H.coin[i].vy; H.coin[i].vy += .4f; if(H.coin[i].y > 500) H.coin[i].t = -1; }\n",
"    for(int i = 0; i < 8; i++) if(H.coin[i].t >= 0) { H.coin[i].t++; H.coin[i].vy -= .5f; H.coin[i].x += 5; H.coin[i].y -= H.coin[i].vy; if((H.coin[i].vy < 0 && H.coin[i].y > 100) || H.coin[i].t > 90) H.coin[i].t = -1; }\n"),
 (UC, """    for(int i = 0; i < 4; i++) if(H.coin[i].t >= 0) {           /* コイン (0x53540)。軌道は近似 */
        float k = fcos((float)H.coin[i].t * .2f); int c = H.coin[i].cents;
        spr_rot(S_COIN, 0, H.coin[i].x, H.coin[i].y, SPR[S_COIN].w * (.15f + .85f * fabsf(k)), SPR[S_COIN].h, 0, WHITE);
        snprintf(b, sizeof(b), "$%d.%02d", c / 100, c % 100); text_i(F_5, 320, H.coin[i].y - 12, UI_LEFT, 1, 0, 0xfff0a000, 0xffffff00, b);
    }
""", """    static const uint32_t metal[3] = { 0xffffb24c, 0xffe5e5e5, 0xffffff7f };        /* 銅 銀 金 */
    for(int i = 0; i < 8; i++) if(H.coin[i].t >= 0) {           /* コイン (0x53540) */
        float k = fcos((float)((int)(H.coin[i].vy * H.coin[i].vy) << 11 & 0xffff) * TURN), z = .75f + .025f * (float)H.coin[i].t; int c = H.coin[i].cents, l = H.coin[i].level;
        if(z > 1.2f) z = 1.2f;
        spr_rot(S_COIN, 0, 320 + (H.coin[i].x - 320) * 1.538f, 240 + (H.coin[i].y - 240) * 1.538f, SPR[S_COIN].w * z * (.15f + .85f * fabsf(k)), SPR[S_COIN].h * z, 0, metal[l <= 1 ? 0 : l == 2 ? 1 : 2]);
        if(!H.coin[i].n) continue;
        float y = (H.coin[i].y - 140) * .5f + 140;
        int m = snprintf(b, sizeof(b), "$%d.%d", c / 100, c % 100);            /* 元のまま: 1ドルちょうどは $1.0 */
        if(H.coin[i].n > 1) snprintf(b + m, sizeof(b) - (size_t)m, " x%d", H.coin[i].n);
        text_i(F_5, 320, y, UI_LEFT, 1, 0, 0xffffff00, 0xffa0a000, b);
    }
"""),
 (UC, "a = H.tip_t >= 80 ? (84 - H.tip_t) * .25f : 1; int x = (int)H.slide;", "a = H.tip_t >= 80 ? (84 - H.tip_t) * .25f : 1; int x = (int)H.slide, w = (int)H.word;"),
 (UC, "text_i(F_5, 525 + x, 120, UI_CENTER,", "text_i(F_5, 525 + w, 120, UI_CENTER,"),
 (UC, 'UI_LEFT, 1, 0, fade(0xfff0a000, a), fade(0xffffff00, a), "COMBO");', 'UI_LEFT, 1, 0, fade(0xfff0f000, a), fade(0xfff0f0f0, a), "COMBO");'),
 (UC, "text_i(F_14, 564 + x, 146, UI_RIGHT, 1, 0, fade(0xfff0a000, a), fade(0xffffff00, a), b);", "text_i(F_14, 564 + x, 146, UI_RIGHT, 1, 0, fade(0xfff0f000, a), fade(0xfff0f0f0, a), b);"),
 (V, "hs.combo = go.tip_combo; hs.tip_kind = -1;", "hs.combo = go.tip_combo; hs.tip_kind = go.tip_now > 0 ? go.tip_kind : -1; hs.tip_level = go.tip_level; hs.tip_count = cx_now >= 0 ? 0 : go.aboard;")]

I["tips"] += [
 (XC, "static void tip(CxGame *g, GameOut *o, int level) {", "static void tip(CxGame *g, GameOut *o, int kind, int level) {"), (XC, "o->tip_combo = g->combo; SND(o, 0x40009);", "o->tip_combo = g->combo; o->tip_kind = kind; o->tip_level = level; SND(o, 0x40009);"),
 (XC, "tip(g, o, g->air_lv)", "tip(g, o, 1, g->air_lv)"), (XC, "tip(g, o, g->drift_lv)", "tip(g, o, 2, g->drift_lv)"), (XC, "tip(g, o, (int)(in->near_miss", "tip(g, o, 0, (int)(in->near_miss")]
I["stages"] = [     # 専用コースの客の人物。0x5A6F0 は遊び方を見ずに 0x99190 で人を作る
 (XH, "const CxStage *cx_stage(int i); ", "void cx_game(const CxGame *g, Game *v);                         /* 専用コースの客を pasStep に渡すための Game (使われる欄だけ) */\nconst CxStage *cx_stage(int i); "),
 (XC, "/* ================= 時計 574c0 57550", """void cx_game(const CxGame *g, Game *v) {
    const CxStage *s = g->s; int i;
    v->d.cust[0] = v->d.cust[1] = &xcust[s->cust0]; v->d.dest = &xdest[s->dest0]; v->cfg.variant = 0;
    v->cust = g->cust; v->cstate = g->cstate; v->party = 1; v->cur = 0; v->alive[0] = 0; v->clock_mode = g->clock_mode; v->slow = v->fast = 0;
    v->cdest[0] = (int8_t)(g->cust >= 0 ? xcust[s->cust0 + g->cust].dest[0][0] : 0);
    for (i = 0; i < s->ncust && i < 8; i++) v->slot[i] = g->slot[i] & 15;
}

/* ================= 時計 574c0 57550"""),
 (V, "    if(cx_now < 0 && have_game && !rp && pass_open()) cfg.ext_anim = 1;", "    if((cx_now < 0 || (cx_own() && cx_stage(cx_now)->ncust > 0)) && have_game && !rp && pass_open()) cfg.ext_anim = 1;"),
 (V, "nv, map, nm, play.city, play.driver, seed++,", "nv, map, nm, cx_own() ? 2 : play.city, play.driver, seed++,        /* the customers of the stages are SMALL APPLE's */\n                                                                   "),
 (V, "cx.state, cx.why, cx.elapsed); }\n", "cx.state, cx.why, cx.elapsed);\n        if(have_pass) { cx_game(&cxg, &game); pass_step(&d, &in); done[0] = in.board_done; done[1] = in.alight_done; } }\n")]
I["tips"] += [(UC, '"Crazy Finish!" }; char b[16];', '"Crazy Finish!" }; char b[32];')]
def apply(root, items):
    old, new, bad = {}, {}, []
    for it in items:
        for f, a, b in I[it]:
            if f not in new: old[f] = new[f] = open(os.path.join(root, f), encoding="utf-8", newline="").read().replace("\r\n", "\n")
            s = new[f]
            if a == "+": new[f] = s.rstrip("\n") + b
            elif a == " " + OBJ:                      # the first place is the OBJS line
                if a not in s: bad.append((it, f, a))
                new[f] = s.replace(a, b, 1)
            elif s.count(a) != 1: bad.append((it, f, s.count(a), a[:90]))
            else: new[f] = s.replace(a, b)
    return old, new, bad
def diff(old, new): return "".join("".join(difflib.unified_diff(old[f].splitlines(1), new[f].splitlines(1), "a/" + f, "b/" + f)) for f in sorted(new))
if __name__ == "__main__":
    a = sys.argv[1:]; root = a[a.index("--root") + 1]; out = a[a.index("--out") + 1]; items = [x for x in a if x in I]; old, new, bad = apply(root, items)
    if bad: sys.exit("not found or not unique:\n" + "\n".join(map(str, bad)))
    for f, s in new.items(): p = os.path.join(out, f); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w", encoding="utf-8", newline="\n").write(s)
    os.makedirs(os.path.join(out, "diffs"), exist_ok=True)
    for it in items: o, n, _ = apply(root, [it]); open(os.path.join(out, "diffs", it + ".diff"), "w", encoding="utf-8", newline="\n").write(diff(o, n))
    print("ok", items, sorted(new))
