/* bot.h - only the soak test (-DSOAK, PC): a driver who gets there. Included by steps.h; the calls are taken over with ld --wrap, src/ knows nothing of it.
 *   bot= botmax= botwait=   see botgo.h
 *   turn=1    the car turns round where it is: against the arrow, as soon as there is one; most of the four seconds until THE WRONG WAY ! count as over
 *   lid=N     the lid is open for N seconds (disc.c is empty on the PC): the message, START = the console's menu
 *   hear=1    the log has a line HEAR for lines of the announcer, long lines, songs, volumes and the silence of the pause, RUMBLE for the vibration, ROUND for the rules of a round, SIGN for the warnings (2 = THE WRONG WAY !) */
#undef printf
#define printf host_printf                              /* so that "log" finds the lines */
static int bot_turn, hear;
static void (*lid_show)(const char *), (*lid_leave)(void);
static int bot_set(const char *s) {
    if(!strncmp(s, "lid=", 4)) { lid_until = clk + kv(s); return 1; }
    if(!strncmp(s, "turn=", 5)) bot_turn = (int)kv(s); else if(!strncmp(s, "hear=", 5)) hear = (int)kv(s); else return botgo_set(s);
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
static void bot_round(const GameIn *in, const GameOut *o, int *wrong) {
    { static int was; if(o->hint != was) HEAR("SIGN %d\n", was = o->hint); }
    if(bot_turn == 2 && *wrong) { *wrong = 220; bot_turn = 0; }
    if(bot_turn != 1 || o->dest < 0) return;
    float a = o->arrow_yaw / 10430.378f; bot_turn = 2; memcpy(bot_to, in->pos, 12); bot_to[1] += 1; bot_ahead[0] = -sinf(a); bot_ahead[1] = 0; bot_ahead[2] = -cosf(a); bot_ask = 1;
}
