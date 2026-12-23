/* bot.h - only the soak test (-DSOAK, PC): a driver who gets there. Included by steps.h; the calls are taken over with ld --wrap, src/ knows nothing of it.
 *   bot=N     the car is put next to a waiting customer (party of N, 0 = any number) and, once he sits, after botwait= seconds of driving, into the place he wants to go to; again and again. -1 = off
 *             In Crazy X: the customers of the stage, the places of 3-B and S-S, the check points of 3-A.   The game counts each jump as a fall out of the world (drive_step returns 1), a cut in the recording
 *   botmax=N  stops after N places (then the round goes on without him)
 *   turn=1    the car turns round where it is: against the arrow, as soon as there is one; most of the four seconds until THE WRONG WAY ! count as over
 *   lid=N     the lid is open for N seconds (disc.c is empty on the PC): the message, START = the console's menu
 *   hear=1    the log has a line HEAR for lines of the announcer, long lines, songs, volumes and the silence of the pause, RUMBLE for the vibration, ROUND for the rules of a round, SIGN for the warnings (2 = THE WRONG WAY !) */
#undef printf
#define printf host_printf                              /* so that "log" finds the lines */
static int bot = -1, bot_quiet, bot_turn, bot_max = 1 << 30, bot_n, bot_car, bot_ask, bot_t, hear; static double bot_wait = 5; static float bot_to[3], bot_ahead[3] = { 0, 0, 1 };
static double lid_until; static void (*lid_show)(const char *), (*lid_leave)(void);
static int bot_set(const char *s) {
    if(!strncmp(s, "lid=", 4)) { lid_until = clk + kv(s); return 1; }
    if(!strncmp(s, "turn=", 5)) bot_turn = (int)kv(s); else if(!strncmp(s, "bot=", 4)) { bot = (int)kv(s); bot_n = bot_t = 0; } else if(!strncmp(s, "botmax=", 7)) bot_max = (int)kv(s); else if(!strncmp(s, "botwait=", 8)) bot_wait = kv(s); else if(!strncmp(s, "hear=", 5)) hear = (int)kv(s); else return 0;
    return 1;
}
/* as disc.c, without the drive */
void host_disc_init(void (*show)(const char *), void (*leave)(void)) { lid_show = show; lid_leave = leave; }
int host_disc_lost(void) { return clk < lid_until; }
void host_disc_wait(void) {
    int up = 0; printf("LID open\n");
    while(clk < lid_until) { lid_show("NO DISC. PUT IT BACK   START:SYSTEM MENU"); host_pad(0); if(!(pad[0].buttons & CONT_START)) up = 1; else if(up) lid_leave(); }
    printf("LID closed\n"); lid_show(NULL);
}
#define HEAR(...) do { if(hear) printf(__VA_ARGS__); } while(0)
int host_say(unsigned id) { HEAR("HEAR say %x\n", id); return 0; }
void host_long(unsigned id) { HEAR("HEAR long %x\n", id); }
void host_go(void) { HEAR("HEAR go\n"); }
void host_city(int c, int s) { HEAR("HEAR city %d songs %d\n", c, s); }
void host_volume(int m, int e, int v) { static int a = -1, b = -1, d = -1; if(a != m || b != e || d != v) HEAR("HEAR volume %d %d %d\n", a = m, b = e, d = v); }
void host_mute(int on) { static int was; if(on != was) HEAR("HEAR mute %d\n", was = on); }
void __real_rumble_on(int); extern void (*rumble_out)(uint32_t, int, int); static int rumble_n;
static void rumble_seen(uint32_t raw, int level, int sum) { (void)raw; (void)sum; if(level) rumble_n++; }
void __wrap_rumble_on(int v) { static int was = -1; if(was != v || rumble_n) HEAR("RUMBLE on %d, %d commands before\n", v, rumble_n); was = v; rumble_n = 0; rumble_out = rumble_seen; __real_rumble_on(v); }
static int level_was[4]; void __real_drive_traffic_level(const int *);
void __wrap_drive_traffic_level(const int *v) { memcpy(level_was, v, sizeof level_was); __real_drive_traffic_level(v); }
static void round_line(const char *w, const GameCfg *c, int t) { HEAR("ROUND %s driver %d day %d time %d difficulty %d traffic %d %d %d %d\n", w, c->driver, c->variant, t / 60, c->difficulty, level_was[0], level_was[1], level_was[2], level_was[3]); bot_n = bot_ask = bot_t = 0; }
int __real_game_init(Game *, const void *, const GameCfg *, const float *); int __real_cx_init(CxGame *, int, const GameCfg *);
int __wrap_game_init(Game *g, const void *gam, const GameCfg *c, const float *s) { int e = __real_game_init(g, gam, c, s); if(!e) round_line("city", c, g->time); return e; }
int __wrap_cx_init(CxGame *g, int i, const GameCfg *c) { int e = __real_cx_init(g, i, c); if(!e) round_line(g->s->name, c, g->time); return e; }
void __real_prog_pad(int, int, int, int, int, ProgPad *);
void __wrap_prog_pad(int r, int l, int a, int b, int y, ProgPad *p) {
    static int was = -1; __real_prog_pad(r, l, a, b, y, p); int n = (p->accel > 30) | (p->brake > 30) << 1 | (!!p->gear_d) << 2 | (!!p->gear_r) << 3 | (!!p->hop) << 4;
    if(n != was && n) HEAR("PAD%s%s%s%s%s\n", n & 1 ? " gas" : "", n & 2 ? " brake" : "", n & 4 ? " D" : "", n & 8 ? " R" : "", n & 16 ? " hop" : ""); was = n;
}
void __real_drive_start(int, const float *, const float *);
void __wrap_drive_start(int car, const float *p, const float *a) { bot_car = car; memcpy(bot_ahead, a, 12); __real_drive_start(car, p, a); }
/* before the next step of the car: 1 = it was put somewhere */
static int bot_jump(void) { if(!bot_ask) return 0; bot_ask = 0; bot_t = 0; __real_drive_start(bot_car, bot_to, bot_ahead); return !bot_quiet; }
/* the first place around p with level ground under the whole car; asked for the same p again: the next one */
static void bot_go(const char *w, const float *p) {
    static float was[3]; static int nth; float y, q; int k = 0, left;
    nth = memcmp(was, p, 12) ? 0 : nth + 1; memcpy(was, p, 12); left = nth; memcpy(bot_to, p, 12);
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
static void bot_round(const GameIn *in, const GameOut *o, int *wrong) {
    { static int was; if(o->hint != was) HEAR("SIGN %d\n", was = o->hint); }
    if(bot_turn == 2 && *wrong) { *wrong = 220; bot_turn = 0; }
    if(bot_turn != 1 || o->dest < 0) return;
    float a = o->arrow_yaw / 10430.378f; bot_turn = 2; memcpy(bot_to, in->pos, 12); bot_to[1] += 1; bot_ahead[0] = -sinf(a); bot_ahead[1] = 0; bot_ahead[2] = -cosf(a); bot_ask = 1;
}
static void bot_city(Game *g, const GameIn *in, const GameOut *o) {
    bot_quiet = 0; bot_round(in, o, &g->wrong);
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
