/* passenger.c - see passenger.h and docs/PASSENGER.md */
#include <math.h>
#include <string.h>
#include "passenger.h"
#include "pass_hold.h"

#define FAR_ON 600.f                    /* groups farther than this are not made; the game removes customers at 750 */
#define FAR_DRAW 550.f
#define KEEP 3                          /* frames a texture may still be on its way to the screen */
#define SIT 0x4BA50u                    /* standing still: in pw.mot */

static float dist2(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
static uint32_t up32(uint32_t n) { return (n + 31) & ~31u; }

int pasInit(Pas *p, const PasIo *io, void *ram, uintptr_t vram, uint32_t vram_n, const void *map, size_t map_n, int city, int taxi, uint32_t seed, PrpGround ground, PgRay ray, void *user) {
    float seat[6][3]; int i;
    memset(p, 0, sizeof *p);
    if (!ram || (uintptr_t)ram & 31 || vram & 31 || !map || city < 0 || city > 2 || taxi < 0 || taxi > 11) return 1;
    p->io = *io; p->ram = ram; p->vram = (uint32_t)vram; p->vram_n = vram_n & ~31u; p->map = map; p->map_n = map_n; p->city = city; p->driver = taxi;
    for (i = 0; i < 6; i++) { ct_mtx m; ct_passenger_seat(taxi, i, m); memcpy(seat[i], m[3], 12); }
    pgInit(&p->w, city, ct_person(taxi), seed, (const float (*)[3])seat, ground, ray, user);
    for (i = 0; i < PAS_GROUPS; i++) p->grp[i].idx = -1;
    return 0;
}

/* ---- figure files. Name: cNN, or cNNa..d when the four people of a party differ (the variant is the place in the party, 0x99620) */
static void figName(char *s, int type, int c) { int k = 0; s[k++] = 'c'; if (type > 99) s[k++] = (char)('0' + type / 100); s[k++] = (char)('0' + type / 10 % 10); s[k++] = (char)('0' + type % 10); if (c) s[k++] = (char)c; s[k] = 0; }
static const ct_figure *figOf(const Pas *p, int type, int who) {
    char s[8]; const ct_figure *f; int i;
    figName(s, type, 0); if ((f = ct_figure_find(p->map, p->map_n, s)) != NULL) return f;
    for (i = 0; i < 4; i++) { figName(s, type, 'a' + i); if ((f = ct_figure_find(p->map, p->map_n, s)) != NULL && f->variants >> (who & 3) & 1) return f; }
    return NULL;
}
static PasModel *modelOf(Pas *p, const ct_figure *f) { int i; for (i = 0; i < PAS_MODELS; i++) if (p->model[i].state && p->model[i].fig == f) return &p->model[i]; return NULL; }

/* first gap of n bytes in a block; the models are its only users. field 0 = RAM, 1 = VRAM */
static uint32_t gap(const Pas *p, int field, uint32_t n, uint32_t size) {
    uint32_t at = 0; int i, again;
    do for (again = i = 0; i < PAS_MODELS; i++) {
        const PasModel *m = &p->model[i]; uint32_t a = field ? m->vram : m->ram, b = a + (field ? m->vram_n : m->ram_n);
        if (m->state == 2 && at < b && a < at + n) { at = b; again = 1; }
    } while (again);
    return at + n <= size ? at : 0xFFFFFFFFu;
}
static int idle(const Pas *p, const PasModel *m) { return m->state != 1 && (!m->state || p->frame - m->used > KEEP); }
static PasModel *oldest(Pas *p) { PasModel *r = NULL; int i; for (i = 0; i < PAS_MODELS; i++) { PasModel *m = &p->model[i]; if (m->state == 2 && idle(p, m) && (!r || m->used < r->used)) r = m; } return r; }

/* a model to its place, in the middle of a drive: whole cache lines, and those of the target are not read from memory first (movca.l), which was half of 1 ms */
static void linesTo(void *to, const void *from, uint32_t n) {
#ifdef __sh__
    if (!(((uintptr_t)to | (uintptr_t)from | n) & 31)) {
        typedef uint32_t __attribute__((may_alias)) W; W *d = to; const W *s = from;
        for (; n; n -= 32, s += 8, d += 8) {
            uint32_t b = s[1], c = s[2], e = s[3], f = s[4], g = s[5], h = s[6], i = s[7]; register uint32_t a __asm__("r0") = s[0];
            __asm__ volatile("movca.l %1,@%2" : "=m"(*(W (*)[8])d) : "z"(a), "r"(d));      /* all 8 words: what is in the line is lost, so no store below may move up over it */
            d[1] = b; d[2] = c; d[3] = e; d[4] = f; d[5] = g; d[6] = h; d[7] = i;
        }
        return;
    }
#endif
    memcpy(to, from, n);
}
static int modelIn(Pas *p, PasModel *m, uint32_t size) {
    uint8_t *f = p->ram + PAS_RAM_WAIT + PAS_RAM_RIDE + PAS_RAM_GEOM; const ctpk_header_t *h = (const void *)f; const ctpk_texture_t *t; uint32_t i, vn = 0, a, b, geo;
    if (size < sizeof *h || h->magic != CTPK_MAGIC || h->version != CTPK_VERSION) return 0;
    geo = h->file_size; if (geo > size || geo & 31 || geo != h->texture_data_offset || h->texture_count > PAS_TEX || (h->texture_dir_offset | h->chunk_dir_offset) & 3 || h->texture_dir_offset > geo || h->texture_count * sizeof *t > geo - h->texture_dir_offset) return 0;
    t = (const void *)(f + h->texture_dir_offset);
    for (i = 0; i < h->texture_count; i++) { if (t[i].offset & 31 || t[i].offset > size - geo || up32(t[i].size) > size - geo - t[i].offset || t[i].size > size) return 0; vn += up32(t[i].size); }
    if (p->tour.on && vn < PAS_SLOT) vn = PAS_SLOT;
    if (geo > PAS_RAM_GEOM || vn > p->vram_n) return 0;
    for (;;) {
        PasModel *o; a = gap(p, 0, geo, PAS_RAM_GEOM); b = gap(p, 1, vn, p->vram_n); if (a != 0xFFFFFFFFu && b != 0xFFFFFFFFu) break;
        if (!(o = oldest(p))) { p->full = 1; return -1; }
        o->state = 0; p->st_evict++;
    }
    { uint8_t *g = p->ram + PAS_RAM_WAIT + PAS_RAM_RIDE + a; linesTo(g, f, geo); m->tex = (const void *)(g + h->texture_dir_offset); if (ct_char_open(&m->ch, m->fig, g, geo) <= 0) return 0; }
    m->ram = a; m->ram_n = geo; m->vram = b; m->vram_n = vn;
    for (i = 0; i < h->texture_count; i++) { uint32_t n = up32(t[i].size), v = p->vram + b; m->addr[i] = (void *)(uintptr_t)v; p->io.texture(p->io.user, v, f + geo + t[i].offset, n); b += n; }
    return 1;
}

static uint32_t rideSize(const Pas *p) { return p->mot[1].count ? up32(((const ct_mot_header *)(const void *)p->mot[1].base)->size) : 0; }
void pasLoaded(Pas *p, uint32_t bytes) {
    int j = p->job; p->job = 0; if (!j || bytes > p->job_max) bytes = 0;
    if (!j) return;
    if (!bytes && p->again++ < 5) { if (j <= 3) p->mot_state[j - 1] = 0; else p->model[j - 4].state = 0; return; }     /* read error: ask again */
    if (j <= 3) {
        const uint8_t *at = p->ram; if (j > 1) at += PAS_RAM_WAIT; if (j > 2) at += rideSize(p);
        p->mot_state[j - 1] = bytes && ct_motions_open(&p->mot[j - 1], at, bytes) ? 2 : 3; if (p->mot_state[j - 1] == 3) { p->mot[j - 1].count = 0; if (p->again++ < 5) p->mot_state[j - 1] = 0; else p->st_fail++; } else p->again = 0;
        return;
    }
    p->again = 0;
    { PasModel *m = &p->model[j - 4]; int r = bytes ? modelIn(p, m, bytes) : 0; if (r < 0 && m->fig >= HOLD && m->fig < HOLD + sizeof HOLD / sizeof *HOLD) { p->full = 0; r = 0; p->st_fail--; }       /* no room for a thing: do without it (state 3 = not asked again), the people matter more */ m->state = r > 0 ? 2 : r ? 0 : 3; if (!r) p->st_fail++; }
}

static int ask(Pas *p, int job, const char *file, void *dst, uint32_t max) { p->job = job; p->job_max = max; if (p->io.load(p->io.user, file, dst, max)) return 1; p->job = 0; return 0; }

/* what goes with a group beside its people: the things of its type while it rides, the diving mask on the sea bed (0x97910) */
static const ct_figure *extra(const PasGroup *q, int i) {
    if (i == 0) { int t = q->g.p[0].type - 60; return q->use == 2 && t >= 0 && t < 47 && HOLD_OF[t] != 255 ? &HOLD[HOLD_OF[t]] : NULL; }
    for (i = 0; i < q->g.first; i++) if (q->g.p[i].fl & 0x1000) return &HOLD[HOLD_HEAD];
    return NULL;
}
static void wantModels(Pas *p, PasGroup *q) {
    int i, more = q == p->cur && p->tour.on ? 3 : 0; char fn[16];
    for (i = 0; i < q->g.first + 2 + more; i++) {
        const PasTour *t = &p->tour; int x = i - q->g.first - 2; const ct_figure *f = i < q->g.first ? q->fig[i] : x < 0 ? extra(q, i - q->g.first) : x == 0 ? (t->show_man ? t->fig : NULL) : x == 1 ? t->things : t->show_out ? t->fig_out : NULL; PasModel *m; int k; if (!f) continue;
        if ((m = modelOf(p, f)) != NULL) { m->used = p->frame; continue; }
        if (p->job) continue;
        for (m = NULL, k = 0; k < PAS_MODELS && !m; k++) if (!p->model[k].state) m = &p->model[k];
        for (k = 0; k < PAS_MODELS && !m; k++) if (p->model[k].state == 3 && idle(p, &p->model[k])) m = &p->model[k];
        if (!m) { if (!(m = oldest(p))) { if (i < q->g.first) p->full = 1; continue; } p->st_evict++; }
        memset(m, 0, sizeof *m); m->fig = f; m->type = (int16_t)q->g.p[i < q->g.first ? i : 0].type; memcpy(m->name, f->pack, 8); m->used = p->frame;
        memcpy(fn, f->pack, 8); fn[8] = 0; strcat(fn, ".pak"); m->state = 1;
        if (!ask(p, 4 + (int)(m - p->model), fn, p->ram + PAS_RAM_WAIT + PAS_RAM_RIDE + PAS_RAM_GEOM, PAS_RAM_READ)) m->state = 0;
    }
}

static void drop(Pas *p, PasGroup *q) { if (p->w.aboard == &q->g) p->w.aboard = NULL; if (p->cur == q) p->cur = NULL; q->use = 0; q->idx = -1; q->want = 0; }
static void requests(Pas *p) {
    PasGroup *q[PAS_GROUPS], *t; int n = 0, i, j; char fn[12];
    if (!p->job && !p->mot_state[0]) { p->mot_state[0] = 1; if (!ask(p, 1, "pw.mot", p->ram, PAS_RAM_WAIT)) p->mot_state[0] = 0; }
    if (p->cur && p->cur->want) {           /* the ride: ps for one person, pg and gNN for a party */
        int ty = p->cur->g.p[0].type;
        if (p->mot_state[1] != 1 && p->mot_state[2] != 1 && (p->ride_kind != p->cur->want || (p->cur->want == 2 && ty != p->ride_type))) {
            if (p->ride_kind != p->cur->want) { p->mot_state[1] = 0; p->mot[1].count = 0; }
            p->mot_state[2] = p->tour.on || (p->cur->want == 2 && ty >= 60 && ty <= 106) ? 0 : 3; p->mot[2].count = 0; p->ride_kind = p->cur->want; p->ride_type = ty;
        }
        if (!p->job && !p->mot_state[1]) { p->mot_state[1] = 1; if (!ask(p, 2, p->ride_kind == 1 ? "ps.mot" : "pg.mot", p->ram + PAS_RAM_WAIT, PAS_RAM_RIDE)) p->mot_state[1] = 0; }
        if (!p->job && p->mot_state[1] == 2 && !p->mot_state[2]) {
            uint32_t o = rideSize(p); figName(fn, p->tour.on ? p->tour.man.type : ty, 0); fn[0] = p->tour.on ? 's' : 'g'; strcat(fn, ".mot");
            p->mot_state[2] = 1; if (!ask(p, 3, fn, p->ram + PAS_RAM_WAIT + o, PAS_RAM_RIDE - o)) p->mot_state[2] = 0;
        }
    }
    for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use) q[n++] = &p->grp[i];
    for (i = 1; i < n; i++) for (j = i; j > 0 && (q[j] == p->cur || (q[j - 1] != p->cur && q[j]->dist < q[j - 1]->dist)); j--) { t = q[j]; q[j] = q[j - 1]; q[j - 1] = t; }
    if (p->full) {                          /* no room: the last group in the order gives way, and no new one comes for two seconds */
        p->full = 0; p->hold = 120; if (n && q[n - 1] != p->cur) drop(p, q[--n]);
    }
    for (i = 0; i < n; i++) wantModels(p, q[i]);
}

/* ---- which groups exist */
static PasGroup *place(Pas *p, const Game *g, int idx, float d, int force) {
    const GCust *c = &g->d.cust[g->cfg.variant][idx]; PasGroup *q = NULL, *far = NULL; int i, s = g->slot[idx] >> 4 & 3; if (s > 2) s = 0;
    for (i = 0; i < PAS_GROUPS && !q; i++) if (!p->grp[i].use) q = &p->grp[i];
    if (!q) {
        for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use == 1 && (!far || p->grp[i].dist > far->dist)) far = &p->grp[i];
        if (far && (force || far->dist > d + 60.f)) q = far;
        else if (force) for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use == 3) q = &p->grp[i];
        if (!q) return NULL;
        drop(p, q);
    }
    pgPlace(&p->w, &q->g, 45 + c->type, force ? g->party : c->nd[s], c->pos, 1); for (i = 0; i < PG_PARTY; i++) q->fig[i] = figOf(p, q->g.p[i].type, i);
    q->idx = idx; q->slot = s; q->use = 1; q->dist = d; q->seen = 1; return q;
}
static const ct_motions *setOf(Pas *p, uint32_t id, const ct_motion **m);
static void props(Pas *p) {                 /* 0x975C0: a thing lives as long as its motion */
    const PgWorld *w = &p->w; int i, k; const ct_motion *m; uint32_t miss = p->miss_id;
    for (k = 0; k < PAS_HOLD; k++) if (p->prop[k].on && (!setOf(p, p->prop[k].motion, &m) || ++p->prop[k].t >= m->frames)) p->prop[k].on = 0;
    for (i = 0; i < w->nev; i++) if (w->ev[i].op == PG_EV_PROP) for (k = 0; k < PAS_HOLD; k++) if (!p->prop[k].on) {
        PasProp *o = &p->prop[k]; o->motion = w->ev[i].id; o->object = w->ev[i].id2 & 0xFFFFFF; o->kind = w->ev[i].slot; o->t = 0; o->on = 1; memcpy(o->at, w->ev[i].at, sizeof o->at); break; }
    p->miss_id = miss; if (p->cur && p->cur->use == 2) p->held = extra(p->cur, 0);
}
static PasGroup *byIdx(Pas *p, int idx) { int i; for (i = 0; i < PAS_GROUPS; i++) if ((p->grp[i].use == 1 || p->grp[i].use == 2) && p->grp[i].idx == idx) return &p->grp[i]; return NULL; }

void pasStep(Pas *p, const PgCar *car, const Game *g, const GameOut *o, GameIn *in) {
    PgWorld *w = &p->w; int i, k, best = -1; float bd = FAR_ON; PasGroup *q;
    p->frame++; if (p->hold) p->hold--; pgFrame(w, car); in->board_done = in->alight_done = 0;
    for (i = 0; i < PAS_GROUPS; i++) p->grp[i].seen = 0;
    for (i = 0; i < o->near_n; i++) {
        const GNear *a = &o->near_[i]; if ((q = byIdx(p, a->idx)) != NULL) { q->seen = 1; q->dist = a->dist; }
        else if (a->state == 1 && a->dist < bd) { bd = a->dist; best = a->idx; }
    }
    for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use == 1 && !p->grp[i].seen && p->grp[i].idx != g->cust) drop(p, &p->grp[i]);
    /* boarding */
    if (g->cust >= 0 && g->cstate == 1 && (!p->cur || p->cur->idx != g->cust || p->cur->use != 2)) {
        if ((q = p->cur) != NULL) { q->use = 3; p->cur = NULL; }
        if (!(q = byIdx(p, g->cust))) q = place(p, g, g->cust, 0, 1);
        if (w->aboard && (!q || w->aboard != &q->g)) for (i = 0; i < PAS_GROUPS; i++) if (w->aboard == &p->grp[i].g) drop(p, &p->grp[i]);
        if (q) { q->use = 2; q->want = q->g.count > 1 ? 2 : 1; q->dist = 0; p->cur = q; pgBoard(w, &q->g, g->cdest[g->cur & 3]); }
        for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use == 3 && p->ride_kind != (q ? q->want : 0)) drop(p, &p->grp[i]);     /* their motions go */
        p->watch = 0;
    } else if (best >= 0 && !p->hold) place(p, g, best, bd, 0);
    q = p->cur;
    if (q && q->use == 2) {
        if (o->rating >= 0 && g->cstate == 4) {
            float d = 1e30f; int next = -1;
            for (k = 0; k < g->party && k < 4; k++) if (g->alive[k]) { const float *c = g->d.dest[g->cdest[k]].c; float e = dist2(c, car->pos); if (e < d) { d = e; next = g->cdest[k]; } }
            pgAlight(w, &q->g, o->rating, g->cdest[g->cur & 3], next); p->watch = 0;
        } else if (o->rating == -2) { pgFlee(w, &q->g); p->watch = 0; }
        if (o->tip_now > 0) pgTip(w, o->tip_combo > 0 ? o->tip_now / (o->tip_combo * 25) - 1 : 0, o->tip_combo);
    }
    for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use) {
        q = &p->grp[i]; pgStep(w, &q->g); if (q->use > 1) q->dist = sqrtf(dist2(q->g.p[q->g.who[0]].hip, car->pos));
        if (q->use == 3 && (!pgWalking(&q->g) || q->dist > FAR_ON)) drop(p, q);
    }
    props(p);
    /* answers for the game */
    q = p->cur; p->watch++;
    if (g->cust >= 0 && (g->cstate == 1 || g->cstate == 3 || g->cstate == 4)) {
        int done = q && q->use == 2 ? q->g.done : 1; if (p->watch > 900) done = 1;       /* never hold the game up */
        if (g->cstate == 1) in->board_done = (uint8_t)(done && p->watch > 1); else in->alight_done = (uint8_t)(done && p->watch > 1);
    } else if (g->cust < 0 && q && q->use == 2) { q->use = 3; p->cur = NULL; if (w->aboard == &q->g) w->aboard = NULL; }
    requests(p);
}

/* ---- 3-B and S-S: 0x9E8D0, 0x98BE0..0x9DDB0, 0x9F800 */
static void thing(Pas *p, uint32_t motion, uint32_t object) { int k, j; for (k = 0; k < PAS_HOLD; k++) if (!p->prop[k].on) {
    PasProp *o = &p->prop[k]; memset(o->at, 0, sizeof o->at); for (j = 0; j < 3; j++) o->at[j][j] = j == 1 ? 1.f : -1.f; memcpy(o->at[3], p->w.seat[3], 12);
    o->motion = motion; o->object = object; o->kind = 1; o->t = 0; o->on = 1; return; } }
static void showNext(Pas *p, int first) { PasTour *t = &p->tour; int lv = p->city == 1; if (first) p->cur->fig[0] = figOf(p, t->order[t->n], 0); pgPlay(&t->man, lv ? 0x2E34C4 : 0x7A5C, 0, 0); t->man.speed = 1; t->coming = 1; if (lv) { thing(p, 0x2E2BBC, 0x253); thing(p, 0x2E318C, 0x254); } }
int pasTour(Pas *p, const PgCar *car, int total, int served, int driving, int dest) {
    PgWorld *w = &p->w; PasTour *t = &p->tour; PasGroup *q = &p->grp[0]; int i, lv = p->city == 1; const ct_motion *m;
    p->frame++; if (p->hold) p->hold--; pgFrame(w, car); t->puff = 0;
    if (!t->on) {
        t->seed = w->rng &= 0xFFFFFFFu; t->on = t->show_man = 1; t->total = total > 40 ? 40 : total; t->served = served;
        for (i = 0; i < t->total; i++) t->order[i] = (uint8_t)(45 + i % 15);
        for (i = 0; i < 128 && t->total > 0; i++) { int a = (int)(pgRand(w) % (uint32_t)t->total), b = (int)(pgRand(w) % (uint32_t)t->total); uint8_t c = t->order[a]; t->order[a] = t->order[b]; t->order[b] = c; }
        pgPlace(w, &q->g, t->order[0], 1, car->m[3], 1); q->use = 2; q->want = 1; q->idx = -2; q->dist = 0; p->cur = q; q->fig[0] = figOf(p, t->order[0], 0);
        t->man.type = lv ? 95 : 71; t->man.motion = 0xFFFFFFFFu; pgPlay(&t->man, lv ? 0x2E34C4 : 0x7A5C, 0, 0); t->fig = figOf(p, t->man.type, 0); t->things = lv ? &HOLD[HOLD_OF[95 - 60]] : NULL;
    }
    switch (t->state) {
    case 0: t->state = 1; break;
    case 1: if (driving) { showNext(p, 1); t->state = 2; } break;                                           /* 98BF0 */
    case 2:                                                                                                 /* 9DC30 */
        if (served > t->served) {
            t->served = served; t->state = 3; t->timer = 40; t->done = 0;
            if (t->show_guest) { pgThrown(w, &q->g, &t->out); t->fig_out = q->fig[0]; t->show_out = 1; t->show_guest = 0; if (t->n < t->total) q->fig[0] = figOf(p, t->order[t->n], 0); }
        }
        if (t->coming && t->man.time >= 22 && t->man.time < 22 + t->man.speed && t->n < t->total) {
            pgGuest(w, &q->g, t->order[t->n++], dest); t->coming = 0; t->show_guest = 1; if (!lv) t->puff = 1;
            pgEmit(w, PG_EV_SOUND, 0, 0, 0xA0003, 0, 0);
        }
        break;
    case 3:                                                                                                 /* 98D40 */
        if (--t->timer == 25) pgEmit(w, PG_EV_NUDGE, 0, 0, 0, 0, 0);
        if (t->timer > 0) break;
        if (t->served < t->total) { t->done = 1; showNext(p, 0); t->state = 2; break; }
        pgPlay(&t->man, lv ? 0x2E3F30 : 0x8434, 0, 0); t->man.speed = 1; t->state = 4; if (lv) thing(p, 0x2E2EA4, 0x253);
        break;
    case 4: if (t->man.done) { t->show_man = 0; t->state = 5; if (!lv) t->puff = 2; pgEmit(w, PG_EV_SOUND, 0, 0, 0xA0003, 0, 0); } break;        /* 9DDB0 */
    }
    t->man.pose.shown = t->out.pose.shown = 0;
    if (t->show_man) {
        pgSeated(w, &t->man, 3);
        if (t->man.done && t->state < 4) { pgPlay(&t->man, lv ? 0x2E34C4 : 0x7A5C, 0, 0); t->man.speed = 0; }          /* 98E70 */
    }
    for (i = 0; i < PG_PARTY; i++) q->g.p[i].pose.shown = 0;
    if (t->show_guest) pgStep(w, &q->g);
    if (t->show_out) { pgSeated(w, &t->out, 0); if (t->out.done) t->show_out = 0; }
    { uint32_t miss = p->miss_id; for (i = 0; i < PAS_HOLD; i++) if (p->prop[i].on && (!setOf(p, p->prop[i].motion, &m) || ++p->prop[i].t >= m->frames)) p->prop[i].on = 0; p->miss_id = miss; }
    p->held = t->things; requests(p); return t->done;
}

void pasTourReplay(Pas *p, const PgCar *car, int total, int served, int driving, int dest, uint32_t seed, int jump) {
    PgWorld *w = &p->w; PasTour *t = &p->tour; PasGroup *q = &p->grp[0]; int i;
    int same = t->on && seed == t->seed && served == t->served;
    if (same && jump && t->state == 2 && t->show_guest) { pasTour(p, car, total, served, 1, dest); w->nev = 0; return; }      /* running backwards during a ride: nothing to begin again */
    if (jump || (t->on && (seed != t->seed || served < t->served))) {
        for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use) drop(p, &p->grp[i]);
        memset(t, 0, sizeof *t); w->aboard = NULL; for (i = 0; i < PAS_HOLD; i++) p->prop[i].on = 0;
    }
    if (!t->on) {
        w->rng = seed; pasTour(p, car, total, served, 0, dest);          /* the order of the guests again */
        if (t->total > 0 && served >= t->total) { t->n = t->total; t->show_man = 0; t->state = 5; }      /* all are gone */
        else if (t->total > 0 && (served > 0 || (jump && driving))) {
            t->n = served; t->state = 2; q->fig[0] = figOf(p, t->order[t->n], 0); pgGuest(w, &q->g, t->order[t->n++], dest); t->show_guest = 1; t->man.speed = 0;
            for (i = 0; i < 240 && !q->g.done; i++) pgStep(w, &q->g);
            memset(w->pend, 0, sizeof w->pend);
        }
        w->nev = 0; return;
    }
    pasTour(p, car, total, served, driving, dest);
}

/* ---- replays */
static PasGroup *stand(Pas *p, int idx, int type, int n, const float pos[3], int use) {
    PasGroup *q = NULL; int i;
    if (type < 45 || type > 106) return NULL;
    for (i = 0; i < PAS_GROUPS && !q; i++) if (!p->grp[i].use) q = &p->grp[i];
    for (i = 0; i < PAS_GROUPS && !q; i++) if (&p->grp[i] != p->cur) { q = &p->grp[i]; drop(p, q); }
    if (!q) return NULL;
    pgPlace(&p->w, &q->g, type, n < 1 ? 1 : n > PG_PARTY ? PG_PARTY : n, pos, 1); for (i = 0; i < PG_PARTY; i++) q->fig[i] = figOf(p, q->g.p[i].type, i);
    q->idx = idx; q->slot = 0; q->use = (uint8_t)use; q->want = 0; q->dist = 0; q->seen = 1; return q;
}
/* to the end of the movement, without a sound.  Whoever is still on the way to the car is put beside it at once: the steps of the walk look for the ground and cost the most, and nobody sees them */
static void quick(Pas *p, PasGroup *q) {
    int i, k; for (i = 0; i < 1200 && !q->g.done; i++) {
        if (q->g.state == 3) { q->g.timer = 0; for (k = 0; k < q->g.count; k++) if (q->g.p[q->g.who[k]].sub == 1) q->g.p[q->g.who[k]].delay = 0; }
        pgStep(&p->w, &q->g); p->w.nev = 0;
    }
    memset(p->w.pend, 0, sizeof p->w.pend);
}
void pasReplay(Pas *p, const PgCar *car, const PasRide *r, int jump) {
    PgWorld *w = &p->w; PasGroup *q = p->cur; int i, st = r->type ? r->state : 0;
    p->frame++; if (p->hold) p->hold--; pgFrame(w, car);
    if (jump) { for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use) drop(p, &p->grp[i]); w->aboard = NULL; q = NULL; }
    if (q && (!st || q->idx != r->idx)) { q->use = 3; p->cur = NULL; if (w->aboard == &q->g) w->aboard = NULL; q = NULL; }
    if (st && !q) {
        if (!(q = byIdx(p, r->idx))) q = stand(p, r->idx, r->type, r->party, r->pos, 1);
        if (q) {
            if (w->aboard && w->aboard != &q->g) for (i = 0; i < PAS_GROUPS; i++) if (w->aboard == &p->grp[i].g) drop(p, &p->grp[i]);
            q->use = 2; q->want = q->g.count > 1 ? 2 : 1; q->dist = 0; p->cur = q; pgBoard(w, &q->g, r->dest[r->cur & 3]);
            if (st != 1 || jump) {
                quick(p, q); for (i = 0; i < q->g.count; i++) if (!(r->alive >> i & 1) && !(st == 4 && i == r->cur) && q->g.count > 1) { pgAlight(w, &q->g, 1, r->dest[i & 3], r->dest[r->cur & 3]); quick(p, q); }
            }
        }
        p->was_state = 2;
    }
    if (q && st == 4 && (p->was_state != 4 || p->was_cur != r->cur)) {
        int next = -1; for (i = 0; i < 4; i++) if (r->alive >> i & 1 && i != r->cur) { next = r->dest[i]; break; }
        pgAlight(w, &q->g, r->rating < 0 ? 0 : r->rating, r->dest[r->cur & 3], next);
    } else if (q && st == 3 && p->was_state != 3) pgFlee(w, &q->g);
    if (q && st == 2 && !q->g.done) { if (++p->watch > 60) quick(p, q); } else p->watch = 0;      /* the ride goes on: whoever is still outside sits down */
    p->was_state = (int8_t)st; p->was_cur = r->cur;
    if (r->wait_type && !st) { if (!(q = byIdx(p, r->wait_idx)) && !p->hold) q = stand(p, r->wait_idx, r->wait_type, r->wait_n, r->wait_pos, 1); } else q = NULL;
    for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use == 1 && &p->grp[i] != q) drop(p, &p->grp[i]);
    for (i = 0; i < PAS_GROUPS; i++) if (p->grp[i].use) {
        q = &p->grp[i]; pgStep(w, &q->g); if (q->use > 1) q->dist = sqrtf(dist2(q->g.p[q->g.who[0]].hip, car->pos));
        if (q->use == 3 && (!pgWalking(&q->g) || q->dist > FAR_ON)) drop(p, q);
    }
    if (p->cur) props(p); else { p->held = NULL; for (i = 0; i < PAS_HOLD; i++) p->prop[i].on = 0; }
    requests(p);
}

/* ---- poses */
static const ct_motions *setOf(Pas *p, uint32_t id, const ct_motion **m) { int i; for (i = 0; i < 3; i++) if (p->mot[i].count && (*m = ct_motion_find(&p->mot[i], id)) != NULL) return &p->mot[i]; *m = NULL; p->miss_id = id; return NULL; }
static int poseOne(Pas *p, const PgPose *o, ct_mtx node[CT_NODES], uint8_t sel[2]) {
    static const uint32_t STAND[2] = { SIT, 0x8D1C }; float a[CT_MAX_CH], b[CT_MAX_CH]; const ct_motion *m, *m2; const ct_motions *s = setOf(p, o->motion, &m), *s2; int n, n2, rig, i;
    if (!s) { p->st_miss++; if (!(s = setOf(p, STAND[o->in_car != 0], &m)) && !(s = setOf(p, SIT, &m))) return 0; }
    n = ct_motion_eval(s, m, o->time, CT_MAX_CH, a); if (n < 30) return 0;
    rig = m->rig;
    if (o->next != 0xFFFFFFFFu && o->blend > 0) {
        if ((s2 = setOf(p, o->next, &m2)) != NULL && (m2->rig == CT_RIG_FK39) == (rig == CT_RIG_FK39) && (n2 = ct_motion_eval(s2, m2, o->next_time, CT_MAX_CH, b)) >= 30) {
            ct_motion_blend(a, b, o->blend, n < n2 ? n : n2, rig);                         /* 95940: the channels both have, the others become 0 */
            if (n2 > n) { i = n; n = n2; n2 = i; rig = m2->rig; }
            for (i = n2; i < n; i++) a[i] = 0;
        } else p->st_miss++;
    }
    for (i = 0; i < 3; i++) a[i] += o->off[i];
    a[7] += (float)o->rot[0] * (360.f / 65536); a[8] += (float)o->rot[1] * (360.f / 65536); a[11] += (float)o->rot[2] * (360.f / 65536);
    ct_pose(a, n, rig, (const ct_mtx *)&o->root, node); ct_hands(a, n, sel); return 1;
}
static void poseProps(Pas *p) {             /* 0x95730: position, turn (Rx Ry Rz), size if kind 1; kind 2 goes round six shapes */
    PasDraw *o = &p->draw[p->ndraw]; PasModel *mo; uint32_t mask[PAS_HOLD] = { 0 }; int k, i, j, n = 0;
    if (!p->held || p->ndraw >= PAS_DRAWS || !(mo = modelOf(p, p->held)) || mo->state != 2) return;
    for (k = 0; k < PAS_HOLD; k++) if (p->prop[k].on) {
        const PasProp *q = &p->prop[k]; const ct_motion *m; const ct_motions *s = setOf(p, q->motion, &m); float c[CT_MAX_CH], r[3][3], cs[3], sn[3]; ct_mtx t, *to; uint32_t ob = q->object + (q->kind == 2 ? (uint32_t)q->t % 6 : 0); int nc;
        for (i = 0; i < CT_NODES && p->held->node[i] != ob; i++) { }
        if (i == CT_NODES || !s || (nc = ct_motion_eval(s, m, (float)q->t, CT_MAX_CH, c)) < 6) continue;
        for (j = 0; j < 3; j++) { cs[j] = cosf(c[3 + j] * .01745329252f); sn[j] = sinf(c[3 + j] * .01745329252f); }
        r[0][0] = cs[1] * cs[2]; r[0][1] = cs[1] * sn[2]; r[0][2] = -sn[1];
        r[1][0] = sn[0] * sn[1] * cs[2] - cs[0] * sn[2]; r[1][1] = sn[0] * sn[1] * sn[2] + cs[0] * cs[2]; r[1][2] = sn[0] * cs[1];
        r[2][0] = cs[0] * sn[1] * cs[2] + sn[0] * sn[2]; r[2][1] = cs[0] * sn[1] * sn[2] - sn[0] * cs[2]; r[2][2] = cs[0] * cs[1];
        for (j = 0; j < 3; j++) { float z = q->kind == 1 && nc >= 9 ? c[6 + j] : 1; t[j][0] = r[j][0] * z; t[j][1] = r[j][1] * z; t[j][2] = r[j][2] * z; t[3][j] = c[j]; }
        to = &p->node[p->ndraw][n]; if (n >= CT_NODES) break;
        ct_mul((const float (*)[3])t, (const float (*)[3])q->at, *to); ct_mul((const float (*)[3])*to, p->w.car.m, *to); mask[n++] = (uint32_t)i;      /* two of the same thing need a matrix each */
    }
    for (o->n = 0, k = 0; k < n; k++) {
        int c = mo->ch.node[mask[k]]; if (c < 0) continue;
        o->part[o->n].dir = mo->ch.dir + c; o->part[o->n].chunk = (const ctpk_chunk_t *)(const void *)(mo->ch.pak + mo->ch.dir[c].offset); o->part[o->n++].node = (const ct_mtx *)&p->node[p->ndraw][k];
    }
    o->model = mo; if (o->n) p->ndraw++;
}
int pasPose(Pas *p, const float eye[3], const float fwd[3]) {
    struct { const PgPerson *q; const PasModel *m; float d; } L[PAS_GROUPS * PG_PARTY + 2], t; int n = 0, i, j, k, mask = 0; PasModel *mm = modelOf(p, &HOLD[HOLD_HEAD]); const ct_mtx *head[PAS_PEOPLE];
    p->ndraw = p->st_hidden = p->have_head = 0; if (p->mot_state[0] != 2) return 0;
    for (i = 0; i <= PAS_GROUPS; i++) if (i == PAS_GROUPS ? p->tour.on : p->grp[i].use) for (k = 0; k < (i == PAS_GROUPS ? 2 : p->grp[i].g.first); k++) {
        const PgPerson *q = i == PAS_GROUPS ? k ? &p->tour.out : &p->tour.man : &p->grp[i].g.p[k]; const float *c = q->pose.root[3]; float d[3], z; const ct_figure *f; PasModel *m;
        if (!q->pose.shown) continue;
        d[0] = c[0] - eye[0]; d[1] = c[1] - eye[1]; d[2] = c[2] - eye[2]; z = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]; if (z < -25.f) continue;
        t.d = dist2(c, eye); if (!(t.d < FAR_DRAW * FAR_DRAW)) continue;
        if (!(f = i == PAS_GROUPS ? k ? p->tour.fig_out : p->tour.fig : p->grp[i].fig[k]) || !(m = modelOf(p, f)) || m->state != 2) { p->st_hidden++; continue; }
        if (i == PAS_GROUPS || p->grp[i].use == 2) t.d *= .01f;        /* the customer first */
        t.q = q; t.m = m; for (j = n++; j > 0 && L[j - 1].d > t.d; j--) L[j] = L[j - 1]; L[j] = t;
    }
    for (i = 0; i < n; i++) {
        PasDraw *o = &p->draw[p->ndraw]; uint8_t sel[2];
        if (p->ndraw == PAS_PEOPLE) { p->st_hidden += n - i; break; }
        if (!poseOne(p, &L[i].q->pose, p->node[p->ndraw], sel)) continue;
        o->model = L[i].m; if ((o->n = ct_char_parts(&L[i].m->ch, (const ct_mtx *)p->node[p->ndraw], sel, 0xffff, o->part)) > 0) p->ndraw++; else continue;
        if (p->cur && L[i].q == &p->cur->g.p[p->cur->g.who[0]]) { const ct_mtx *nd = p->node[p->ndraw - 1]; memcpy(p->hip, nd[0][3], 12); memcpy(p->head, nd[2][3], 12); p->have_head = p->cur->use == 2 && L[i].q->pose.in_car && !p->tour.on; }
        if (L[i].q->fl & 0x1000 && mask < PAS_PEOPLE) head[mask++] = (const ct_mtx *)&p->node[p->ndraw - 1][2];     /* 9EAF0 */
    }
    if (mask && mm && mm->state == 2 && mm->ch.node[0] >= 0) {
        PasDraw *h = &p->draw[p->ndraw++]; h->model = mm; h->n = mask;
        for (k = 0; k < mask; k++) { h->part[k].dir = mm->ch.dir + mm->ch.node[0]; h->part[k].chunk = (const ctpk_chunk_t *)(const void *)(mm->ch.pak + mm->ch.dir[mm->ch.node[0]].offset); h->part[k].node = head[k]; }
    }
    poseProps(p);
    return p->ndraw;
}
