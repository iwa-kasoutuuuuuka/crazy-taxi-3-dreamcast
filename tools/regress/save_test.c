/* save_test.c - the memory card goes wrong in every way at every moment (save_test.sh). The game's own progress.c, save.c, save_ref.c on the fake card of src/host/fakevmu.c.
 * Not here, because the fake card has no such thing: the FAT and the directory while vmufs_write is at work, the time a real card takes, contacts that bounce. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "kos.h"
#include <dc/maple.h>
#include <dc/vmufs.h>
#include "fakevmu.h"
#include "progress.h"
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
int __wrap_vmufs_write(maple_device_t *m, const char *f, void *b, int l, int fl) { return count('W') ? -4 : __real_vmufs_write(m, f, b, l, fl); }

static void run(int n) { while(n-- > 0) { prog_step(); steps++; usleep(60); } }
static void boot(void) { prog_stop(); prog_start(); for(int i = 0; i < 20000 && prog_state() == PROG_LOADING; i++) run(1); run(5); }
static void idle(void) { for(int i = 0; i < 20000 && (prog_busy() || i < 5); i++) run(1); }
static int settle(void) { for(int i = 0; i < 1500 && (prog_busy() || (prog_dirty() && prog_state() == PROG_OK)); i++) run(1); idle(); return !prog_dirty(); }
static void earn(int cents) { ProgResult r; prog_arcade(0, SAVE_NORMAL, cents, 0, 0, &r); }
static int newest(const card_t *c, SaveData *d) { SaveErr a, b; return save_pick(d, c->on[0] ? c->d[0] + 640 : NULL, c->on[0] ? 2048 - 640 : 0, c->on[1] ? c->d[1] + 640 : NULL, c->on[1] ? 2048 - 640 : 0, &a, &b); }
static int has(const card_t *c, int cents) { SaveData d; if(newest(c, &d) < 0) return 0; for(int i = 0; i < SAVE_RANKS; i++) if(d.arcade[0][SAVE_NORMAL][i].cabbie != SAVE_EMPTY && d.arcade[0][SAVE_NORMAL][i].value == cents) return 1; return 0; }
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
int main(void) {
    SaveData d; card_t was;
    what = "no card"; cards(0); fresh(0); C[0].plug = 0; boot(); CHECK(prog_state() == PROG_NOCARD, "state %d", prog_state()); earn(3000); run(200); CHECK(prog_dirty() && prog_data()->arcade[0][0][0].value == 3000, "the record is not kept in the game");
    C[0] = other; C[0].plug = 1; run(200); idle(); CHECK(same(&C[0], &other), "a card put in later was written to unasked");
    prog_save(0, 0); idle(); CHECK(same(&C[0], &other) && prog_dirty(), "saving by hand without the question overwrote it");
    prog_save(0, 1); idle(); CHECK(!prog_dirty() && has(&C[0], 3000), "after the question: state %d", prog_state());

    for(int fr = 0; fr < 8; fr++) { static char w[40]; what = w; snprintf(w, sizeof w, "empty card, %d blocks free", fr); cards(0); C[0].freeb = fr; boot(); earn(3000); run(200); idle(); CHECK(prog_state() == PROG_FULL && !C[0].on[0] && !C[0].on[1] && C[0].freeb == fr, "state %d", prog_state()); CHECK(prog_data()->arcade[0][0][0].value == 3000, "the record is gone"); }
    what = "one file, no room for the second"; cards(1); C[0].freeb = 3; was = C[0]; boot(); CHECK(prog_state() == PROG_OK, "state %d", prog_state()); earn(3000); settle(); CHECK(prog_state() == PROG_FULL && same(&was, &C[0]), "state %d", prog_state()); C[0].freeb = 4; prog_save(0, 0); idle(); CHECK(has(&C[0], 3000), "room again: state %d", prog_state());
    what = "two files, card full"; cards(2); C[0].freeb = 0; boot(); earn(3000); CHECK(settle() && has(&C[0], 3000), "state %d", prog_state());

    for(int i = 0; i < 2; i++) { what = "one file damaged"; cards(3); memset(C[0].d[i] + 900, 0x5a, 64); boot(); CHECK(prog_state() == PROG_OK && prog_data()->arcade[0][0][0].value >= 1001, "state %d", prog_state()); earn(3000); CHECK(settle() && has(&C[0], 3000), "not saved: state %d", prog_state()); }
    for(int v = 0; v < 2; v++) {
        what = v ? "older format" : "both damaged"; cards(2); for(int i = 0; i < 2; i++) if(v) C[0].d[i][644] = 0; else memset(C[0].d[i] + 900, 0x5a, 64);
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
    moments(); prog_stop();
    printf("%s, %d of %d\n", bad ? "NOT OK" : "OK", bad, tests); return bad != 0;
}
