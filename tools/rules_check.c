/* rules_check.py 用: game_ref.c の中だけで使う arrow() を外から1回ずつ呼ぶ */
#include "../src/reference/game_ref.c"
static Game G;
void arrow_set(int straight, int yaw) { memset(&G, 0, sizeof G); G.straight = straight; G.arrow = (uint16_t)yaw; }
int arrow_straight(void) { return G.straight; }
int arrow_step(const float *pos, const float *to, int key) {
    static GameOut o; GDest d; GameIn in; memset(&d, 0, sizeof d); memset(&in, 0, sizeof in); cp3(in.pos, pos); in.arrow_key = (uint8_t)key; d.c[0] = to[0]; d.c[1] = to[1]; d.c[2] = to[2];
    arrow(&G, &in, &o, &d, 0, 1000.f);
    return o.arrow_yaw;
}
