/* save_test.c - the memory card goes wrong in every way at every moment (save_test.sh). The game's own progress.c, save.c, save_ref.c on the fake card of src/host/fakevmu.c.
 * Not here, because the fake card has no such thing: the FAT and the directory while vmufs_write is at work (card_test.sh), the commands on the wire (card_bus_test.sh). */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "kos.h"
#include <dc/maple.h>
#include <dc/vmufs.h>
#include "fakevmu.h"
#include "progress.h"
#include "options.h"
#include "ui.h"
void *thd_create(bool d, void *(*f)(void *), void *a) { pthread_t t; (void)d; if(pthread_create(&t, NULL, f, a)) return NULL; pthread_detach(t); return (void *)1; }
void thd_sleep(int ms) { usleep((unsigned)ms * 20); }
static int bad, tests; static const char *what = "";
#define CHECK(c, ...) do { tests++; if(!(c)) { bad++; printf("BAD  %s: ", what); printf(__VA_ARGS__); putchar('\n'); } } while(0)

/* ---- what happens at which call of the card functions while the game saves */
enum { NOTHING, PULL, SWAP, SWAP_FAST, READ_ERROR, EVENTS }; static const char *const EV[EVENTS] = { "nothing", "taken out", "changed, gone for some steps", "changed between two calls", "read error" };
static volatile int op, ev_at = -1, ev, happened, steps; static char kind[64];
static void swap(void) { card_t t = C[0]; C[0] = C[1]; C[1] = t; C[0].plug = 1; C[1].plug = 0; }
static int count(char k) {
    int n = op++; if(n < 63) kind[n] = k;
    if(n != ev_at) return 0;
    happened = 1;
    if(ev == PULL) C[0].plug = 0;
    if(ev == SWAP) { C[0].plug = 0; for(int s = steps; steps < s + 3; ) usleep(50); swap(); }
    if(ev == SWAP_FAST) swap();
    return ev == READ_ERROR;
}
int __real_vmufs_read(maple_device_t *, const char *, void **, int *); int __real_vmufs_free_blocks(maple_device_t *); int __real_vmufs_write(maple_device_t *, const char *, void *, int, int);
int __wrap_vmufs_read(maple_device_t *m, const char *f, void **o, int *l) { if(count('r')) { *o = 0; *l = 0; return -1; } return __real_vmufs_read(m, f, o, l); }
int __wrap_vmufs_free_blocks(maple_device_t *m) { return count('f') ? -1 : __real_vmufs_free_blocks(m); }
static int deaf;                                                  /* the file is written, then the card does not answer any more */
static int off_at = -1;                                           /* the power goes off after so many bytes of the file */
int __wrap_vmufs_write(maple_device_t *m, const char *f, void *b, int l, int fl) {
    if(count('W')) return -4;
    if(off_at < 0) { int r = __real_vmufs_write(m, f, b, l, fl); if(deaf) { deaf = 0; C[0].rderr = 1; } return r; }
    int i = f[9] - 'A'; static card_t t; t = C[0]; int r = __real_vmufs_write(m, f, b, l, fl);
    if(off_at < l) { memcpy(C[0].d[i] + off_at, t.d[i] + off_at, sizeof t.d[i] - (size_t)off_at); C[0].plug = 0; r = -4; }
    return r;
}

static void run(int n) { while(n-- > 0) { prog_step(); steps++; usleep(60); } }
static void boot(void) { prog_stop(); prog_start(); for(int i = 0; i < 20000 && prog_state() == PROG_LOADING; i++) run(1); run(5); }
static void idle(void) { for(int i = 0; i < 20000 && (prog_busy() || i < 5); i++) run(1); }
static int settle(void) { for(int i = 0; i < 1500 && (prog_busy() || (prog_dirty() && prog_state() == PROG_OK)); i++) run(1); idle(); return !prog_dirty(); }
static void earn(int cents) { ProgResult r; prog_arcade(0, SAVE_NORMAL, cents, 0, 0, &r); }
static int newest(const card_t *c, SaveData *d) { SaveErr a, b; return save_pick(d, c->on[0] ? c->d[0] + 640 : NULL, c->on[0] ? c->blk[0] * 512 - 640 : 0, c->on[1] ? c->d[1] + 640 : NULL, c->on[1] ? c->blk[1] * 512 - 640 : 0, &a, &b); }
static int has(const card_t *c, int cents) { SaveData d; if(newest(c, &d) < 0) return 0; for(int i = 0; i < SAVE_PLACES; i++) if(d.arcade[0][SAVE_NORMAL][i].cabbie != SAVE_EMPTY && d.arcade[0][SAVE_NORMAL][i].value == cents) return 1; return 0; }
static int same(const card_t *a, const card_t *b) { return !memcmp(a->on, b->on, sizeof a->on) && !memcmp(a->d, b->d, sizeof a->d); }
static void fresh(int i) { memset(&C[i], 0, sizeof C[i]); C[i].plug = !i; C[i].freeb = 200; }
/* card 0: a game with the sums 1000 (files) times; card 1: somebody else's with 777 */
static card_t mine, other;
static void cards(int files) {
    ev_at = -1; for(int i = 0; i < 8; i++) fresh(i);
    prog_stop(); boot(); earn(777); settle(); earn(778); settle(); prog_stop(); other = C[0]; fresh(0);
    boot(); for(int i = 0; i < files; i++) { earn(1000 + i); settle(); }
    prog_stop(); mine = C[0]; C[1] = other; C[1].plug = 0;
}

static void moments(void) {
    static char w[200]; int seen[EVENTS] = { 0 }, first_w = -1, residue = 0;
    for(int files = 0; files < 3; files++) for(int e = PULL; e < EVENTS; e++) for(int k = 0; k < 20; k++) {
        cards(files); boot(); what = w; snprintf(w, sizeof w, "%d saves before, card %s at call %d", files, EV[e], k);
        op = happened = 0; memset(kind, 0, sizeof kind); ev = e; ev_at = k; earn(5000 + k); settle(); ev_at = -1;
        if(!happened) break;                                      /* the whole save was over before call k */
        for(first_w = 0; kind[first_w] && kind[first_w] != 'W'; first_w++) {}
        seen[e]++; int changed = e == SWAP || e == SWAP_FAST; card_t *his = changed ? &C[0] : &C[1];
        if(changed && k == first_w) { residue += !same(his, &other); }      /* after the last look, before the first command of vmufs_write: nothing here can see that */
        else CHECK(same(his, &other), "the other card was written to");
        card_t *m = changed ? &C[1] : &C[0]; SaveData d;
        if(files) CHECK(newest(m, &d) >= 0 && has(m, 1000), "the own card has no good save any more");
        CHECK(strlen(prog_notice() ? prog_notice() : "") > 0 || !prog_dirty(), "not saved and no word about it");
        for(int i = 0; i < 100; i++) run(1);                      /* and the game goes on */
        if(e == PULL) { C[0].plug = 1; run(200); settle(); CHECK(!prog_dirty() && has(&C[0], 5000 + k), "the card is back, but the record is not on it (state %d)", prog_state()); }
        if(e == SWAP && prog_dirty()) CHECK(prog_state() == PROG_OTHER, "another card: state %d", prog_state());
        if(changed && prog_dirty()) {                             /* the player puts the own card in again and saves in the options */
            swap(); run(50); prog_save(0, 0); idle(); CHECK(prog_state() == PROG_OK && !prog_dirty() && has(&C[0], 5000 + k), "saving by hand on the own card: state %d", prog_state()); }
        if(e == READ_ERROR) CHECK(!prog_dirty() && has(&C[0], 5000 + k), "one read error: state %d", prog_state());
    }
    printf("moments: out %d, changed %d, changed fast %d, read error %d; changed in the instant before the write: %d written\n", seen[PULL], seen[SWAP], seen[SWAP_FAST], seen[READ_ERROR], residue);
}
/* ---- the form of the save (docs/MODES.md 5): form 1 of console-test-1 to 9 with 5 places for the cities, form 2 with 10 */
static uint32_t rs = 1; static uint32_t rnd(uint32_t m) { rs = rs * 1664525u + 1013904223u; return (uint32_t)((uint64_t)(rs >> 4) * m >> 28); }
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) { c = ~c; while(n--) { c ^= *p++; for(int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); } return ~c; }
static void fix(uint8_t *b) { size_t n = b[6] | b[7] << 8; uint32_t c = crc(crc(0, b, 12), b + 16, n - 16); for(int i = 0; i < 4; i++) b[12 + i] = (uint8_t)(c >> 8 * i); }
static uint8_t *le(uint8_t *p, uint32_t v, int n) { while(n--) { *p++ = (uint8_t)v; v >>= 8; } return p; }
static uint8_t *rec1(uint8_t *p, const SaveRec *r, int n) {
    int e = r->cabbie == SAVE_EMPTY; p = le(p, e ? 0 : (uint32_t)r->value, n); p = le(p, e || !r->date ? 0 : (uint32_t)((r->date / 10000 - 2000) << 9 | r->date / 100 % 100 << 5 | r->date % 100), 2);
    return le(p, e ? SAVE_EMPTY : (uint32_t)(r->cabbie | r->vehicle << 4), 1);
}
static void form1(const SaveData *d, uint8_t *b) {                /* written from the description, not with the code of the game */
    const SaveOpt *o = &d->opt; memcpy(b, "CT3S", 4); uint8_t *p = le(b + 4, 1, 2); p = le(p, SAVE_V1, 2); p = le(p, d->serial, 4); p = le(p, 0, 4);
    uint8_t s[16] = { o->time_setting, o->time_difficulty, o->traffic_difficulty, o->bgm[0], o->bgm[1], o->bgm[2], o->vol_music, o->vol_se, o->vol_voice, o->pad_layout, o->vibration, o->locks, o->spare[0], o->spare[1], o->spare[2], o->spare[3] };
    memcpy(p, s, 16); p += 16;
    for(int i = 0; i < 75; i++) p = rec1(p, &d->arcade[i / 25][i / 5 % 5][i % 5], 4);
    for(int i = 0; i < 125; i++) p = rec1(p, &d->crazy[i / 5][i % 5], 3);
    fix(b);
}
static int rec_same(const SaveRec *a, const SaveRec *b) { return a->value == b->value && a->date == b->date && a->cabbie == b->cabbie && a->vehicle == b->vehicle; }
static int data_same(const SaveData *a, const SaveData *b) {
    if(a->serial != b->serial || memcmp(&a->opt, &b->opt, sizeof a->opt)) return 0;
    for(int i = 0; i < 150; i++) if(!rec_same(&a->arcade[0][0][0] + i, &b->arcade[0][0][0] + i)) return 0;
    for(int i = 0; i < 125; i++) if(!rec_same(&a->crazy[0][0] + i, &b->crazy[0][0] + i)) return 0;
    return 1;
}
/* how: 0 a player with many years of play, every table full; 1 anything the fields can hold, in any order; 2 few records; 3 like 0, all opened by the command first; 4 the longest */
static SaveRec any(int how, int stage) {
    int32_t date = how == 1 || how == 4 ? (rnd(9) ? (int32_t)((2000 + rnd(128)) * 10000 + (1 + rnd(12)) * 100 + 1 + rnd(31)) : 0) : (int32_t)((2026 + rnd(6)) * 10000 + (1 + rnd(12)) * 100 + 1 + rnd(28));
    int32_t v = how == 4 ? (stage < 0 ? 0x7fffffff - (int32_t)rnd(9) : 0xffffff - (int32_t)rnd(9)) : how == 1 ? (int32_t)(rnd(1u << (stage < 0 ? 28 : 24)) >> rnd(20)) * (stage < 0 ? 8 : 1) : stage < 0 ? (int32_t)(100000 + rnd(2400000)) : stage == 0 || stage == 1 ? (int32_t)rnd(90000) : stage == 7 ? (int32_t)rnd(200) : (int32_t)(600 + rnd(12000));
    return (SaveRec){ v, date, (uint8_t)rnd(12), (uint8_t)rnd(4) };
}
static void fill(SaveData *d, int how, int places) {
    save_default(d); d->serial = rnd(1u << 28); d->opt.time_setting = (uint8_t)rnd(9); d->opt.bgm[1] = (uint8_t)rnd(4); d->opt.vol_se = (uint8_t)rnd(9); d->opt.locks = (uint8_t)rnd(2); d->opt.spare[0] = (uint8_t)rnd(8);
    if(how == 3) for(int s = 0; s < 25; s++) d->crazy[s][0] = (SaveRec){ save_lower_better(s) ? 0xFFFFFF : 0, 0, SAVE_CHEAT, 0 };
    for(int i = 0; i < 40; i++) {
        if(how == 2 && i > 2) break;
        for(int k = 0; k < 15; k++) { SaveRec r = any(how, -1), *t = d->arcade[k / 5][k % 5]; if(how == 1 || how == 4) t[i % places] = r; else save_insert(t, places, &r, 0); }
        for(int s = 0; s < 25; s++) { SaveRec r = any(how, s); if(how == 1 && !rnd(12)) r.cabbie = SAVE_CHEAT; if(how == 1 || how == 4) d->crazy[s][i % 5] = r; else if(how != 3 || i < 4) save_insert(d->crazy[s], SAVE_RANKS, &r, save_lower_better(s)); }
    }
}
static void put_file(card_t *c, int i, const uint8_t *b, size_t n) { if(c->on[i]) c->freeb += c->blk[i]; memset(c->d[i], 0, sizeof c->d[i]); memcpy(c->d[i] + 640, b, n); c->on[i] = 1; c->blk[i] = SAVE_BLOCKS((int)n); c->freeb -= c->blk[i]; }
static void form(void) {
    static SaveData d, e, z; static uint8_t b[SAVE_MAX + 64], q[SAVE_MAX + 64]; size_t n, longest[5] = { 0 }; int miss = 0, blocks5 = 0; card_t was; prog_stop();
    what = "form 1, read and written again";
    for(int k = 0; k < 4000; k++) { fill(&d, k % 4, 5); form1(&d, b); if(save_decode(&e, b, 2048 - 640) != SAVE_OK || !data_same(&d, &e)) miss++; else if(!(n = save_encode(&e, q, sizeof q)) || q[4] != 2 || save_decode(&z, q, n) != SAVE_OK || !data_same(&z, &d)) miss++; }
    CHECK(!miss, "%d of 4000", miss);
    what = "form 2, there and back"; miss = 0;
    for(int k = 0; k < 20000; k++) {
        int how = k % 5; fill(&d, how, 10); memset(q, 0xAA, sizeof q); n = save_encode(&d, q, sizeof q); if(n > longest[how]) longest[how] = n;
        if(!n || q[SAVE_MAX] != 0xAA || save_decode(&e, q, n) != SAVE_OK || !data_same(&d, &e) || save_encode(&d, b, n - 1)) miss++; if(SAVE_BLOCKS((int)n) > 4 && how != 1 && how != 4) blocks5++;
    }
    CHECK(!miss, "%d of 20000", miss); CHECK(!blocks5, "%d of a player's saves need 5 blocks", blocks5); CHECK(SAVE_BLOCKS((int)longest[4]) <= 5, "%d bytes", (int)longest[4]);
    printf("form 2, bytes at most: full tables of six years %d, any values %d, few records %d, opened by the command %d, the longest %d. 4 blocks hold %d\n", (int)longest[0], (int)longest[1], (int)longest[2], (int)longest[3], (int)longest[4], 2048 - 640);
    what = "form 2 with one bit wrong or cut off"; miss = 0; fill(&d, 0, 10); n = save_encode(&d, q, sizeof q); z = d;
    for(size_t i = 0; i < n * 8; i++) { memcpy(b, q, n); b[i / 8] ^= (uint8_t)(1 << i % 8); e = z; miss += save_decode(&e, b, n) == SAVE_OK || !data_same(&e, &z); }
    for(size_t l = 0; l < n; l++) { uint8_t *m = malloc(l ? l : 1); memcpy(m, q, l); miss += save_decode(&e, m, l) != SAVE_SHORT; free(m); }
    CHECK(!miss, "%d taken for good", miss);
    what = "form 1 with one bit wrong or cut off"; miss = 0; form1(&d, q);
    for(size_t i = 0; i < SAVE_V1 * 8; i++) { memcpy(b, q, SAVE_V1); b[i / 8] ^= (uint8_t)(1 << i % 8); e = z; miss += save_decode(&e, b, SAVE_V1) == SAVE_OK || !data_same(&e, &z); }
    for(size_t l = 0; l < SAVE_V1; l++) { uint8_t *m = malloc(l ? l : 1); memcpy(m, q, l); miss += save_decode(&e, m, l) != SAVE_SHORT; free(m); }
    CHECK(!miss, "%d taken for good", miss);
    what = "wrong contents with a right CRC"; miss = 0; int fine = 0;      /* must be refused, or be something that can be written again */
    for(int k = 0; k < 200000; k++) {
        if(k % 500 == 0) { fill(&d, k / 500 % 5, 10); n = save_encode(&d, q, sizeof q); }
        memcpy(b, q, n); for(int i = 1 + (int)rnd(4); i--; ) b[16 + rnd((uint32_t)n - 16)] = (uint8_t)rnd(256); if(!rnd(8)) { uint32_t l = 32 + rnd((uint32_t)n - 32); b[6] = (uint8_t)l; b[7] = (uint8_t)(l >> 8); } fix(b);
        if(save_decode(&e, b, n) == SAVE_OK) { fine++; size_t m = save_encode(&e, b, sizeof b); miss += !m || save_decode(&z, b, m) != SAVE_OK || !data_same(&z, &e); }
    }
    CHECK(!miss, "%d of %d accepted ones cannot be written", miss, fine);

    what = "10 places: the order"; miss = 0;
    for(int k = 0; k < 20000; k++) {                              /* against a plain model: sort by value, the earlier one first */
        SaveRec t[10], m[60]; int c = 1 + (int)rnd(30); for(int i = 0; i < 10; i++) t[i] = (SaveRec){ -1, 0, SAVE_EMPTY, 0 };
        for(int i = 0; i < c; i++) { SaveRec r = { (int32_t)(1 + rnd(20)), 20260101 + i, 0, 0 }; int at = i; while(at && m[at - 1].value < r.value) at--; memmove(m + at + 1, m + at, (size_t)(i - at) * sizeof *m); m[at] = r; miss += save_insert(t, SAVE_PLACES, &r, 0) != (at < 10 ? at : -1); }
        for(int i = 0; i < 10; i++) miss += i < c ? !rec_same(&t[i], &m[i]) : t[i].cabbie != SAVE_EMPTY;
    }
    CHECK(!miss, "%d wrong", miss);
    what = "10 places: the game"; cards(0); boot(); for(int i = 1; i <= 12; i++) { ProgResult r; prog_arcade(1, SAVE_WORK5, i * 100, i % 12, 0, &r); CHECK(r.pos == 0 && r.rank == 1, "%d", r.pos); }
    { ProgResult r; prog_arcade(1, SAVE_WORK5, 300, 0, 0, &r); CHECK(r.pos == -1 && !r.rank, "equal to the tenth: %d", r.pos); prog_arcade(1, SAVE_WORK5, 301, 0, 0, &r); CHECK(r.pos == 9 && r.rank == 10, "better than the tenth: %d", r.pos); prog_arcade(1, SAVE_WORK5, 1200, 3, 0, &r); CHECK(r.pos == 1, "equal to the first: %d", r.pos); }
    settle(); z = *prog_data(); boot(); CHECK(data_same(prog_data(), &z), "not the same after a new start"); prog_stop();

    for(int two = 0; two < 2; two++) {                            /* a card of an older version in the game: read, untouched until there is something to save, then one file after the other */
        static char w[60]; what = w; snprintf(w, sizeof w, "card with %d file%s of form 1", two + 1, two ? "s" : ""); fresh(0); fill(&d, 3, 5); d.serial = 7; d.opt.locks = 0;
        form1(&d, b); put_file(&C[0], 0, b, SAVE_V1); if(two) { fill(&e, 0, 5); e.serial = 6; form1(&e, b); put_file(&C[0], 1, b, SAVE_V1); }
        was = C[0]; int f0 = C[0].freeb; boot(); run(300); idle(); CHECK(prog_state() == PROG_OK && data_same(prog_data(), &d), "not loaded as it was: state %d", prog_state()); CHECK(same(&was, &C[0]), "written to without a reason");
        earn(99999999); CHECK(settle(), "not saved: state %d", prog_state()); CHECK(C[0].d[0][644] == 1 && !memcmp(C[0].d[0], was.d[0], 2048) && C[0].d[1][644] == 2, "the old file is not the one kept"); z = d; { SaveRec r = prog_data()->arcade[0][0][0]; save_insert(z.arcade[0][0], SAVE_PLACES, &r, 0); } z.serial = 8; newest(&C[0], &e); CHECK(data_same(&e, &z), "lost something");
        CHECK(e.arcade[0][0][5].cabbie != SAVE_EMPTY, "the old fifth is not the sixth"); earn(99999998); settle(); CHECK(C[0].d[0][644] == 2 && C[0].d[1][644] == 2, "the second file"); CHECK(C[0].freeb == f0 - (two ? 0 : 4) && C[0].blk[0] == 4 && C[0].blk[1] == 4, "%d blocks free of %d", C[0].freeb, f0); prog_stop();
    }
    what = "full card with two files of form 1"; fresh(0); fill(&d, 0, 5); d.serial = 7; form1(&d, b); put_file(&C[0], 0, b, SAVE_V1); put_file(&C[0], 1, b, SAVE_V1); C[0].freeb = 0; boot(); earn(99999999); CHECK(settle() && has(&C[0], 99999999) && C[0].freeb == 0, "state %d", prog_state()); prog_stop();
    what = "power off at every byte while form 1 turns into form 2"; miss = 0; int hurt = 0;
    for(int two = 0; two < 2; two++) for(off_at = 0; off_at < 2048; off_at += 1) {
        fresh(0); fill(&d, 0, 5); d.serial = 7; form1(&d, b); put_file(&C[0], 0, b, SAVE_V1); if(two) { b[8] = 6; fix(b); put_file(&C[0], 1, b, SAVE_V1); }
        static uint16_t pal[16]; static uint8_t icon[512]; z = d; SaveRec r = { 99999999, 20270101, 1, 0 }; save_insert(z.arcade[0][0], SAVE_PLACES, &r, 0); e = z; save_vmu_check = NULL; int at = off_at; SaveVmu s = save_vmu_store(0, 1, &z, pal, icon); C[0].plug = 1; off_at = -1;
        SaveVmu l = save_vmu_load(0, 1, &e); if(l != SV_OK || !(data_same(&e, &d) || (e.serial == 8 && data_same(&e, &(SaveData){ 0 }) == 0 && e.arcade[0][0][0].value == 99999999))) miss++; if(s == SV_OK) hurt++; off_at = at;
    }
    off_at = -1; CHECK(!miss, "%d times neither the old nor the new save", miss); CHECK(!hurt, "%d said to be saved", hurt);
    what = "a save that needs 5 blocks"; for(int fr = 0; fr < 4; fr++) {
        cards(2); C[0].freeb = fr; was = C[0]; save_vmu_load(0, 1, &z); fill(&d, 4, 10); static uint16_t pal[16]; static uint8_t icon[512]; n = save_encode(&d, q, sizeof q); CHECK(SAVE_BLOCKS((int)n) == 5, "%d bytes", (int)n); save_vmu_check = NULL;
        SaveVmu s = save_vmu_store(0, 1, &d, pal, icon); if(!fr) { CHECK(s == SV_FULL && same(&was, &C[0]) && save_vmu_load(0, 1, &e) == SV_OK && data_same(&e, &z), "no room: %d", s); continue; }
        CHECK(s == SV_OK && C[0].freeb == fr - 1 && save_vmu_load(0, 1, &e) == SV_OK && data_same(&e, &d), "one more block: %d, %d free", s, C[0].freeb); was = C[0]; d.serial = e.serial; s = save_vmu_store(0, 1, &d, pal, icon); CHECK(fr == 1 ? s == SV_FULL && same(&was, &C[0]) : s == SV_OK && C[0].freeb == fr - 2, "the second file: %d, %d free", s, C[0].freeb);
        if(fr > 1) { z.serial = d.serial; s = save_vmu_store(0, 1, &z, pal, icon); CHECK(s == SV_OK && C[0].freeb == fr - 1, "smaller again: %d, %d free", s, C[0].freeb); }
    }
    what = "a full card and a save that grows, in the game"; fresh(0); fill(&d, 4, 10); d.opt.locks = 0; d.serial = 3;
    n = save_encode(&d, q, sizeof q); for(int i = 149; SAVE_BLOCKS((int)n) == 5 && i >= 0; i--) { (&d.arcade[0][0][0])[i] = (SaveRec){ -1, 0, SAVE_EMPTY, 0 }; n = save_encode(&d, q, sizeof q); }
    put_file(&C[0], 0, q, n); put_file(&C[0], 1, q, n); C[0].freeb = 0; boot(); CHECK(prog_state() == PROG_OK, "state %d", prog_state()); z = *prog_data();
    for(int i = 0; i < 40 && prog_state() == PROG_OK; i++) { ProgResult r; prog_arcade(2, i % 5, 90000000 - i * 1000003, 0, 0, &r); if(settle()) z = *prog_data(); }
    CHECK(prog_state() == PROG_FULL && prog_notice() && strstr(prog_notice(), "10 blocks"), "state %d, %s", prog_state(), prog_notice() ? prog_notice() : "-"); CHECK(newest(&C[0], &e) >= 0 && data_same(&e, &z) && C[0].freeb == 0, "not the last good save"); prog_stop();
    save_vmu_check = NULL;
}
/* ---- the card is not there, or does not answer, at the first look; slow and failing writes. What a real card may do and the emulator never does */
static void opts(card_t *c, int vol) { cards(0); boot(); prog_opt()->vol_music = (uint8_t)vol; prog_touch(); earn(777); settle(); prog_stop(); *c = C[0]; }
static void late_card(void) {
    card_t own; SaveData d; opts(&own, 3);
    for(int at = 0; at < 100; at += 7) for(int rec = 0; rec < 2; rec++) {
        what = "the card is seen a moment after the start"; C[0] = own; C[0].plug = 0; prog_stop(); prog_start(); run(at); if(rec) earn(3000 + at); C[0].plug = 1; run(400); idle(); settle();
        CHECK(prog_state() == PROG_OK && prog_slot() == 0 && !prog_dirty(), "after %d steps: state %d", at, prog_state()); CHECK(has(&C[0], 777) && (!rec || has(&C[0], 3000 + at)), "a record is missing");
        CHECK(prog_opt()->vol_music == 3 && newest(&C[0], &d) >= 0 && d.opt.vol_music == 3, "the settings of the card are gone"); if(!rec) CHECK(same(&own, &C[0]), "written without need");
        earn(5000); CHECK(settle() && has(&C[0], 5000), "the next record"); }
    what = "an empty card, seen late"; cards(0); fresh(0); C[0].plug = 0; boot(); earn(3000); run(100); C[0].plug = 1; run(400); idle(); settle(); CHECK(!prog_dirty() && has(&C[0], 3000), "state %d", prog_state());
    what = "contacts that bounce"; C[0] = own; C[0].plug = 0; boot(); earn(3000); for(int i = 0; i < 20; i++) { C[0].plug = 1; run(10); C[0].plug = 0; run(3); } CHECK(same(&own, &C[0]) && prog_state() == PROG_NOCARD, "touched");
    C[0].plug = 1; run(400); idle(); settle(); CHECK(has(&C[0], 3000) && has(&C[0], 777), "and then it stays: state %d", prog_state());
    for(int b = 0; b < 2; b++) { what = b ? "a card of a newer version, seen late" : "a damaged card, seen late"; C[0] = own; for(int i = 0; i < 2; i++) if(b) C[0].d[i][644] = 9; else memset(C[0].d[i] + 680, 0x5a, 64);
        card_t was = C[0]; C[0].plug = 0; boot(); earn(3000); C[0].plug = 1; run(3000); idle(); was.plug = 1; CHECK(same(&was, &C[0]) && prog_state() == (b ? PROG_NEWER : PROG_BROKEN), "state %d", prog_state()); }
    for(int n = 0; n < 2; n++) {
        what = "no answer at the first look"; C[0] = own; C[0].rderr = 1; boot(); CHECK(prog_state() == PROG_IO, "state %d", prog_state()); CHECK(prog_notice() != NULL, "no word about it"); if(n) earn(3000); run(50); idle(); C[0].rderr = 0; run(1400); idle(); settle();
        CHECK(prog_state() == PROG_OK && !prog_dirty() && has(&C[0], 777) && (!n || has(&C[0], 3000)), "state %d", prog_state()); CHECK(prog_opt()->vol_music == 3, "settings"); }
}
int prog_saving(void) __attribute__((weak)); int prog_saving(void) { return 1; }      /* sources from before it */
/* ---- settings when the card comes late (docs/OPTIONS.md 5): what the player changed since the start stays, everything else comes from the card. The real screens (options.c) press the buttons */
static uint32_t pushed(options_t *o, uint32_t p) { run(1); return (uint32_t)opt_step(o, p); }
static void late_settings(void) {
    card_t own; SaveData d; cards(0); boot(); *prog_opt() = (SaveOpt){ .time_setting = 7, .time_difficulty = 6, .traffic_difficulty = 5, .bgm = { 1, 2, 0 }, .vol_music = 3, .vol_se = 2, .vol_voice = 5, .pad_layout = 1, .vibration = 0, .locks = 1, .spare = { 9, 0, 0, 0 } };
    prog_touch(); earn(777); settle(); prog_stop(); own = C[0]; const SaveOpt card = (newest(&own, &d), d.opt);
    for(int rec = 0; rec < 2; rec++) for(int how = 0; how < 5; how++) {
        static char w[120]; static const char *const H[5] = { "before the card came", "and the card never answered at first", "two times", "and back to the value of the start", "while the card is read at the start" }; what = w; snprintf(w, sizeof w, "a setting changed %s%s", H[how], rec ? ", and a record" : "");
        C[0] = own; if(how == 1) C[0].rderr = 1; else if(how != 4) C[0].plug = 0; if(how == 4) { prog_stop(); delay_us = 2000; prog_start(); } else boot();
        SaveOpt none = *prog_opt(), *o = prog_opt(); o->vol_se = 1; prog_touch(); if(how == 2) { o->time_setting = 1; prog_touch(); } if(how == 3) { o->vol_se = none.vol_se; prog_touch(); }
        SaveOpt want = card; want.vol_se = how == 3 ? none.vol_se : 1; if(how == 2) want.time_setting = 1; if(rec) earn(3000);
        run(50); C[0].rderr = 0; C[0].plug = 1; run(1400); idle(); settle(); delay_us = 0; newest(&C[0], &d);
        CHECK(!memcmp(prog_opt(), &want, sizeof want), "in the game: effects %d (wanted %d), music %d of the card %d, time %d", o->vol_se, want.vol_se, o->vol_music, card.vol_music, o->time_setting); CHECK(!memcmp(&d.opt, &want, sizeof want) && !prog_dirty(), "on the card: effects %d", d.opt.vol_se);
        CHECK(has(&C[0], 777) && (!rec || has(&C[0], 3000)), "a record is missing");
    }
    what = "the card is taken out, a setting changed, the card comes back"; C[0] = own; boot(); C[0].plug = 0; run(5); prog_opt()->vol_se = 1; prog_touch(); run(100); C[0].plug = 1; run(200); settle(); newest(&C[0], &d); CHECK(d.opt.vol_se == 1 && d.opt.vol_music == 3 && prog_opt()->vol_se == 1, "effects %d music %d", d.opt.vol_se, d.opt.vol_music);
    what = "changed, then loaded by hand"; C[0] = own; C[0].plug = 0; boot(); prog_hold(1); prog_opt()->vol_se = 1; prog_touch(); C[0].plug = 1; run(5); prog_load(0); run(5); idle(); prog_hold(0); run(100); idle(); CHECK(!memcmp(prog_opt(), &card, sizeof card), "LOAD must take everything from the card");
    for(int leave = 0; leave < 3; leave++) {                      /* the card comes while OPTIONS is open and the player has turned a dial he has not confirmed yet */
        static const char *const L[3] = { "left with EXIT", "left with B", "SOUND confirmed before, left with EXIT" }; static char w[120]; what = w; snprintf(w, sizeof w, "the card comes while OPTIONS is open, %s", L[leave]);
        static options_t o; C[0] = own; C[0].plug = 0; boot(); const uint8_t t0 = prog_opt()->time_setting; opt_init(&o, OPT_OPTIONS); SaveOpt want = card;
        if(leave == 2) { for(int i = 0; i < 5; i++) pushed(&o, UI_BTN_DOWN); pushed(&o, UI_BTN_A); CHECK(o.screen == OPT_SOUND, "screen %d", o.screen); for(int i = 0; i < 4; i++) pushed(&o, UI_BTN_DOWN); pushed(&o, UI_BTN_LEFT); want.vol_se = prog_opt()->vol_se; pushed(&o, UI_BTN_DOWN); pushed(&o, UI_BTN_DOWN); pushed(&o, UI_BTN_A); CHECK(o.screen == OPT_OPTIONS, "screen %d", o.screen); for(int i = 0; i < 5; i++) pushed(&o, UI_BTN_UP); }
        pushed(&o, UI_BTN_RIGHT); const uint8_t mine = prog_opt()->time_setting; CHECK(mine != t0 && o.cursor == 0, "no dial"); C[0].plug = 1; run(1); for(int i = 0; i < 400; i++) pushed(&o, 0); idle(); settle(); pushed(&o, 0);
        CHECK(prog_state() == PROG_OK && prog_opt()->time_setting == mine, "the dial jumped to %d under the player's hand", prog_opt()->time_setting); newest(&C[0], &d); CHECK(d.opt.time_setting == card.time_setting, "written before it was confirmed");
        if(leave == 1) CHECK(pushed(&o, UI_BTN_B) == OPT_EV_EXIT, "B"); else { pushed(&o, UI_BTN_UP); CHECK(pushed(&o, UI_BTN_A) == OPT_EV_EXIT, "EXIT"); want.time_setting = mine; }
        run(100); idle(); settle(); newest(&C[0], &d); CHECK(!memcmp(prog_opt(), &want, sizeof want), "in the game: time %d (wanted %d) effects %d (%d) music %d (%d)", prog_opt()->time_setting, want.time_setting, prog_opt()->vol_se, want.vol_se, prog_opt()->vol_music, want.vol_music); CHECK(!memcmp(&d.opt, &want, sizeof want), "on the card: time %d effects %d", d.opt.time_setting, d.opt.vol_se);
    }
    prog_stop();
}
/* a record nobody can write must be said each time, not only the first */
static void told(void) {
    static const char *const W[5] = { "no card", "a damaged save", "a newer version", "an empty card that is full", "another card in its place" };
    for(int k = 0; k < 5; k++) {
        static char w[80]; what = w; snprintf(w, sizeof w, "a second record with %s", W[k]); cards(2); if(k == 0) C[0].plug = 0; if(k == 1) for(int i = 0; i < 2; i++) memset(C[0].d[i] + 680, 0x5a, 64); if(k == 2) C[0].d[0][644] = C[0].d[1][644] = 9; if(k == 3) { fresh(0); C[0].freeb = 3; }
        boot(); if(k == 4) swap(); for(int n = 0; n < 2; n++) { for(int i = 0; i < 400; i++) { prog_notice(); run(1); } idle(); CHECK(!prog_notice(), "it stays for ever: %s", prog_notice()); earn(3000 + n); run(200); idle(); const char *t = prog_notice(); CHECK(t != NULL, "record %d: not written, and no word about it (state %d)", n + 1, prog_state()); }
    }
    prog_stop();
}
/* the line about the write is there from the step in which the write is asked for until it is over */
static void said(void) {
    for(int hand = 0; hand < 2; hand++) { what = hand ? "saved by hand: the line" : "saved by itself: the line"; cards(1); boot(); delay_us = 3000; int without = 0, seen_ = 0; earn(3000); if(hand) { prog_hold(1); prog_save(0, 0); CHECK(prog_saving(), "asked for, and no line"); } prog_step(); CHECK(prog_busy() == 2, "not begun");
        while(prog_busy() == 2) { const char *t = prog_notice(); without += !t || strncmp(t, "Saving", 6) || !prog_saving(); seen_++; run(1); } CHECK(!without && seen_ > 5, "%d of %d steps", without, seen_); delay_us = 0; prog_hold(0); run(200); idle(); CHECK(!prog_saving(), "it stays"); }
}
/* what the game already knows must not be added again when the card is found later */
static int times(const SaveData *d, int cents) { int n = 0; for(int i = 0; i < SAVE_PLACES; i++) n += d->arcade[0][SAVE_NORMAL][i].cabbie != SAVE_EMPTY && d->arcade[0][SAVE_NORMAL][i].value == cents; return n; }
static void twice(void) {
    static SaveData d; ProgResult r;
    for(int two = 1; two < 3; two++) {
        what = "saved by hand while the card is still looked for, written but reported as failed"; cards(0); fresh(0); C[0].rderr = 1; boot(); CHECK(prog_state() == PROG_IO, "state %d", prog_state());
        for(int i = 0; i < two; i++) { earn(3000); prog_crazy(0, 5000, 0, 0, &r); } C[0].rderr = 0; deaf = 1; prog_hold(1); prog_save(0, 1); idle(); CHECK(has(&C[0], 3000) && prog_dirty(), "not the case that is meant: state %d", prog_state());
        earn(4000); prog_hold(0); C[0].rderr = 0; run(5000); idle(); settle(); newest(&C[0], &d);
        CHECK(prog_state() == PROG_OK && times(prog_data(), 3000) == two && times(&d, 3000) == two && times(&d, 4000) == 1, "the record is there %d times, on the card %d, of %d", times(prog_data(), 3000), times(&d, 3000), two);
        int n = 0; for(int i = 0; i < SAVE_RANKS; i++) n += d.crazy[0][i].cabbie != SAVE_EMPTY; CHECK(n == two, "stage: %d times of %d", n, two); prog_stop(); }
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
static void bad_writes(void) {
    what = "slow card"; cards(1); boot(); delay_us = 60000; double worst = 0; earn(3000); run(20); earn(4000);      /* the second one while the first is written */
    for(int i = 0; i < 100000 && (prog_dirty() || prog_busy()); i++) { double t = now(); prog_step(); t = now() - t; if(t > worst) worst = t; usleep(1000); }
    delay_us = 0; CHECK(has(&C[0], 3000) && has(&C[0], 4000), "state %d", prog_state()); CHECK(worst < 8, "a step took %.1f ms", worst);
    what = "slow card, the end of the game right after a record"; cards(1); boot(); delay_us = 30000; earn(3000); prog_stop(); delay_us = 0; CHECK(has(&C[0], 3000), "lost");
    what = "the very first write fails"; cards(0); fresh(0); boot(); C[0].wrerr = 1; earn(3000); run(400); idle(); settle(); CHECK(!prog_dirty() && has(&C[0], 3000), "state %d", prog_state());
    what = "nothing can be written for a long time"; cards(2); boot(); C[0].wrerr = 1000000; earn(3000); run(3000); CHECK(prog_state() == PROG_IO && prog_dirty() && newest(&C[0], &(SaveData){ 0 }) >= 0, "state %d", prog_state());
    C[0].wrerr = 0; run(4000); idle(); settle(); CHECK(prog_state() == PROG_OK && !prog_dirty() && has(&C[0], 3000), "and then the card is well: state %d", prog_state()); CHECK(prog_diag()->fails >= 4 && prog_diag()->saves == 1, "%s", prog_diag_text());
    what = "the same, and a new record"; cards(2); boot(); C[0].wrerr = 1000000; earn(3000); run(3000); idle(); C[0].wrerr = 0; earn(4000); run(100); idle(); CHECK(!prog_dirty() && has(&C[0], 4000), "it waited: state %d", prog_state());
    what = "full, then there is room"; cards(1); C[0].freeb = 0; boot(); earn(3000); settle(); CHECK(prog_state() == PROG_FULL, "state %d", prog_state()); int n = nwrite; run(5000); idle(); CHECK(nwrite == n, "tried again and again"); C[0].freeb = 50; earn(4000); run(100); idle(); CHECK(prog_state() == PROG_OK && has(&C[0], 3000) && has(&C[0], 4000), "state %d", prog_state());
    what = "a notice nobody saw"; cards(2); boot(); C[0].plug = 0; earn(3000); run(2000); { const char *t = prog_notice(); CHECK(t && strstr(t, "removed"), "%s", t ? t : "-"); } for(int i = 0; i < 400; i++) { prog_notice(); run(1); } CHECK(!prog_notice(), "it stays for ever");
    prog_stop();
}
int main(void) {
    SaveData d; card_t was;
    what = "no card"; cards(0); fresh(0); C[0].plug = 0; boot(); CHECK(prog_state() == PROG_NOCARD, "state %d", prog_state()); earn(3000); run(200); CHECK(prog_dirty() && prog_data()->arcade[0][0][0].value == 3000, "the record is not kept in the game");
    C[0] = other; C[0].plug = 1; run(400); idle(); settle(); CHECK(prog_state() == PROG_OK && !prog_dirty() && has(&C[0], 3000) && has(&C[0], 777) && has(&C[0], 778), "a card put in later: state %d", prog_state());
    for(int fr = 0; fr < 8; fr++) { static char w[40]; what = w; snprintf(w, sizeof w, "empty card, %d blocks free", fr); cards(0); C[0].freeb = fr; boot(); earn(3000); run(200); idle(); CHECK(prog_state() == PROG_FULL && !C[0].on[0] && !C[0].on[1] && C[0].freeb == fr, "state %d", prog_state()); CHECK(prog_data()->arcade[0][0][0].value == 3000, "the record is gone"); }
    what = "one file, no room for the second"; cards(1); C[0].freeb = 3; was = C[0]; boot(); CHECK(prog_state() == PROG_OK, "state %d", prog_state()); earn(3000); settle(); CHECK(prog_state() == PROG_FULL && same(&was, &C[0]), "state %d", prog_state()); C[0].freeb = 4; prog_save(0, 0); idle(); CHECK(has(&C[0], 3000), "room again: state %d", prog_state());
    what = "two files, card full"; cards(2); C[0].freeb = 0; boot(); earn(3000); CHECK(settle() && has(&C[0], 3000), "state %d", prog_state());

    for(int i = 0; i < 2; i++) { what = "one file damaged"; cards(3); memset(C[0].d[i] + 680, 0x5a, 64); boot(); CHECK(prog_state() == PROG_OK && prog_data()->arcade[0][0][0].value >= 1001, "state %d", prog_state()); earn(3000); CHECK(settle() && has(&C[0], 3000), "not saved: state %d", prog_state()); }
    for(int v = 0; v < 2; v++) {
        what = v ? "format 0, which never was" : "both damaged"; cards(2); for(int i = 0; i < 2; i++) if(v) C[0].d[i][644] = 0; else memset(C[0].d[i] + 680, 0x5a, 64);
        was = C[0]; boot(); CHECK(prog_state() == PROG_BROKEN, "state %d", prog_state()); earn(3000); run(300); idle(); CHECK(same(&was, &C[0]), "written to unasked"); prog_save(0, 0); idle(); CHECK(same(&was, &C[0]), "saving by hand without the question overwrote it"); prog_save(0, 1); idle(); CHECK(has(&C[0], 3000) && !prog_dirty(), "after the question: state %d", prog_state());
    }
    what = "newer format"; cards(2); C[0].d[0][644] = 9; was = C[0]; boot(); CHECK(prog_state() == PROG_NEWER, "state %d", prog_state()); earn(3000); run(300); prog_save(0, 0); idle(); prog_save(0, 1); idle(); CHECK(same(&was, &C[0]), "written to");

    for(int n = 1; n < 12; n++) { static char w[40]; what = w; snprintf(w, sizeof w, "%d writes go wrong", n); cards(2); boot(); C[0].wrerr = n; earn(3000); for(int i = 0; i < 1500; i++) run(1); idle(); CHECK(newest(&C[0], &d) >= 0, "no good save left"); CHECK(has(&C[0], 3000) || prog_dirty(), "says saved, but it is not"); CHECK(n > 3 || !prog_dirty(), "gave up"); }
    what = "end of the game while a failed save waits"; for(int i = 0; i < 20; i++) { cards(2); boot(); C[0].wrerr = 1; earn(3000 + i); for(int k = 0; k < 2000 && C[0].wrerr; k++) run(1); prog_stop(); CHECK(has(&C[0], 3000 + i), "the record is lost"); }
    what = "end of the game without the card"; cards(2); boot(); C[0].plug = 0; earn(3000); run(10); prog_stop(); CHECK(!has(&C[0], 3000), "?");
    what = "card taken out during the write"; for(int i = 0; i < 40; i++) { cards(2); boot(); C[0].pull = 1; earn(3000); run(200); idle(); CHECK(newest(&C[0], &d) >= 0, "no good save left"); C[0].plug = 1; run(200); settle(); CHECK(has(&C[0], 3000) && !prog_dirty(), "not saved after it came back: state %d", prog_state()); }
    what = "an empty card in place of the own one"; cards(2); boot(); fresh(1); swap(); earn(3000); run(300); idle(); CHECK(prog_state() == PROG_OTHER && !C[0].on[0], "state %d", prog_state()); prog_scan(0); run(50); idle(); prog_save(0, 0); idle(); CHECK(prog_state() == PROG_OK && has(&C[0], 3000), "saving by hand: state %d", prog_state());
    /* the switch for the stages: byte 11 of the settings, 0 in every save from before it */
    { what = "the stages: original rules and back"; cards(2); CHECK(C[0].d[0][640 + 16 + 11] == 0, "byte 11 is not free"); boot(); CHECK(!prog_opt()->locks && prog_open_stages() == 0x1ffffff && prog_free_rides() && prog_dest_map(), "an old save must mean all open");
      ProgResult r; for(int s = 0; s < 12; s++) prog_crazy(s, save_lower_better(s) ? 60 : 9999999, 0, 0, &r);
      prog_opt()->locks = 1; prog_touch(); settle(); SaveData x = *prog_data(); CHECK(prog_open_stages() == 0x3fffff && prog_dest_map() && !prog_free_rides(), "original rules with 1-A to 1-L cleared: %x", (unsigned)prog_open_stages());
      boot(); CHECK(prog_opt()->locks == 1 && !memcmp(prog_data()->arcade, x.arcade, sizeof x.arcade) && !memcmp(prog_data()->crazy, x.crazy, sizeof x.crazy), "not the same after a new start");
      prog_opt()->locks = 0; prog_touch(); settle(); boot(); CHECK(prog_open_stages() == 0x1ffffff && prog_level() == 1 && !memcmp(prog_data()->arcade, x.arcade, sizeof x.arcade) && !memcmp(prog_data()->crazy, x.crazy, sizeof x.crazy), "records after switching back"); }
    late_card(); late_settings(); told(); said(); twice(); bad_writes(); form(); moments(); prog_stop();
    printf("%s, %d of %d\n", bad ? "NOT OK" : "OK", bad, tests); return bad != 0;
}
