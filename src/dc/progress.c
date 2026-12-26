/* progress.c - progress.h と docs/OPTIONS.md を参照。番地は元の default.xbe */
#include <kos.h>
#include <dc/maple.h>
#include <dc/vmufs.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "progress.h"
#include "progress_data.h"

/* ================= VMU の仕事をするスレッド =================
 * メインが J を埋めて jst = 1 にし、合図を送る。スレッドは終わると jst = 2 にする。jst が 1 の間 J に触るのはスレッドだけ。 */
enum { J_BOOT, J_SCAN, J_LOAD, J_STORE, J_QUIT, J_CALL };
static struct { int op, slot, overwrite; uint32_t expect, tried; SaveData d; SaveVmu st; int free_blocks, other, need; uint32_t sum; void (*fn)(void *); void *arg; } J;
static int gone;                                                  /* 書く仕事の間にカードが無かった事がある。メインが立て、スレッドが書く直前に見る */
static int jst;                                                   /* 0 空き 1 仕事中 2 済み */
static semaphore_t go, quit_done;
static int have_thread;

static maple_device_t *dev(int slot) {
    maple_device_t *v = maple_enum_dev(slot >> 1, (slot & 1) + 1);
    return v && (v->info.functions & MAPLE_FUNC_MEMCARD) ? v : NULL;
}
/* 中身の指紋: 書式の CRC (通し番号も入る)。0 は「セーブなし」 */
static uint32_t sum_of(const SaveData *d) {
    static uint8_t b[SAVE_MAX];                                   /* スレッドだけが使う */
    uint32_t v = 0; size_t n = save_encode(d, b, sizeof b);
    if(!n) return 0;
    J.need = 2 * SAVE_BLOCKS((int)n);                             /* 満杯の知らせに出す数。書く仕事では、最後に書く中身の分が残る */
    for(int i = 0; i < 4; i++) v |= (uint32_t)b[12 + i] << 8 * i;
    return v ? v : 1;
}
static int free_of(int slot) { maple_device_t *v = dev(slot); return v ? vmufs_free_blocks(v) : 0; }      /* 負 = 読めない */
static SaveVmu peek(int slot, SaveData *d) {                      /* 読みそこないは 1 回やり直す */
    SaveVmu s = save_vmu_load(slot >> 1, (slot & 1) + 1, d);
    if(s == SV_IO || s == SV_BROKEN) s = save_vmu_load(slot >> 1, (slot & 1) + 1, d);
    if(s == SV_IO && !dev(slot)) s = SV_NOCARD;
    return s;
}
static struct { SaveVmu st; uint32_t sum; } seen;                  /* 上書きしてよいと決めた時の中身 */
static int still(SaveVmu st, const SaveData *old) {               /* 調べてから書くまでの間に差し替えられたカードには書かない */
    return !__atomic_load_n(&gone, __ATOMIC_ACQUIRE) && st == seen.st && (st != SV_OK || sum_of(old) == seen.sum);
}
static void job(void) {
    static SaveData t;
    if(J.op == J_CALL) { J.fn(J.arg); return; }
    J.free_blocks = 0; J.other = 0; J.sum = 0; J.need = 8;
    if(J.op == J_BOOT) {                                          /* 読めるセーブ > 壊れた物 > 新しい版 > 空きのあるカード > 満杯 > 故障 */
        static const uint8_t score[8] = { [SV_OK] = 9, [SV_BROKEN] = 8, [SV_NEWER] = 7, [SV_NONE] = 6, [SV_FULL] = 5, [SV_IO] = 4, [SV_NOCARD] = 0 };
        J.st = SV_NOCARD; J.slot = -1;
        for(int s = 0; s < PROG_SLOTS; s++) {
            if(!dev(s)) continue;
            SaveVmu r = peek(s, &t);
            if(r == SV_NONE) { int n = free_of(s); if(n < 0) n = free_of(s); if(n < 8) r = n < 0 ? SV_IO : SV_FULL; }
            if(score[r] <= score[J.st]) continue;
            J.st = r; J.slot = s;
            if(r == SV_OK) { J.d = t; J.sum = sum_of(&t); break; }
        }
        return;
    }
    if(J.op == J_STORE) {
        SaveVmu r = peek(J.slot, &t);
        J.st = r;
        if(r == SV_NOCARD || r == SV_IO || r == SV_NEWER) return;
        uint32_t was = r == SV_OK ? sum_of(&t) : 0;
        if(!J.overwrite && r != SV_BROKEN && was != J.expect && !(was && was == J.tried)) {        /* 一度の読み損ないで1つ前のセーブが見えたのを、別のカードと思わない */
            thd_sleep(50); J.st = r = peek(J.slot, &t);
            if(r == SV_NOCARD || r == SV_IO || r == SV_NEWER) return;
            was = r == SV_OK ? sum_of(&t) : 0;
        }
        if(!J.overwrite && (r == SV_BROKEN || (was != J.expect && !(was && was == J.tried)))) {
            if(r == SV_NONE) r = SV_OK;                           /* 前は有ったセーブが消えた: 別のカード */
            J.other = r == SV_OK; J.st = r; return;
        }
        J.expect = was; seen.st = r; seen.sum = was;
        uint32_t n0 = J.d.serial;                                 /* 失敗と返っても中身は書けていることがある。次に見た時に別のカードと間違えないよう、書くはずの中身を覚える */
        J.d.serial = r == SV_OK ? t.serial + 1 : 1; J.tried = sum_of(&J.d); J.d.serial = n0;
        save_vmu_check = still;
        J.st = save_vmu_store(J.slot >> 1, (J.slot & 1) + 1, &J.d, PROG_ICON_PAL, PROG_ICON);
        if(J.st == SV_CHANGED) { J.st = dev(J.slot) ? SV_IO : SV_NOCARD; J.tried = 0; return; }      /* 何も書いていない。次の回に最初から調べる: 元のカードなら書き、別のカードなら PROG_OTHER */
        if(J.st == SV_IO && !dev(J.slot)) J.st = SV_NOCARD;
        if(J.st == SV_OK) J.sum = sum_of(&J.d);
        J.free_blocks = free_of(J.slot);
        return;
    }
    J.st = peek(J.slot, &t);                                      /* SCAN, LOAD */
    J.free_blocks = free_of(J.slot);
    if(J.st == SV_OK) { J.sum = sum_of(&t); if(J.op == J_LOAD) J.d = t; }
}
static void *worker(void *arg) {
    (void)arg;
    for(;;) {
        sem_wait(&go);
        if(__atomic_load_n(&jst, __ATOMIC_ACQUIRE) != 1) continue;
        if(J.op == J_QUIT) break;
        job();
        __atomic_store_n(&jst, 2, __ATOMIC_RELEASE);
    }
    sem_signal(&quit_done);
    return NULL;
}
static int post(int op, int slot) {
    if(!have_thread || __atomic_load_n(&jst, __ATOMIC_ACQUIRE)) return 0;
    static int tried_at = -1;                                     /* the slot J.tried belongs to: looking at another one does not forget it */
    if(op == J_STORE && tried_at != slot) { J.tried = 0; tried_at = slot; }
    J.op = op; J.slot = slot; __atomic_store_n(&gone, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&jst, 1, __ATOMIC_RELEASE);
    sem_signal(&go);
    return 1;
}

int prog_call(void (*fn)(void *), void *arg) {                     /* J.slot, J.tried などは前の仕事の値のまま残す */
    if(!have_thread || __atomic_load_n(&jst, __ATOMIC_ACQUIRE)) return 0;
    J.op = J_CALL; J.fn = fn; J.arg = arg;
    __atomic_store_n(&jst, 1, __ATOMIC_RELEASE);
    sem_signal(&go);
    return 1;
}
const uint16_t *prog_icon(const uint8_t **icon) { *icon = PROG_ICON; return PROG_ICON_PAL; }

/* ================= メイン側 ================= */
static SaveData D;
static ProgSlot info[PROG_SLOTS];
static ProgState state; static int slot;
static uint32_t expect, gen, saved_gen, job_gen;                  /* expect = カードにあるはずの中身 */
static int want_scan, want_load, want_save, want_over, manual;    /* 番号 + 1。0 = なし */
static int autosave, hold, retry, wait, show;                     /* show = 書込中の文を出す残り */
static int slow;                                                  /* 3回やり直してもだめな時の間隔 (ステップ)。だんだん長くする */
static int seek, seen_card;                                       /* seek = 使うカードがまだ決まっていないので、探し続ける */
static uint32_t told;                                             /* 最後に失敗を知らせた時の gen */
/* 設定は1バイトずつ持ち主を覚える (docs/OPTIONS.md 5)。conf = 決めた設定。D.opt は、画面で回している途中の値も入る。mine = 電源を入れてから遊ぶ人が変えた項目 */
static SaveOpt conf; static uint8_t mine[sizeof(SaveOpt)];
_Static_assert(sizeof(SaveOpt) == 16, "settings are bytes");
static char note[96]; static int note_t, drawn;
static ProgDiag diag;
enum { SEEN = 30, SLOW = 600, SLOWEST = 3600, FOREVER = 1 << 30 };

static void say(const char *s) { snprintf(note, sizeof note, "%s", s); note_t = 300; }
const char *prog_slot_name(int s) { static const char n[PROG_SLOTS][3] = { "A1", "A2", "B1", "B2", "C1", "C2", "D1", "D2" }; return s >= 0 && s < PROG_SLOTS ? n[s] : "--"; }
int prog_saving(void) { return prog_busy() == 2 || show > 0 || want_save; }
const char *prog_notice(void) {
    static char b[96];
    if(prog_saving()) { snprintf(b, sizeof b, "Saving to memory card %s. Do not remove it or turn the power off.", prog_slot_name(prog_busy() == 2 ? J.slot : want_save ? want_save - 1 : slot)); return b; }
    drawn = 8;
    return note_t > 0 ? note : NULL;
}
const SaveData *prog_data(void) { return &D; }
SaveOpt *prog_opt(void) { return &D.opt; }
const SaveOpt *prog_opt_kept(void) { return &conf; }
static void changed(void) { gen++; if(wait > 60) wait = 0; }       /* 新しい記録は、長い待ちの後まで延ばさない */
void prog_touch(void) {
    const uint8_t *a = (const uint8_t *)&D.opt, *b = (const uint8_t *)&conf;
    for(unsigned i = 0; i < sizeof conf; i++) mine[i] |= a[i] != b[i];
    conf = D.opt; changed();
}
/* 読んだセーブの設定と合わせる: 遊ぶ人が変えた項目はそのまま、ほかはカードの値。まだ決めていない途中の値は、画面では動かさず、保存もしない */
static void merge_opt(SaveOpt *card) {
    uint8_t *c = (uint8_t *)card, *k = (uint8_t *)&conf, *live = (uint8_t *)&D.opt;
    for(unsigned i = 0; i < sizeof conf; i++) { const int turning = live[i] != k[i]; if(!mine[i]) k[i] = c[i]; c[i] = turning ? live[i] : k[i]; }
}
void prog_hold(int on) { hold = on; }
ProgState prog_state(void) { return state; }
int prog_slot(void) { return slot; }
int prog_dirty(void) { return gen != saved_gen; }
int prog_busy(void) { return __atomic_load_n(&jst, __ATOMIC_ACQUIRE) == 0 ? 0 : J.op == J_STORE ? 2 : 1; }      /* J.op はメインだけが書く */
int prog_card(int s) { return s >= 0 && s < PROG_SLOTS && dev(s) != NULL; }
const ProgSlot *prog_slot_info(int s) { static const ProgSlot none; return s >= 0 && s < PROG_SLOTS ? &info[s] : &none; }
void prog_scan(int s) { if(s >= 0 && s < PROG_SLOTS) { info[s].known = 0; want_scan = s + 1; } }
int prog_save(int s, int over) { if(!have_thread || want_save || want_load || s < 0 || s >= PROG_SLOTS) return 0; want_save = s + 1; want_over = over; return 1; }
int prog_load(int s) { if(!have_thread || want_save || want_load || s < 0 || s >= PROG_SLOTS) return 0; want_load = s + 1; return 1; }

int prog_start(void) {
    if(have_thread) return 1;
    memset(info, 0, sizeof info); save_default(&D); D.opt.locks = !CT3_UNLOCK_ALL; conf = D.opt; memset(mine, 0, sizeof mine);
    state = PROG_LOADING; slot = -1; expect = gen = saved_gen = job_gen = 0;
    want_scan = want_load = want_save = want_over = manual = autosave = hold = retry = wait = show = note_t = seek = seen_card = 0; slow = SLOW; told = 0; diag = (ProgDiag){ .load = -1, .store = -1 }; jst = 0; J.tried = 0;
    sem_init(&go, 0); sem_init(&quit_done, 0);
    if(!thd_create(true, worker, NULL)) { state = PROG_NOCARD; return 0; }
    have_thread = 1;
    return post(J_BOOT, -1);
}
void prog_stop(void) {
    if(!have_thread) return;
    for(int again = 0; ; ) {                                      /* 始まった物と、残っている自動保存を終わらせる */
        while(__atomic_load_n(&jst, __ATOMIC_ACQUIRE) == 1) thd_sleep(10);
        prog_step();
        if(__atomic_load_n(&jst, __ATOMIC_ACQUIRE)) continue;
        if(!autosave || !wait || state == PROG_FULL || gen == saved_gen || slot < 0 || !dev(slot) || ++again > 4) break;      /* 失敗した後の待ち時間だった: カードがあるなら、待たずにもう一度 */
        wait = 0; thd_sleep(100);
    }
    post(J_QUIT, 0); sem_wait(&quit_done);
    have_thread = 0; jst = 0; sem_destroy(&go); sem_destroy(&quit_done);
}

static int32_t key(int stage, int32_t v) { return save_lower_better(stage) ? prog_pack_time(v) : v; }
/* 読込を待つ間に出た記録を、読んだデータへ足す。手で保存して「失敗」と出たのに実は書けていたカードには、もう入っている: 同じ記録は、同じ回数より多くは足さない */
static int same_recs(const SaveRec *t, int n, const SaveRec *r) { int k = 0; while(n-- > 0) k += t[n].cabbie == r->cabbie && t[n].vehicle == r->vehicle && t[n].value == r->value && t[n].date == r->date; return k; }
static void merge_table(SaveRec *to, const SaveRec *from, int n, int lower) {
    for(int r = 0; r < n; r++) if(from[r].cabbie != SAVE_EMPTY && same_recs(to, n, &from[r]) < same_recs(from, r + 1, &from[r])) save_insert(to, n, &from[r], lower);
}
static void merge(SaveData *to, const SaveData *from) {
    for(int c = 0; c < SAVE_CITIES; c++) for(int m = 0; m < SAVE_RULES; m++) merge_table(to->arcade[c][m], from->arcade[c][m], SAVE_PLACES, 0);
    for(int s = 0; s < SAVE_STAGES; s++) merge_table(to->crazy[s], from->crazy[s], SAVE_RANKS, save_lower_better(s));
}
static ProgState from_vmu(SaveVmu s) {
    switch(s) { case SV_OK: case SV_NONE: return PROG_OK; case SV_NOCARD: return PROG_NOCARD; case SV_BROKEN: return PROG_BROKEN; case SV_NEWER: return PROG_NEWER; case SV_FULL: return PROG_FULL; default: return PROG_IO; }
}
static void complain(ProgState s, int sl) {
    char b[96]; const char *n = prog_slot_name(sl);
    switch(s) {
        case PROG_NOCARD: snprintf(b, sizeof b, "No memory card. Play will continue without saving."); break;
        case PROG_REMOVED: snprintf(b, sizeof b, "The memory card %s was removed.", n); break;
        case PROG_FULL: snprintf(b, sizeof b, "Not enough free blocks on %s. %d blocks are needed.", n, J.need); break;
        case PROG_BROKEN: snprintf(b, sizeof b, "The saved game on %s is damaged.", n); break;
        case PROG_NEWER: snprintf(b, sizeof b, "The saved game on %s was made by a newer version.", n); break;
        case PROG_OTHER: snprintf(b, sizeof b, "The memory card %s was changed. Autosave is off.", n); break;
        default: snprintf(b, sizeof b, "Unable to use the memory card %s.", n); break;
    }
    say(b);
}
static int __attribute__((noinline)) finish(void) {                /* rare: not among the instructions of every picture (places.ld) */
    int s = J.slot, ev = 0; ProgState r = from_vmu(J.st);
    if(J.op == J_CALL) { if(autosave && state == PROG_FULL && gen != saved_gen) wait = 0; if(seek && state == PROG_FULL) wait = 0; return 0; }      /* リプレイを消して空きができたかもしれない */
    if(J.op == J_BOOT || J.op == J_LOAD) { diag.load = J.st; diag.loads += J.st == SV_OK; diag.looks += J.op == J_BOOT; }
    if(J.op == J_STORE) { diag.store = J.other ? SV_CHANGED : J.st; if(J.st == SV_OK && !J.other) diag.saves++; else diag.fails++; }
    if(s >= 0) {
        ProgSlot *q = &info[s];
        q->known = 1; q->present = J.st != SV_NOCARD; q->st = J.st;
        if(J.op != J_BOOT) q->free_blocks = J.free_blocks < 0 ? 0 : J.free_blocks;
        q->same = slot == s && J.st == SV_OK && J.sum == expect;
    }
    switch(J.op) {
        case J_BOOT:
            { ProgState before = state; slot = J.st == SV_NOCARD ? -1 : s; state = r; autosave = r == PROG_OK; seek = r == PROG_NOCARD || r == PROG_IO || r == PROG_FULL;
            if(seek) { wait = r == PROG_FULL ? FOREVER : slow; if(slow < SLOWEST) slow *= 2; } else { wait = 0; slow = SLOW; if(before != PROG_LOADING) note_t = 0; }
            if(J.st == SV_OK) {
                expect = J.sum; ev = PROG_EV_LOADED;
                if(gen != saved_gen) merge(&J.d, &D);
                merge_opt(&J.d.opt);
                D = J.d; info[s].same = 1;
            } else { expect = 0; if(J.st != SV_NONE && r != before) complain(r, s); }
            seen_card = 0; }
            break;
        case J_SCAN: ev = PROG_EV_SCANNED; break;
        case J_LOAD:
            if(J.st == SV_OK) { D = J.d; conf = D.opt; memset(mine, 0, sizeof mine); slot = s; expect = J.sum; state = PROG_OK; autosave = 1; seek = retry = wait = 0; slow = SLOW; saved_gen = ++gen; info[s].same = 1; ev = PROG_EV_LOADED; say("The game has been loaded."); }
            else { ev = PROG_EV_FAILED; if(J.st == SV_NONE) say("There is no saved game."); else complain(r, s); }
            break;
        case J_STORE:
            if(J.other) r = PROG_OTHER;
            if(r == PROG_OK && J.st == SV_OK && !J.other) {
                D.serial = J.d.serial; expect = J.sum; saved_gen = job_gen; slot = s; state = PROG_OK; autosave = 1; seek = retry = wait = 0; slow = SLOW; info[s].same = 1; ev = PROG_EV_SAVED; note_t = 0;
                if(manual) say("The game has been saved.");
                break;
            }
            ev = PROG_EV_FAILED; show = 0;
            if(s == slot && !J.other) expect = J.expect;           /* 前の「失敗」が実は書けていた時は、それが今のカードの中身 */
            if(manual) { complain(r, s); if(s == slot && r == PROG_NOCARD) state = PROG_REMOVED; break; }        /* 自動保存の設定はそのまま */
            if(r == PROG_NOCARD) { if(state != PROG_REMOVED) complain(PROG_REMOVED, s); state = PROG_REMOVED; wait = 60; ev = 0; break; }
            if(r == PROG_IO && retry < 3) { retry++; wait = 60; ev = 0; break; }
            /* 止めずに、間をあけて続ける: 接触が悪いだけなら、後で書ける。知らせるのは、状態が変わった時と、新しい記録が書けなかった時だけ。別の中身のカードだけは、確認なしには二度と書かない */
            if(state != r || told != gen) complain(r, s);
            told = gen; state = r;
            if(r == PROG_IO) { wait = slow; if(slow < SLOWEST) slow *= 2; } else if(r == PROG_FULL) wait = FOREVER; else { retry = 0; autosave = 0; }
            break;
        default: break;
    }
    manual = 0;
    return ev;
}
int prog_step(void) {
    int ev = 0;
    if(drawn > 0) { drawn--; if(note_t > 0) note_t--; }
    if(show > 0) show--;
    if(wait > 0) wait--;
    if(!have_thread) return 0;
    if(__atomic_load_n(&jst, __ATOMIC_ACQUIRE) == 1 && J.op == J_STORE && !dev(J.slot)) __atomic_store_n(&gone, 1, __ATOMIC_RELEASE);
    if(__atomic_load_n(&jst, __ATOMIC_ACQUIRE) == 2) { ev = finish(); __atomic_store_n(&jst, 0, __ATOMIC_RELEASE); }
    if(__atomic_load_n(&jst, __ATOMIC_ACQUIRE)) return ev;
    if(want_load) { int s = want_load - 1; want_load = 0; manual = 1; post(J_LOAD, s); }
    else if(want_save) { int s = want_save - 1; want_save = 0; manual = 1; J.overwrite = want_over; J.expect = s == slot && !(info[s].known && info[s].st == SV_NONE) ? expect : 0; /* セーブの無い別のカードには、手で保存できる */ J.d = D; J.d.opt = conf; job_gen = gen; show = 90; post(J_STORE, s); }
    else if(want_scan) { int s = want_scan - 1; want_scan = 0; post(J_SCAN, s); }
    else if(autosave && !hold && !wait && slot >= 0 && gen != saved_gen) {
        if(!dev(slot)) { if(state != PROG_REMOVED) complain(PROG_REMOVED, slot); state = PROG_REMOVED; wait = 60; return ev; }
        J.overwrite = 0; J.expect = expect; J.d = D; J.d.opt = conf; job_gen = gen; show = 90; post(J_STORE, slot);
    } else if(seek && !hold) {                                    /* 起動の時にカードが無かったか、読めなかった。KallistiOS は、コントローラーかカードが1回答えないだけで「無い」とする */
        int any = 0; for(int s = 0; s < PROG_SLOTS; s++) any |= dev(s) != NULL;
        if(state == PROG_NOCARD) { if(!any) seen_card = 0; else if(++seen_card >= SEEN) post(J_BOOT, -1); }      /* 差し込んだ直後は接触が落ち着くまで待つ */
        else if(!wait) post(J_BOOT, -1);
    }
    return ev;
}

const ProgDiag *prog_diag(void) { return &diag; }
void card_io_count(ProgIo *p) __attribute__((weak));               /* 実機だけ */
const char *prog_diag_text(void) {
    static const char *const V[9] = { "--", "OK", "NO CARD", "NONE", "DAMAGED", "NEWER", "FULL", "ERROR", "OTHER" }, *const P[9] = { "LOADING", "OK", "NO CARD", "REMOVED", "FULL", "DAMAGED", "NEWER", "OTHER", "ERROR" };
    static char b[128]; ProgIo q = { 0, 0, 0 };
    if(card_io_count) card_io_count(&q);
    snprintf(b, sizeof b, "%s %s   LOAD %s %d/%d   SAVE %s %d/%d   IO %u.%u.%u", prog_slot_name(slot), P[state], V[diag.load + 1], diag.loads, diag.looks, V[diag.store + 1], diag.saves, diag.saves + diag.fails, q.bad_read, q.bad_write, q.stuck);
    return b;
}

/* ================= 記録 ================= */
int32_t prog_pack_time(int f) { int t; if(f < 0) f = 0; if(f > 21600000) f = 21600000; t = (int)(float)((float)f * 1.6666666f); return t + t / 6000 * 4000; }      /* 0x1951C4、切り捨て 0x71B70 */
int prog_rule(int minutes, int day) { return minutes == 3 ? SAVE_WORK3 : minutes == 5 ? SAVE_WORK5 : minutes == 10 ? SAVE_WORK10 : day ? SAVE_ANOTHER : SAVE_NORMAL; }
int32_t prog_date(void) {
    time_t t = time(NULL); struct tm *m = localtime(&t); int y;
    if(!m) return 0;
    y = m->tm_year + 1900;
    return y < 2000 || y > 2127 ? 0 : y * 10000 + (m->tm_mon + 1) * 100 + m->tm_mday;
}
/* 新しい記録。自動保存ができない間は、その度に理由を知らせる: 出ている記録が、黙って消えないように */
static void record(void) { changed(); if(have_thread && (!autosave || state == PROG_REMOVED) && state != PROG_LOADING) complain(state, slot); }
static int bad_who(int driver, int vehicle) { return driver < 0 || driver > 11 || vehicle < 0 || vehicle > 3; }

int prog_top100(int city, int day, int cents) {                   /* 0x7CAE0。10 位から押し出された自分の記録は保存していないので数えない */
    int n = 1;
    if(city < 0 || city >= SAVE_CITIES) return 99;
    for(int i = 0; i < 100; i++) n += PROG_TOP100[i] > cents;
    for(int i = 0; i < SAVE_PLACES; i++) { const SaveRec *r = &D.arcade[city][day ? SAVE_ANOTHER : SAVE_NORMAL][i]; n += r->cabbie != SAVE_EMPTY && r->value > cents; }
    return n > 99 ? 99 : n;
}
void prog_arcade(int city, int rule, int cents, int driver, int vehicle, ProgResult *r) {
    SaveRec q = { cents < 0 ? 0 : cents > 99999999 ? 99999999 : cents, prog_date(), (uint8_t)driver, (uint8_t)vehicle };
    memset(r, 0, sizeof *r); r->pos = -1; r->cls = game_rank(q.value); r->level_old = r->level_new = prog_level();
    if(city < 0 || city >= SAVE_CITIES || rule < 0 || rule >= SAVE_RULES) return;
    if(q.value > 0 && !bad_who(driver, vehicle)) r->pos = save_insert(D.arcade[city][rule], SAVE_PLACES, &q, 0);
    r->rank = r->pos + 1;
    if(rule == SAVE_NORMAL || rule == SAVE_ANOTHER) r->top100 = prog_top100(city, rule == SAVE_ANOTHER, q.value);
    if(r->pos >= 0) record();
}
/* 目標値 (運転手 12) と同じ値なら自分が上 (0x7C580)。だから目標値のうち本当に良い物だけを数える */
static int ahead(int stage, int32_t v) {
    int n = 0, lo = save_lower_better(stage); int32_t k = key(stage, v);
    for(int i = 0; i < 3; i++) n += lo ? PROG_TARGET[stage][i] < k : PROG_TARGET[stage][i] > k;
    return n;
}
int prog_crazy_rank(int stage, int pos) {
    if(stage < 0 || stage >= SAVE_STAGES || pos < 0 || pos >= SAVE_RANKS || D.crazy[stage][pos].cabbie >= SAVE_EMPTY) return 0;
    return ahead(stage, D.crazy[stage][pos].value) + pos + 1;
}
void prog_crazy(int stage, int value, int driver, int vehicle, ProgResult *r) {
    memset(r, 0, sizeof *r); r->pos = r->cls = -1; r->level_old = r->level_new = prog_level();
    if(stage < 0 || stage >= SAVE_STAGES || value < 0 || bad_who(driver, vehicle)) return;
    SaveRec q = { value > 0xFFFFFF ? 0xFFFFFF : value, prog_date(), (uint8_t)driver, (uint8_t)vehicle }; int i = 0, lo = save_lower_better(stage); const SaveRec *t = D.crazy[stage];
    while(i < SAVE_RANKS && t[i].cabbie != SAVE_EMPTY && (lo ? t[i].value <= q.value : t[i].value >= q.value)) i++;
    i += ahead(stage, q.value) + 1;
    if(i > 5) return;                                             /* 元は目標値も含めて 5 位まで */
    r->first_clear = !save_cleared(&D, stage);
    r->pos = save_insert(D.crazy[stage], SAVE_RANKS, &q, lo); r->rank = i; r->level_new = prog_level();
    if(r->pos >= 0) record();
}

/* ================= 開放 ================= */
int prog_level(void) { return save_level(&D); }
int prog_unlock_dest_list(void) { return prog_level() >= 1; }
int prog_unlock_vehicles(void) { return prog_level() >= 2; }
int prog_unlock_day(void) { return prog_level() >= 3; }
int prog_unlock_drivers(void) { return prog_level() >= 4; }
int prog_stage_open(int s) { return s >= 0 && s < SAVE_STAGES && save_open(&D, s); }
int prog_stage_cleared(int s) { return s >= 0 && s < SAVE_STAGES && save_cleared(&D, s); }
uint32_t prog_open_stages(void) { uint32_t m = 0; for(int s = 0; s < SAVE_STAGES; s++) m |= (uint32_t)(!D.opt.locks || prog_stage_open(s)) << s; return m; }
uint32_t prog_cleared_stages(void) { uint32_t m = 0; for(int s = 0; s < SAVE_STAGES; s++) m |= (uint32_t)prog_stage_cleared(s) << s; return m; }
int prog_free_rides(void) { return !D.opt.locks || prog_unlock_vehicles(); }
int prog_dest_map(void) { return !D.opt.locks || prog_unlock_dest_list(); }
void prog_unlock_all(void) {
    for(int s = 0; s < SAVE_STAGES; s++) if(!save_cleared(&D, s)) D.crazy[s][0] = (SaveRec){ save_lower_better(s) ? 0xFFFFFF : 0, 0, SAVE_CHEAT, 0 };
    changed();
}

/* ================= 設定 -> 規則と音 ================= */
static int lim(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }
void prog_game_cfg(GameCfg *c, int day, int driver) {
    game_cfg_default(c);
    c->variant = day != 0; c->driver = driver; c->time_index = lim(D.opt.time_setting, PROG_MAX_TIME); c->difficulty = lim(D.opt.time_difficulty, PROG_MAX_DIFF);
}
int prog_start_time(int rule) {                                   /* 0x1953C4、0x1CB990 */
    return rule == SAVE_WORK3 ? 10800 : rule == SAVE_WORK5 ? 18000 : rule == SAVE_WORK10 ? 36000 : 4200 - 300 * lim(D.opt.time_setting, 8);
}
void prog_traffic(int arcade, int out[4]) {                       /* 0x1A6B94, 6BB4, 6BD4, 6BF4 */
    static const int16_t T[4][8] = { { 0, 1, 2, 3, 4, 5, 6, 8 }, { 12, 14, 16, 18, 20, 22, 23, 24 }, { 1080, 1020, 960, 900, 840, 780, 720, 660 }, { 360, 340, 320, 300, 280, 260, 240, 220 } };
    int i = arcade ? lim(D.opt.traffic_difficulty, 7) : 3;         /* 元は設定 8 を 8 で割った余りにして一番易しい段にしてしまう (0x86364)。ここでは一番難しい段 */
    for(int k = 0; k < 4; k++) out[k] = T[k][i];
}
int prog_bgm(int city, uint32_t rnd) { int b = D.opt.bgm[lim(city, 2)]; return b > 2 ? (int)(rnd % 3) : b; }
int prog_volume(int k) { return 255 * lim(k == PROG_VOL_MUSIC ? D.opt.vol_music : k == PROG_VOL_SE ? D.opt.vol_se : D.opt.vol_voice, 8) / 8; }
/* 0xAEFF0: the first 32 of 255 of a trigger are nothing, the rest is stretched. As a button it is down above 32 (0xAF088) */
static int trigger(int v) { return v < 32 ? 0 : (v - 32) * 255 / 223; }
void prog_pad(int rt, int lt, int a, int b, int y, ProgPad *p) {  /* 0x3FB72 (A)、0x3FBC4 (B) の図 */
    rt = trigger(rt); lt = trigger(lt);
    if(D.opt.pad_layout == 1) *p = (ProgPad){ a ? 255 : 0, b ? 255 : 0, rt > 32, lt > 32, y != 0 };
    else *p = (ProgPad){ rt, lt, b != 0, a != 0, y != 0 };        /* B = D gear, A = R gear, as in the original */
}
