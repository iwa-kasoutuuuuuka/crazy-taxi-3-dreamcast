/* part of tools/sides_port.c: the effects around the car. Wheel w[i] stands at fx.w[i]; tells from which wheels the white smoke of a drift comes */
#include "fx.c"
void s_drift(int heading, int yaw, float o[4]) {
    fx_car_t c; memset(&c, 0, sizeof c); memset(o, 0, 16); float g = (float)heading * TURN, y = (float)yaw * TURN;
    c.speed = 6; c.vel[0] = 6 * sinf(g); c.vel[2] = 6 * cosf(g); c.heading = heading; c.yaw = yaw; c.rot[1][1] = 1; c.rot[0][0] = c.rot[2][2] = cosf(y); c.rot[0][2] = -sinf(y); c.rot[2][0] = sinf(y);
    for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) c.w[i].pos[k] = (i & 1 ? -7.f : 7.f) * c.rot[0][k] + (i < 2 ? 15.f : -15.f) * c.rot[2][k];
    fx_quality(2); fx_reset();
    for (int n = 0; n < 12; n++) {
        for (int i = 0; i < npart; i++) if (part[i].kind == K_DRIFT) part[i].life = 1;
        fx_step(&c);
        for (int i = 0; i < npart; i++) if (part[i].kind == K_DRIFT && part[i].life == part[i].life0) {
            int best = 0; float bd = 1e9f; for (int j = 0; j < 4; j++) { float dx = part[i].pos[0] - c.w[j].pos[0], dz = part[i].pos[2] - c.w[j].pos[2], d = dx * dx + dz * dz; if (d < bd) { bd = d; best = j; } }
            o[best]++;
        }
    }
}
/* the arrow above the destination: d = where it points, roll in 65536ths; o = its axes */
void s_goal(const float *d, float roll, float o[9]) {
    static const float none[1][4][3]; const float at[3] = { 0, 0, 0 }, white[3] = { 1, 1, 1 };
    fx_arrow(none, 1, at, d, roll * TURN, 1, white); memcpy(o, arrow.m, 36);
}
