/* for region_check.py */
#include <string.h>
#include "game_ref.h"
#include "peds_ref.h"
static Peds p; static Game g; static int ground(void *u, const PrpVec *q, float t, float *y, PrpVec *n) { (void)u; (void)q; (void)t; (void)y; (void)n; return -1; }
static int at(const float q[3]) { PrpVec v = { q[0], q[1], q[2] }; return pedsRegionAt(&p, &v); }
static int seen(int r) { return pedsSeen(&p, r); }
int rc_open(const void *t, int n, const void *gam, int v) { GameCfg c; float z[3] = { 0 }; game_cfg_default(&c); c.variant = v; if (!pedsInit(&p, t, (size_t)n, ground, 0) || game_init(&g, gam, &c, z)) return 0; game_regions(&g, at, seen); return 1; }
int rc_count(void) { return g.d.h->ncust[g.cfg.variant]; }
int rc_region(int i) { return g.region[i]; }
void rc_at(const float q[3]) { GameIn in; GameOut o; PrpVec v = { q[0], q[1], q[2] }; memset(&in, 0, sizeof in); memcpy(in.pos, q, 12); in.speed = 9; memset(g.slot, 0, sizeof g.slot); pedsRegion(&p, &v); for (int i = 0; i < 2; i++) game_step(&g, &in, &o); }
int rc_shown(int i) { return (g.slot[i] & 7) == 1; }
