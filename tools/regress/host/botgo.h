/* botgo.h - a driver who gets there: customers, fares and places without good driving. Regression check (arguments in runs.txt, "set bot=0" in a script) and soak test. Included by steps.h; the calls are taken over with ld --wrap, src/ knows nothing of it.
 *   bot=N     the car is put next to a waiting customer (party of N, 0 = any number) and, once he sits, after botwait= seconds of driving, into the place he wants to go to; again and again. -1 = off
 *             In Crazy X: the customers of the stage, the places of 3-B and S-S, the check points of 3-A.   The game counts each jump as a fall out of the world (drive_step returns 1), a cut in the recording
 *   scan=D    in a city: the car is put on every street of the arrow data, each D units (10 = 1 m), along the street and against it, for scanhold= steps (45) each; the clock stands. scanat=K/N: only the K-th of N parts (from 0). Ends the program
 *   botmax=N  stops after N places (then the round goes on without him) */
static int bot = -1, bot_quiet, bot_max = 1 << 30, bot_n, bot_car, bot_ask, bot_t; static double bot_wait = 5; static float bot_to[3], bot_ahead[3] = { 0, 0, 1 };
static float put_at[5]; static int put_on;
static double scan_d; static int scan_hold = 45, scan_k, scan_n = 1;
static int botgo_set(const char *s) {
    if(!strncmp(s, "put=", 4)) return put_on = sscanf(s + 4, "%f,%f,%f,%f,%f", put_at, put_at + 1, put_at + 2, put_at + 3, put_at + 4) == 5;
    if(!strncmp(s, "scan=", 5)) { scan_d = kv(s); return 1; } if(!strncmp(s, "scanhold=", 9)) { scan_hold = (int)kv(s); return 1; } if(!strncmp(s, "scanat=", 7)) { sscanf(s + 7, "%d/%d", &scan_k, &scan_n); return 1; }
    if(!strncmp(s, "bot=", 4)) { bot = (int)kv(s); bot_n = bot_t = 0; } else if(!strncmp(s, "botmax=", 7)) bot_max = (int)kv(s); else if(!strncmp(s, "botwait=", 8)) bot_wait = kv(s); else return 0;
    return 1;
}
#ifdef SOAK
#include "bot.h"
#else
static int bot_set(const char *s) { return botgo_set(s); }
#define bot_round(i, o, w) ((void)0)
#endif
#ifdef AGAIN
#define ROUND_BEGINS() (memset(bot_was, 0, sizeof bot_was), bot_n = bot_t = bot_ask = 0, ag_open())
static float bot_was[3];
#else
#define ROUND_BEGINS() ((void)0)
#endif
void __real_drive_start(int, const float *, const float *);
void __wrap_drive_start(int car, const float *p, const float *a) { if(put_on) { put_on = 0; bot_to[0] = put_at[0]; bot_to[1] = put_at[1]; bot_to[2] = put_at[2]; bot_ahead[0] = put_at[3]; bot_ahead[1] = 0; bot_ahead[2] = put_at[4]; __real_drive_start(car, bot_to, bot_ahead); return; } bot_car = car; memcpy(bot_ahead, a, 12); ROUND_BEGINS(); __real_drive_start(car, p, a); }
/* before the next step of the car: 1 = it was put somewhere */
static int bot_jump(void) { if(!bot_ask) return 0; bot_ask = 0; bot_t = 0; __real_drive_start(bot_car, bot_to, bot_ahead); return !bot_quiet; }
/* the first place around p with level ground under the whole car; asked for the same p again: the next one */
static float bot_was[3]; static int bot_nth;
static void bot_go(const char *w, const float *p) {
    float y, q; int k = 0, left;
    bot_nth = memcmp(bot_was, p, 12) ? 0 : bot_nth + 1; memcpy(bot_was, p, 12); left = bot_nth; memcpy(bot_to, p, 12);
    for(k = 0; k < 41; k++) {
        float r = (float)((k + 7) / 8) * 18, t = (float)(k & 7) * .7854f, x = p[0] + r * sinf(t), z = p[2] + r * cosf(t); int ok = drive_ground(x, p[1] + 5, z, &y) && fabsf(y - p[1]) < 35;
        for(int i = 0; ok && i < 4; i++) ok = drive_ground(x + (i & 1 ? 18 : -18), y + 5, z + (i & 2 ? 18 : -18), &q) && fabsf(q - y) < 4;
        if(ok && !left--) { bot_to[0] = x; bot_to[1] = y; bot_to[2] = z; break; }
    }
    bot_ask = 1; bot_to[1] += 1; printf("BOT %s %.0f %.0f %.0f%s\n", w, bot_to[0], bot_to[1], bot_to[2], k == 41 ? " (no level ground)" : "");
}
static float bot_far(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
/* in front of the customer, on the side of the road */
static void bot_cust(const GCust *c, const float *road) {
    float k = (c->D[0] - 2000.0f) * 5.88235307e-5f, p[3], d; k = k < 0 ? 0 : k > 1 ? 1 : k; memcpy(p, c->pos, 12);
    if(road && (d = sqrtf(bot_far(road, p))) > 1) for(int i = 0; i < 3; i += 2) p[i] += (road[i] - p[i]) / d * (80 - 48 * k) * .6f;
    bot_go("customer", p);
}
static int bot_scan(Game *g) {                         /* the next stop; 0 = all seen */
    static int l, i, back, nth = -1; static float at; const GameData *d = &g->d;
    for(; l < d->h->nline; l++, i = 0, at = 0) for(; i + 1 < d->line[l].n; i++, at = 0) {
        const float *a = d->point[d->line[l].first + i], *b = a + 3; const float s = sqrtf(bot_far(a, b));
        for(; at < s; back = 0, at += (float)scan_d) for(; back < 2; ) {
            back++; if(++nth % scan_n != scan_k) continue;
            const float t = at / s, k = back == 1 ? 1 / s : -1 / s; for(int j = 0; j < 3; j++) { bot_to[j] = a[j] + (b[j] - a[j]) * t; bot_ahead[j] = j == 1 ? 0 : (b[j] - a[j]) * k; }
            float y; if(drive_ground(bot_to[0], bot_to[1] + 50, bot_to[2], &y)) bot_to[1] = y; bot_to[1] += 1; bot_ask = 1; return 1;
        }
    }
    printf("SCAN done, %d stops in all parts\n", nth + 1); return 0;
}
static void bot_city(Game *g, const GameIn *in, const GameOut *o) {
    if(scan_d > 0) { static int n; extern int host_left; host_left = 60; bot_quiet = 1; if(o->phase != GP_COUNTDOWN && n++ % scan_hold == 0 && !bot_scan(g)) finish(0); return; }
    bot_quiet = 0; if(o->phase == GP_COUNTDOWN) bot_n = bot_ask = bot_t = 0;       /* a new round */
    bot_round(in, o, &g->wrong);
    if(bot < 0 || o->phase == GP_COUNTDOWN || o->phase >= GP_OVER || bot_n >= bot_max) return;
    bot_t++;
    if(o->phase == GP_CRUISE && bot_t > 120 && bot_t % 120 == 1) {      /* he comes back if nobody got in */
        const GCust *C = g->d.cust[g->cfg.variant]; int n = g->d.h->ncust[g->cfg.variant], best = -1, line, at; float bd = 1e30f;
        int s = g->slot_frame / 600 % 3;
        for(int i = 0; i < n; i++) if((g->slot[i] & 7) < 2 && (bot ? C[i].nd[s] == bot : C[i].nd[s])) { float d = bot_far(C[i].pos, in->pos); if(d < bd) bd = d, best = i; }
        if(best < 0) { printf("BOT nobody\n"); return; }
        game_nearest(&g->d, C[best].pos, &line, &at); bot_cust(&C[best], line >= 0 ? g->d.point[g->d.line[line].first + at] : NULL);
    }
    if(o->phase == GP_CARRY && o->dest >= 0 && !o->inside && bot_t > bot_wait * 60) { bot_n++; bot_go("place", o->dest_pos); }
}
static void bot_stage(CxGame *g, const GameIn *in, const GameOut *o, const CxOut *x) {
    static Game v; (void)in; bot_quiet = g->s->axis == 2;       /* there a fall ends the stage */
    if(x->state == CX_RUN) bot_round(in, o, &g->wrong);
    if(bot < 0 || x->state != CX_RUN || bot_n >= bot_max) return;
    bot_t++; int now = bot_t > bot_wait * 60; cx_game(g, &v);
    if(g->s->rule == CXR_CHECK) { int i = 0; while(i < 6 && g->sector[i] >= 0) i++; if(now) { bot_n++; bot_go("check point", v.d.dest[(i + 1) % 7].c); } }
    else if(g->s->rule == CXR_TOUR || g->s->rule == CXR_FREE) { if(x->hold != 2 && o->dest >= 0 && !o->inside && now) { bot_n++; bot_go("place", o->dest_pos); } }
    else if(o->phase == GP_CARRY) { if(o->dest >= 0 && !o->inside && now) { bot_n++; bot_go("place", o->dest_pos); } }
    else if(o->phase == GP_CRUISE && bot_t % 120 == 60) for(int i = 0; i < g->s->ncust; i++) if(g->slot[i] < 2) { bot_go("customer", v.d.cust[0][i].pos); break; }
}
