/* stage_sound.c with the real rules and objects of a stage and a car that drives into everything. Built by cx_sound_test.sh in the directory of a finished sim.sh run */
#include <kos.h>
#include <math.h>
#include "audio.h"
#include "drive.h"
#include "crazyx_ref.h"
#include "stage_sound.h"
aud_bank *sim_engine; static float P[3], V[3]; extern double sim_clock(void); void sim_picture(void); void sim_finish(void);
void drive_pose(float p[3], float r[3][3]) { memcpy(p, P, 12); memset(r, 0, 36); r[0][0] = r[1][1] = r[2][2] = 1; }
static int ground(void *u, const float p[3], float tol, float *y, float n[3]) { (void)u; (void)p; (void)tol; *y = 0; n[0] = n[2] = 0; n[1] = 1; return 1; }
static unsigned sweep(void *u, float p[3], float d[3], float r) { (void)u; (void)p; (void)d; (void)r; return 0; }
int viewer_main(void) {
    static CxGame g; static CxObjs ob; CxOut x = {0}; GameOut o; GameIn in; CxCar c; GameCfg cfg; drive_info_t d; const CxWorld w = { NULL, ground, sweep };
    int st = atoi(getenv("STAGE")), n = 0, last = -1, pause = 0; memset(&d, 0, sizeof d); game_cfg_default(&cfg);
    if(aud_init()) return 1;
    stage_sound_load(st); printf("TEST stage %d, sound RAM free %u\n", st, snd_mem_available());
    cx_init(&g, cx_by_stage(st), &cfg); cx_bind(&g, &ob, &w, NULL, 5);
    for(int f = 0; f < 60 * 75; f++) {
        float to[3] = { 0, 0, -20000 }, best = 1e30f, l;
        for(int i = 0; i < ob.n; i++) { CxObj *q = &ob.o[i]; float a = q->p[0] - P[0], b = q->p[1] - P[1], e = q->p[2] - P[2], k = a * a + b * b + e * e; if(!q->state && q->kind != 4 && q->kind < 9 && q->kind != 6 && k < best) { best = k; memcpy(to, q->p, 12); } }
        if(st == 7) { to[0] = 0; to[1] = 75; to[2] = f / 120 & 1 ? 700 : -500; }
        for(int i = 0; i < 3; i++) V[i] = to[i] - P[i];
        l = sqrtf(V[0] * V[0] + V[1] * V[1] + V[2] * V[2]) + 1e-3f; for(int i = 0; i < 3; i++) V[i] *= (l > 14 ? 14 : l) / l;
        if(g.phase == 0) memset(V, 0, 12);
        pause = f > 1200 && f < 1320;
        if(!pause) {
            for(int i = 0; i < 3; i++) P[i] += V[i];
            memset(&in, 0, sizeof in); memcpy(in.pos, P, 12); in.on_ground = 1; in.speed = 14; memset(&c, 0, sizeof c); memcpy(c.pos, P, 12); memcpy(c.vel, V, 12);
            if(st == 17 && f % 200 > 190) cx_pin(&g, (f / 200 * 10 + f % 10) % 70);
            cx_step2(&g, &in, &c, &o, &x); stage_sound_step(&g, &x, &o); n++;
            if(x.state != last) printf("TEST %.2f state %d why %d value %d left %d\n", sim_clock(), last = x.state, x.why, x.value, x.left);
            for(int i = 0; i < o.nsound; i++) if(o.sound[i] >> 24 == 3) printf("TEST %.2f sound %x left %d value %d\n", sim_clock(), o.sound[i], x.left, x.value);
        }
        if(f & 1) { aud_update(); stage_sound_frame(pause ? NULL : &d); sim_picture(); pvr_wait_ready(); }
        if((x.state == CX_CLEAR || x.state == CX_FAIL) && x.frames > 400) break;
    }
    stage_sound_stop(); stage_sound_load(-1); printf("TEST end, sound RAM free %u\n", snd_mem_available()); aud_update(); pvr_wait_ready(); sim_finish(); exit(0);
}
