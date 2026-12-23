/* PC test of passenger.c, voice.c, passenger_ref.c with the real game rules, ground and files. usage: pass_test ROOT CITY SEED FRAMES [bad|vram=N] [DUMP]
 * The taxi is moved by a simple script. bad = files fail, arrive cut or damaged, inputs are random. Build and run: tools/dc/pass_test.sh */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "passenger.h"
#include "voice.h"
#include "col2.h"

static uint32_t rs; static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static float frnd(void) { return (float)(rnd() & 0xFFFF) / 65536.f; }
static char root[400]; static int bad, frame, err;
#define CHECK(c, ...) do { if (!(c) && err++ < 10) { printf("NG frame %d: ", frame); printf(__VA_ARGS__); printf("\n"); } } while (0)
static void *slurp(const char *dir, const char *f, size_t *n) { char s[600]; FILE *h; void *p; snprintf(s, sizeof s, "%s/%s/%s", root, dir, f); if (!(h = fopen(s, "rb"))) { printf("no %s\n", s); exit(1); } fseek(h, 0, SEEK_END); *n = (size_t)ftell(h); rewind(h); p = aligned_alloc(32, (*n + 63) & ~(size_t)31); if (fread(p, 1, *n, h) != *n) exit(1); fclose(h); return p; }

/* ---- sound stubs: three places in sound RAM, real tables and lengths */
struct aud_bank { uint8_t *b; uint32_t n; }; static struct { aud_bank *b; uint32_t id; int busy; } vs[3]; static struct { int end, slot; uint32_t id; } vh[4096]; static int nh = 1, played, vio, vbytes, sstep; int aud_effects = 255;
static const uint32_t *ent(aud_bank *b, uint32_t id) { uint32_t i; for (i = 0; i < b->n; i++) { const uint32_t *e = (const uint32_t *)(void *)(b->b + 32 + 32 * i); if (e[0] == id) return e; } return NULL; }
int aud_vox_load(aud_bank *b, uint32_t id) { int i, k; const uint32_t *e = ent(b, id); if (!e) { if (!bad) printf("line %x is not in the file\n", (unsigned)id), err++; return -1; } if (bad && rnd() % 5 == 0) return -1; for (i = 0; i < 3; i++) if (vs[i].b == b && vs[i].id == id) return 0; for (k = 0; k < 3; k++) { i = (sstep + k) % 3; if (vs[i].busy <= frame) { vs[i].b = b; vs[i].id = id; sstep = i + 1; vio++; vbytes += (int)e[2]; return 0; } } return -1; }
int aud_vox_there(const aud_bank *b, uint32_t id) { int i; for (i = 0; i < 3; i++) if (vs[i].b == b && vs[i].id == id) return 1; return 0; }
int aud_vox_kept(const aud_bank *b, uint32_t id) { (void)b; (void)id; return 0; }
int aud_play(aud_bank *b, uint32_t id, int vol, int pan, int pitch, int fl) { int i; const uint32_t *e; (void)pitch; (void)fl; CHECK(vol >= 0 && vol <= 510 && pan >= 0 && pan <= 255, "volume %d pan %d", vol, pan); if (!b) return 0; for (i = 0; i < 3; i++) if (vs[i].b == b && vs[i].id == id) { e = ent(b, id); if (nh > 4000) nh = 1; vh[nh].end = frame + (int)(e[3] * 60 / e[5]) + 1; vh[nh].slot = i; vh[nh].id = id; vs[i].busy = vh[nh].end; played++; return nh++; } return 0; }
int aud_playing(int h) { return h > 0 && h < 4096 && vh[h].end > frame; }
void aud_stop(int h) { if (aud_playing(h)) { vh[h].end = frame; vs[vh[h].slot].busy = frame; } }
void aud_volume(int h, int v) { (void)h; CHECK(v >= 0 && v <= 510, "volume %d", v); } void aud_pan(int h, int v) { (void)h; CHECK(v >= 0 && v <= 255, "pan %d", v); }
void aud_pitch(int h, int p) { (void)h; (void)p; } void aud_rate(int h, uint32_t q) { (void)h; (void)q; }

/* ---- disc: about 12x speed, one file at a time */
static struct { char name[24]; void *dst; uint32_t max; int due; } rq; static int files, filebytes; static Pas *P; static uint8_t *VR; static uint32_t VN; static int upl;
static int load(void *u, const char *f, void *dst, uint32_t max) { (void)u; CHECK(!rq.due, "two reads at once"); if (rnd() % 8 == 0) return 0; snprintf(rq.name, sizeof rq.name, "%s", f); rq.dst = dst; rq.max = max; rq.due = frame + 12 + (int)(rnd() % 20); return 1; }
static void disc(void) {
    char s[600]; FILE *h; uint32_t n = 0; if (!rq.due || frame < rq.due) return; rq.due = 0;
    snprintf(s, sizeof s, "%s/build/data/pass/%s", root, rq.name); if ((h = fopen(s, "rb"))) { fseek(h, 0, SEEK_END); n = (uint32_t)ftell(h); rewind(h); CHECK(n <= rq.max, "%s: %u bytes, room for %u", rq.name, n, rq.max); if (n > rq.max) n = 0; if (fread(rq.dst, 1, n, h) != n) n = 0; fclose(h); } else { CHECK(0, "no %s", s); }
    files++; filebytes += (int)n; if (bad && rnd() % 4 == 0) { if (rnd() & 1) n = n ? rnd() % n : 0; else { int i; for (i = 0; n && i < 6; i++) ((uint8_t *)rq.dst)[rnd() % (rnd() & 1 ? 2000 : n)] = (uint8_t)rnd(); } }
    pasLoaded(P, n);
}
static void texture(void *u, uint32_t v, const void *src, uint32_t n) { (void)u; CHECK(!(v & 31) && !(n & 31) && !((uintptr_t)src & 31) && v >= 0x100000 && v + n <= 0x100000 + VN, "texture %x + %x", v, n); if (v >= 0x100000 && v + n <= 0x100000 + VN) memcpy(VR + v - 0x100000, src, n); upl++; }

static int finite12(const float *m) { int i; for (i = 0; i < 12; i++) if (!(fabsf(m[i]) < 1e6f)) return 0; return 1; }
static FILE *dump; static int dumped[16];
static void shot(int kind, int most, const PgCar *c, const Game *g, const char *t) {
    int i, j, k; if (!dump || dumped[kind] >= most || P->st_hidden || !P->ndraw) return; dumped[kind]++;
    fprintf(dump, "F %s %d %d\nC", t, frame, g->party); for (i = 0; i < 12; i++) fprintf(dump, " %.5g", c->m[i / 3][i % 3]); fprintf(dump, "\n");
    for (i = 0; i < P->ndraw; i++) for (j = 0; j < P->draw[i].n; j++) { ct_mtx m; ct_part_matrix(&P->draw[i].part[j], m); fprintf(dump, "M %.8s %d", P->draw[i].model->name, (int)(P->draw[i].part[j].dir - P->draw[i].model->ch.dir)); for (k = 0; k < 12; k++) fprintf(dump, " %.7g", m[k / 3][k % 3]); fprintf(dump, "\n"); }
}
int main(int ac, char **av) {
    static const char *CN[3] = { "ac", "lv", "sa" }; static Game g; static GameOut o; static GameIn in; static Pas pas; static Voice vo; static Col2 col; GameCfg cfg; PasIo io = { 0, load, texture }; PgCar car; aud_bank bk[2];
    size_t n, nm; char f[64]; int city = atoi(av[2]), frames = atoi(av[4]), i, k, seed = atoi(av[3]), drv, goal = -1, park = 0, ndest = 0, nboard = 0, nflee = 0, nal[3] = { 0 }, seen = 0, hid = 0, maxp = 0, ppl = 0, pics = 0, tips = 0, wait_b = 0, max_b = 0, max_a = 0, riding = 0, badrun, phase0 = 0; uint32_t vmax = 0, rmax = 0; double hid8 = 0; void *map, *cl, *cache; uint8_t *ram; float yaw = 0, sp = 0, pos[3], start[3] = { 0 };
    (void)ac; snprintf(root, sizeof root, "%s", av[1]); rs = (uint32_t)seed * 77 + 1; for (i = 5; i < ac; i++) { if (!strcmp(av[i], "bad")) bad = 1; else if (!strncmp(av[i], "vram=", 5)) VN = (uint32_t)atoi(av[i] + 5); else dump = fopen(av[i], "w"); }
    badrun = bad; if (!VN) VN = PAS_VRAM_USUAL; VR = malloc(VN); ram = aligned_alloc(32, PAS_RAM); memset(ram, 0x5A, PAS_RAM); P = &pas; drv = seed % 12;
    snprintf(f, sizeof f, "%s.gam", CN[city]); { void *gm = slurp("build/data", f, &n); game_cfg_default(&cfg); cfg.ext_anim = 1; cfg.variant = seed & 1; cfg.seed = (uint32_t)seed; { const GCust *c; GameData d; game_data(&d, gm); c = d.cust[cfg.variant] + rnd() % (uint32_t)d.h->ncust[cfg.variant]; memcpy(start, c->pos, 12); start[0] += 120; } CHECK(!game_init(&g, gm, &cfg, start), "game_init"); }
    snprintf(f, sizeof f, "%s.cl2", CN[city]); cl = slurp("build/data", f, &n); cache = malloc(col2_cache_size(cl, 16)); CHECK(col2_open(&col, cl, n, cache, col2_cache_size(cl, 16)) == 1, "col2_open");
    map = slurp("build/data/chars", "chars.map", &nm); bk[0].b = slurp("build/data/pass", "pass.vox", &n); bk[1].b = slurp("build/data/audio", vo_driver_file[drv], &n); for (i = 0; i < 2; i++) bk[i].n = ((uint32_t *)(void *)bk[i].b)[1];
    CHECK(!pasInit(&pas, &io, ram, 0x100000, VN, map, nm, city, drv, (uint32_t)seed, prpGroundCol2, NULL, &col), "pasInit"); vo_init(&vo, &bk[0], &bk[1]); memcpy(pos, start, 12); memset(&in, 0, sizeof in); game_step(&g, &in, &o);
    for (frame = 1; frame < frames; frame++) {
        float t[3], d = 0, want = 0, eye[3], fw[3]; int have = 0; PrpVec q, nn; float y; uint32_t hit = 0;
        /* the driver: to the nearest customer, then to the goal; every fifth ride waits until the customer runs away; now and then somewhere else */
        if (o.dest >= 0 && o.aboard > 0) { memcpy(t, o.dest_pos, 12); have = 1; if (seed % 3 == 1 && nboard % 3 == 2) { t[0] += 700; } }
        else if (g.cust < 0) { float b = 1e9f; for (i = 0; i < o.near_n; i++) if (o.near_[i].state == 1 && o.near_[i].dist < b) { b = o.near_[i].dist; memcpy(t, o.near_[i].pos, 12); have = 1; } }
        if (have) { float dx = t[0] - pos[0], dz = t[2] - pos[2], a; d = sqrtf(dx * dx + dz * dz); a = atan2f(dx, dz) - yaw; while (a > 3.14159f) a -= 6.28318f; while (a < -3.14159f) a += 6.28318f; yaw += a * .08f; want = d > (o.aboard ? 25.f : 45.f) ? (d > 200 ? 4.f : .4f + d * .015f) : 0; if (!o.aboard && d < 300 && park < 400 && d > 170) { want = 0; park++; } if (fabsf(a) > 1.f) want *= .3f;
            if (d > 1100) { pos[0] = t[0] - 500; pos[2] = t[2] - 60; } if (o.aboard && g.ride < 60 && !(seed % 3 == 1 && nboard % 3 == 2)) { pos[0] = t[0]; pos[2] = t[2]; want = 0; } pos[1] = t[1]; } 
        else if (g.cust < 0) { want = 3; yaw += .01f; }
        if (o.aboard > 0 && have && d < 260 && ((nboard + nal[0] + nal[1] + nal[2]) % 3 == 1 ? g.ride > g.slow - 5 : (nboard + nal[0] + nal[1] + nal[2]) % 3 == 2 ? g.ride > g.fast - 5 : 0)) want = 0;
        if (!o.can_drive) want = 0; sp += (want - sp) * (want < sp ? .12f : .04f); if (want == 0 && sp < .1f) sp = 0; if (g.cust < 0 && have && d < 150) ; else if (d < 300 && have) ; else park = 0;
        if (rnd() % 300 == 0 && sp > 1) { hit = 1u << (rnd() % 32); sp *= .4f; }
        pos[0] += sinf(yaw) * sp; pos[2] += cosf(yaw) * sp; q.x = pos[0]; q.y = pos[1] + 5; q.z = pos[2]; if (prpGroundCol2(&col, &q, 18, &y, &nn) > 0) pos[1] = y + 4;
        if (bad && rnd() % 500 == 0) { yaw = frnd() * 1000; sp = frnd() * 90 - 30; } if (bad && rnd() % 900 == 0) for (k = 0; k < 3; k++) pos[k] += (frnd() - .5f) * 3000;
        memset(&car, 0, sizeof car); car.m[0][0] = cosf(yaw); car.m[0][2] = -sinf(yaw); car.m[1][1] = 1; car.m[2][0] = sinf(yaw); car.m[2][2] = cosf(yaw); memcpy(car.m[3], pos, 12); car.m[3][1] -= 2.3f; memcpy(car.pos, pos, 12); memcpy(car.foot, pos, 12); car.foot[1] -= 4;
        car.yaw = (int)(fmodf(yaw, 6.2831853f) * 10430.378f); car.speed = sp; car.hit = hit; car.ride = o.ride; car.slow = g.slow; car.playing = g.clock_mode == 1; car.driver_talks = (uint8_t)vo_driver_busy(&vo); car.pass_talks = (uint8_t)vo_pass_busy(&vo);
        memcpy(in.pos, pos, 12); in.speed = sp; in.velocity = fabsf(sp); in.yaw = in.heading = car.yaw; in.on_ground = 1; in.crash = hit != 0; in.near_miss = o.aboard && rnd() % 200 == 0 ? 1.f : 0;
        game_step(&g, &in, &o); if (o.tip_now > 0) tips++; if (g.phase == 2 || o.phase == GP_RESULT) { if (!phase0) phase0 = frame; g.time = 3600; g.phase = 1; g.result = 0; g.clock_mode = 1; }
        if (g.cust >= 0 && g.cust != goal) nboard++; goal = g.cust; if (o.rating >= 0) nal[o.rating]++, ndest++; if (o.rating == -2) nflee++;
        disc(); pasStep(&pas, &car, &g, &o, &in); vo_events(&vo, &pas.w); for (i = 0; i < o.nsound; i++) vo_game(&vo, o.sound[i]);
        vo_frame(&vo, 1, car.pos, (const float (*)[3])car.m, o.aboard > 0); if (vo_wants(&vo) && rnd() % 6 == 0) vo_io(&vo);
        if (g.cust >= 0 && g.cstate == 1) { if (++wait_b > max_b) max_b = wait_b; } else wait_b = 0; if (g.cust >= 0 && g.cstate == 4) { if (++riding > max_a) max_a = riding; } else riding = 0;
        for (i = 0; i < PAS_GROUPS; i++) if (pas.grp[i].use) for (k = 0; k < pas.grp[i].g.first; k++) { const PgPose *p = &pas.grp[i].g.p[k].pose; if (p->shown && !p->motion) { static int z; if (z++ < 3) printf("motion 0: frame %d state %d sub %d of %d count %d, use %d, next %X blend %.2f time %.1f, in car %d type %d fl %X\n", frame, pas.grp[i].g.state, pas.grp[i].g.p[k].sub, k, pas.grp[i].g.count, pas.grp[i].use, (unsigned)p->next, p->blend, p->time, p->in_car, p->type, (unsigned)pas.grp[i].g.p[k].fl); } if (p->shown) CHECK(finite12(p->root[0]) && p->time >= 0 && p->time < 2000 && p->blend >= 0 && p->blend <= 1.001f, "pose of group %d person %d", i, k); }
        if (frame % 2) continue;
        fw[0] = car.m[2][0]; fw[1] = 0; fw[2] = car.m[2][2]; for (k = 0; k < 3; k++) eye[k] = pos[k] - fw[k] * 45; eye[1] += 15; { uint32_t ms = pas.st_miss; pasPose(&pas, eye, fw); if (!badrun && pas.st_miss != ms && pas.mot_state[0] == 2 && pas.mot_state[1] == 2 && pas.mot_state[2] >= 2) { static uint32_t K[40]; static int nk; for (k = 0; k < nk && K[k] != pas.miss_id; k++) ; if (k == nk && nk < 40) { K[nk++] = pas.miss_id; printf("motion %X (frames %d) is in no loaded set; kind %d type %d\n", (unsigned)pas.miss_id, pgFrames(city, pas.miss_id), pas.ride_kind, pas.ride_type); } } } pics++; ppl += pas.ndraw; if (pas.ndraw > maxp) maxp = pas.ndraw; hid += pas.st_hidden; seen += pas.ndraw + pas.st_hidden;
        if (pas.cur && pas.cur->use == 2 && pas.st_hidden) hid8++;
        for (i = 0; i < pas.ndraw; i++) { const PasDraw *w = &pas.draw[i]; for (k = 0; k < w->n; k++) { ct_mtx m; ct_part_matrix(&w->part[k], m); if (!badrun) CHECK(finite12(m[0]), "part %d of %s", k, w->model->name); } }
        { uint32_t r = 0, v = 0; int a, b; for (a = 0; a < PAS_MODELS; a++) if (pas.model[a].state == 2) { r += pas.model[a].ram_n; v += pas.model[a].vram_n; for (b = 0; b < a; b++) if (pas.model[b].state == 2) CHECK(pas.model[a].vram >= pas.model[b].vram + pas.model[b].vram_n || pas.model[b].vram >= pas.model[a].vram + pas.model[a].vram_n, "two models share VRAM"); } if (r > rmax) rmax = r; if (v > vmax) vmax = v; }
        if (dump) { const PasGroup *c = pas.cur; if (!c && o.near_n && pas.ndraw >= 1 && d < 170) shot(0, 3, &car, &g, "wait"); if (c && c->g.state == PG_BOARDING && c->g.timer < 400) shot(1 + (c->g.count > 1), 3, &car, &g, "board"); if (c && c->g.state == PG_RIDING && sp > 2) shot(3 + (c->g.count > 1), 3, &car, &g, "ride"); if (c && c->g.state == PG_ALIGHTING && frame % 40 == 0) shot(5, 4, &car, &g, "alight"); if (c && c->g.state == PG_ANGRY) shot(6, 2, &car, &g, "angry"); }
    }
    CHECK(max_b < 900 && max_a < 900, "the game had to wait %d / %d frames", max_b, max_a); if (!badrun) CHECK(!pas.st_fail, "%u files failed", pas.st_fail);
    printf("%s seed %d%s: rides %d, let out slow/normal/speedy %d/%d/%d, fled %d, tips %d | longest boarding %d, letting out %d | files %d, %d KB | figures RAM max %u VRAM max %u, thrown out %u | people drawn max %d mean %.2f, not loaded %.1f%%, pictures with the ride incomplete %.0f of %d, motions missing %u | lines %d (late %u, failed %u, queue full %u), %d KB | NG %d\n", CN[city], seed, badrun ? " bad" : "", nboard, nal[0], nal[1], nal[2], nflee, tips, max_b, max_a, files, filebytes / 1024, rmax, vmax, pas.st_evict, maxp, (double)ppl / pics, 100. * hid / (seen ? seen : 1), hid8, pics, pas.st_miss, played, vo.st_late, vo.st_missing, vo.st_full, vbytes / 1024, err);
    if (dump) fclose(dump); return err != 0;
}
