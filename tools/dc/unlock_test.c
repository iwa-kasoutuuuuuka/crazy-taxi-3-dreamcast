/* 開放の条件を、本物の経路 (progress.c -> save_ref.c -> 偽の VMU -> 読み直し) で確かめる (unlock_test.sh)。CT3_UNLOCK_ALL は 0 と 1 の両方でコンパイルする。
 * 段階ごとに別のプロセスで: 書く側 = ステージをクリアして自動保存、読む側 = 起動時の読込。画面側 (ui.c の menu_step) も同じセーブで動かす */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "kos.h"
#include "fakevmu.h"
#include "progress.h"
#include "ui.h"
#include <pthread.h>
void *thd_create(bool d, void *(*f)(void *), void *a) { pthread_t t; (void)d; return pthread_create(&t, NULL, f, a) ? NULL : (void *)1; }
void thd_sleep(int ms) { usleep((unsigned)ms * 20); }
static card_t *sh; static int *res;
static void run(int n) { for(int i = 0; i < n; i++) { prog_step(); usleep(100); } }
static void settle(void) { for(int i = 0; i < 60000 && (prog_busy() || prog_dirty() || prog_state() == PROG_LOADING); i++) run(1); assert(!prog_dirty() && prog_state() == PROG_OK); }
static void in_child(void (*f)(int), int a) { fflush(stdout); pid_t p = fork(); if(!p) { memcpy(C, sh, sizeof(C)); f(a); memcpy(sh, C, sizeof(C)); fflush(stdout); _exit(0); } int st; waitpid(p, &st, 0); assert(WIFEXITED(st) && WEXITSTATUS(st) == 0); }
static void load(void) { assert(prog_start()); for(int i = 0; i < 60000 && prog_state() == PROG_LOADING; i++) run(1); run(50); }
static void clear(int s) { ProgResult r; load(); prog_crazy(s, save_lower_better(s) ? 60 : 9999999, s % 12, s % 4, &r); *res = r.first_clear; settle(); prog_stop(); }
static void city(int v) { ProgResult r; load(); prog_arcade(v % 3, SAVE_NORMAL, 5000000 + v, 2, v, &r); settle(); prog_stop(); }
static uint32_t want_open(uint32_t c) {        /* 元の条件を別に書いた物 (docs/MODES.md) */
    static const int pair[10][2] = { {0,1},{1,2},{2,3},{3,4},{4,5},{6,7},{7,8},{8,9},{9,10},{10,11} }; uint32_t o = 0xfff;
#define HAS(m) ((c & (m)) == (uint32_t)(m))
    for(int i = 0; i < 10; i++) if(HAS(1 << pair[i][0] | 1 << pair[i][1])) o |= 1u << (12 + i);
    if(HAS(7 << 12 | 7 << 17)) o |= 1u << 22;
    if(HAS(7 << 14 | 7 << 19)) o |= 1u << 23;
    if(HAS(3 << 22)) o |= 1u << 24;
    return o;
}
static void look(int cleared) {
    load(); uint32_t c = (uint32_t)cleared, open = prog_open_stages(), w = CT3_UNLOCK_ALL ? 0x1ffffff : want_open(c); int lv = (c & 0xfff) != 0xfff ? 0 : (c >> 12 & 0x3ff) != 0x3ff ? 1 : (c >> 22 & 3) != 3 ? 2 : !(c >> 24) ? 3 : 4;
    assert(prog_cleared_stages() == c); assert(open == w); assert(prog_level() == lv); assert(prog_free_rides() == (CT3_UNLOCK_ALL || lv >= 2)); assert(prog_unlock_day() == (lv >= 3) && prog_unlock_drivers() == (lv >= 4) && prog_unlock_dest_list() == (lv >= 1));
    /* 画面: 一覧から閉じたステージを選べない。X は段階 2 から */
    static const char *const nm[25] = { 0 }; menu_t m; menu_init(&m, prog_unlock_day(), prog_unlock_drivers()); m.open = open; m.cleared = c; m.rides = prog_free_rides(); m.stages = nm; m.nstages = 25;
    for(int s = 0; s < 25; s++) { menu_open_stages(&m, s); for(int i = 0; i < 40; i++) menu_step(&m, 0); menu_step(&m, UI_BTN_A); assert((m.screen == MENU_DRIVER) == (int)(open >> s & 1)); }
    menu_open_stages(&m, 0); for(int i = 0; i < 40; i++) menu_step(&m, 0); menu_step(&m, UI_BTN_A); for(int i = 0; i < 40; i++) menu_step(&m, 0); menu_step(&m, UI_BTN_X); assert(m.ride == (m.rides ? 1 : 0));
    prog_stop(); *res = lv << 28 | (int)open;
}
static void vehicle(int v) { load(); const SaveRec *r = &prog_data()->arcade[v % 3][SAVE_NORMAL][0]; assert(r->vehicle == v && r->cabbie == 2); prog_stop(); }
int main(void) {
    sh = mmap(NULL, sizeof(C) + 64, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); res = (int *)(sh + 8); memcpy(sh, C, sizeof(C));
    in_child(look, 0);
    static const uint8_t ord[25] = { 0, 1, 5, 6, 2, 3, 4, 7, 8, 9, 10, 11, 12, 17, 13, 14, 18, 19, 15, 16, 20, 21, 23, 22, 24 }; uint32_t c = 0; int was = 0;
    for(int i = 0; i < 25; i++) { in_child(clear, ord[i]); assert(*res); c |= 1u << ord[i]; in_child(look, (int)c); int lv = (uint32_t)*res >> 28, open = *res & 0x1ffffff; printf("clear %2d  open %07x  level %d%s\n", ord[i], open, lv, lv != was ? "  <- new" : ""); was = lv; }
    in_child(clear, 0); assert(!*res);
    for(int v = 0; v < 4; v++) { in_child(city, v); in_child(vehicle, v); }
    printf("CT3_UNLOCK_ALL %d ok, card writes seen\n", CT3_UNLOCK_ALL); return 0;
}
