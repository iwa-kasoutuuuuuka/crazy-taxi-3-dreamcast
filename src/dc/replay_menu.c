/* replay_menu.c - replay_menu.h と docs/REPLAY2.md を参照 */
#include <kos.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "progress.h"
#include "crazyx_ref.h"
#include "replay_card.h"
#include "replay_menu.h"
#include "ja.h"
#define T ja_card                                                 /* 日本語の本体では日本語 (docs/DEST.md)。printf には使わない */

enum { S_LIST, S_ITEM, S_ERASE, S_SIZE, S_PACK, S_WORK, S_TEXT };   /* 一覧、1本の操作、削除の確認、大きさ、書き直し中、カードの仕事中、知らせ */
enum { W_LIST, W_SAVE, W_LOAD, W_DELETE };
enum { Q_BEST, Q_SMALL, Q_TINY, Q_COUNT };                        /* そのまま、間隔を2倍、さらにほかの車なし */
#define SHORTEST 600                                              /* これより短くしか入らないなら出さない(10秒) */
#define COARSE_PART 66                                            /* 間隔8にした時の大きさの見積もり(%)。実測は62〜63 */
static struct {
    const RpyRec *last; int state, cursor, frame, slot, cards, work, wanted, item, q, dead;      /* wanted: 頼んだがまだ受け付けられていない */
    RcList list; int listed;                                      /* listed: list は今のカードの物 */
    RpyRec out; uint8_t *mem; RpyPlay *play; int packed;          /* 書く記録。mem = 間隔を替えた時の領域 */
    void *own; const void *rpy; size_t len;
    char row[RC_ITEMS + 2][80], head[80], text[2][72]; int n; uint8_t off[RC_ITEMS + 2];
} S;

static const char *driver(int car) { static const char *const n[12] = { "ANGEL", "BIXBITE", "VENUS", "ZAX", "SLASH", "ICEMAN", "CINNAMON", "HOT-D", "AXEL", "B.D.JOE", "GENA", "GUS" }; return n[car >= 0 && car < 12 ? car : 0]; }
static const char *message(RcErr e) {
    switch(e) {
        case RC_NOCARD: return "THERE IS NO MEMORY CARD."; case RC_REMOVED: return "THE MEMORY CARD WAS REMOVED."; case RC_FORMAT: return "THE MEMORY CARD IS NOT FORMATTED.";
        case RC_FULL: return "NOT ENOUGH FREE BLOCKS."; case RC_CHANGED: return "THE MEMORY CARD WAS CHANGED."; case RC_GONE: return "THE REPLAY IS NOT THERE ANY MORE.";
        case RC_BROKEN: return "THIS REPLAY IS DAMAGED."; case RC_NEWER: return "THIS REPLAY WAS MADE BY A NEWER VERSION."; case RC_CANCEL: return "STOPPED. NOTHING WAS CHANGED."; case RC_MEM: return "NOT ENOUGH MEMORY.";
        default: return "UNABLE TO USE THE MEMORY CARD.";
    }
}
static int mask(void) { int m = 0; for(int i = 0; i < PROG_SLOTS; i++) m |= rcCard(i) << i; return m; }
static void go(int s, int cursor) { S.state = s; S.cursor = cursor; S.frame = 0; }
static void say(const char *a, const char *b) { snprintf(S.text[0], sizeof S.text[0], "%s", T(a)); snprintf(S.text[1], sizeof S.text[1], "%s", T(b)); go(S_TEXT, 0); }
static void drop(void) { free(S.mem); free(S.play); S.mem = NULL; S.play = NULL; S.packed = 0; }
static uint64_t began;
static void start(int w) { began = timer_ms_gettime64(); S.work = w; S.wanted = 1; S.dead = 0; go(S_WORK, 0); }
static void rescan(void) { S.listed = 0; start(W_LIST); }
static int saveRow(void) { return S.last && S.listed; }           /* 一覧の先頭に「保存」がある */

static void clockText(char *b, size_t n, int ticks) { snprintf(b, n, "%d:%02d", ticks / 3600, ticks / 60 % 60); }
static void put(int i, int off, const char *s) { snprintf(S.row[i], sizeof S.row[i], "%s", s); S.off[i] = (uint8_t)off; }
/* 保存の3つの選び方。入る長さ(1/60秒)を返す。0 = 入らない */
static int fits(int q, RpyRec *out, int *blocks) {
    const size_t cap = rcBytes(S.list.room); const int all = (int)rpyRecTicks(S.last); RpyRec bare = *S.last; bare.acts = NULL;
    if(q == Q_BEST) { int t = rpyRecFit(out, S.last, cap) ? (int)rpyRecTicks(out) : 0; *blocks = rcBlocks(rpySaveSize(out)); return t >= SHORTEST || t == all ? t : 0; }
    { size_t full = rpySaveSize(&bare) / 100 * COARSE_PART + RPY_BLOCK + (q == Q_SMALL ? rpySaveSize(S.last) - rpySaveSize(&bare) : 0); int t = full <= cap ? all : (int)((float)all * (float)cap / (float)full); *blocks = rcBlocks(full < cap ? full : cap); return S.list.room > 4 && (t >= SHORTEST || t == all) ? t : 0; }
}
static void rows(void) {                                          /* 今の画面の行を作る */
    char a[12], b[12], s[80]; S.n = 0; S.head[0] = 0;
    switch(S.state) {
        case S_LIST:
            if(!S.cards) { snprintf(S.head, sizeof S.head, "%s", T("NO MEMORY CARD")); }
            else if(S.listed && S.list.err == RC_OK) snprintf(S.head, sizeof S.head, T("< MEMORY CARD %s >   FREE %d"), prog_slot_name(S.slot), S.list.free_blocks);
            else snprintf(S.head, sizeof S.head, T("< MEMORY CARD %s >"), prog_slot_name(S.slot));
            if(!S.listed) break;
            if(saveRow()) put(S.n++, S.list.err != RC_OK, T("SAVE THE LAST DRIVE"));
            if(S.list.err != RC_OK) { snprintf(S.text[1], sizeof S.text[1], "%s", T(message(S.list.err))); break; }
            for(int i = 0; i < S.list.count; i++) {
                static const char *const city[3] = { "WEST COAST", "GLITTER OASIS", "SMALL APPLE" }; const RcItem *q = &S.list.item[i]; const CxStage *x = q->stage >= 0 ? cx_stage(q->stage) : NULL;
                if(q->err != RC_OK) snprintf(s, sizeof s, "%s  %s", q->name, T(q->err == RC_NEWER ? "NEWER VERSION" : "DAMAGED"));
                else { clockText(a, sizeof a, q->ticks); snprintf(s, sizeof s, "%02u/%02u %s%.3s %s %s", (unsigned)(q->date / 100 % 100), (unsigned)(q->date % 100), x ? "CRAZY X " : city[q->city], x ? x->name : "", driver(q->car < 12 ? q->car : q->rider), a); }
                put(S.n++, 0, s);
            }
            break;
        case S_ITEM: case S_ERASE: {
            const RcItem *q = &S.list.item[S.item]; snprintf(S.head, sizeof S.head, "%s", S.row[RC_ITEMS + 1]);
            if(S.state == S_ERASE) { put(0, 0, T("KEEP IT")); put(1, 0, T("ERASE IT")); S.n = 2; break; }
            put(0, q->err != RC_OK, T("PLAY")); put(1, 0, T("ERASE")); S.n = 2; break; }
        case S_SIZE:
            clockText(b, sizeof b, (int)rpyRecTicks(S.last)); snprintf(S.head, sizeof S.head, T("LAST DRIVE %s   ROOM FOR %d BLOCKS"), b, S.list.room);
            for(int q = 0; q < Q_COUNT; q++) {
                static const char *const name[Q_COUNT] = { "BEST", "SMALL", "SMALL, NO OTHER CARS" }; RpyRec t; int bl, k = fits(q, &t, &bl), all = k == (int)rpyRecTicks(S.last);
                clockText(a, sizeof a, k);
                if(!k) snprintf(s, sizeof s, T("%s   NO ROOM"), T(name[q])); else snprintf(s, sizeof s, T("%s   %s%s   %s%d BLOCKS"), T(name[q]), T(all ? "ALL " : q ? "LAST ABOUT " : "LAST "), a, q ? T("ABOUT ") : "", bl);
                put(S.n++, !k, s);
            }
            break;
        case S_PACK: snprintf(S.head, sizeof S.head, "%s", T("MAKING THE FILE SMALLER")); break;
        case S_WORK: { static const char *const w[4] = { "READING THE MEMORY CARD", "SAVING", "LOADING", "ERASING" };
            snprintf(S.head, sizeof S.head, T("%s   MEMORY CARD %s"), T(w[S.work]), prog_slot_name(S.slot)); break; }
        default: break;
    }
    if(S.state <= S_SIZE) put(S.n++, 0, T(S.state == S_LIST ? "EXIT" : "BACK"));
    if(S.cursor >= S.n) S.cursor = S.n ? S.n - 1 : 0;
}

void rmInit(const RpyRec *last) {
    drop(); free(S.own); memset(&S, 0, sizeof S); ja_load(JA_CARD);
    S.last = last && rpySaveSize(last) ? last : NULL; S.cards = mask(); S.slot = prog_slot();
    if(S.slot < 0 || !(S.cards >> S.slot & 1)) for(S.slot = 0; S.slot < PROG_SLOTS - 1 && !(S.cards >> S.slot & 1); S.slot++) {}
    if(S.cards) rescan(); else go(S_LIST, 0);
    rows();
}
int rmQuit(void) {
    const void *r; size_t n;
    if(S.state == S_WORK && !S.wanted) { rcCancel(); S.dead = 1; if(!rcStep()) return 0; if(S.work == W_LOAD) free(rcTake(&r, &n)); }
    drop(); free(S.own); memset(&S, 0, sizeof S); return 1;
}
static void finished(RcErr e) {
    static const char *const w[4] = { "list", "save", "load", "delete" }; char a[12], b[72];
    printf("CARD %s %s: error %d, %lu ms\n", w[S.work], prog_slot_name(S.slot), e, (unsigned long)(timer_ms_gettime64() - began));
    if(S.work == W_LIST) { if(e == RC_CANCEL) { S.listed = 0; go(S_LIST, 0); return; } S.list = *rcResult(); S.list.err = e; S.listed = 1; go(S_LIST, 0); return; }
    if(S.work == W_SAVE) {
        clockText(a, sizeof a, (int)rpyRecTicks(&S.out)); snprintf(b, sizeof b, T("%s, %d BLOCKS ON MEMORY CARD %s"), a, rcBlocks(rpySaveSize(&S.out)), prog_slot_name(S.slot));
        drop(); S.listed = 0; if(e == RC_OK) say("THE REPLAY HAS BEEN SAVED.", b); else say(message(e), e == RC_CANCEL ? "" : "THE REPLAY WAS NOT SAVED.");
        return;
    }
    if(S.work == W_DELETE) { S.listed = 0; if(e == RC_OK) say("THE REPLAY HAS BEEN ERASED.", ""); else say(message(e), e == RC_BROKEN ? "PLEASE ERASE IT WITH THE FILE MANAGER OF THE CONSOLE." : ""); return; }
    if(e == RC_OK) {
        S.own = rcTake(&S.rpy, &S.len); if(!S.play) S.play = malloc(sizeof *S.play);
        if(!S.play) e = RC_MEM; else if(!rpyOpen(S.play, S.rpy, S.len)) e = RC_BROKEN;
        drop(); if(e == RC_OK) return;
        free(S.own); S.own = NULL;
    }
    if(e == RC_CANCEL) go(S_LIST, 0); else say(message(e), "");
}
static uint32_t voice;
uint32_t rmVoice(void) { uint32_t v = voice; voice = 0; return v; }
int rmFast(void) { return S.state == S_LIST; }
int rmStep(uint32_t p, int *sound) {
    int ok = (p & (UI_BTN_A | UI_BTN_START)) != 0, back = (p & UI_BTN_B) != 0, old = S.cursor, m;
    *sound = MENU_SND_NONE; S.frame++;
    if(S.state == S_WORK) {                                       /* 頼む -> 待つ */
        if(S.wanted) {
            const char *name = S.list.item[S.item].name;
            if(back && (S.work == W_SAVE || S.work == W_LOAD)) { S.wanted = 0; finished(RC_CANCEL); *sound = MENU_SND_CANCEL; }
            else if(S.work == W_LIST ? rcList(S.slot) : S.work == W_SAVE ? rcSave(S.slot, &S.out) : S.work == W_LOAD ? rcLoad(S.slot, name) : rcDelete(S.slot, name)) S.wanted = 0;
        } else if(rcStep()) { finished(rcError()); if(S.own) return RM_PLAY; }
        else if(back && !S.dead && (S.work == W_SAVE || S.work == W_LOAD)) { rcCancel(); S.dead = 1; *sound = MENU_SND_CANCEL; }
        rows(); return RM_NONE;
    }
    if(S.state == S_PACK) {
        if(back) { drop(); go(S_SIZE, S.q); *sound = MENU_SND_CANCEL; }
        else if(rpyRecCopy(&S.out, S.play, 240)) {                /* 1回 1/60秒の数分の1 */
            RpyRec t = S.out; free(S.play); S.play = NULL;
            if(rpyRecFit(&S.out, &t, rcBytes(S.list.room))) start(W_SAVE); else { drop(); say(message(RC_FULL), ""); }
        }
        rows(); return RM_NONE;
    }
    if(S.state == S_TEXT) { if(ok || back) { *sound = MENU_SND_OK; if(S.cards) rescan(); else go(S_LIST, 0); rows(); } return RM_NONE; }

    if((m = mask()) != S.cards) {                                 /* 抜き差し */
        S.cards = m;
        if(!(m >> S.slot & 1)) { if(m) for(S.slot = 0; !(m >> S.slot & 1); S.slot++) {} S.listed = 0; if(m) rescan(); else go(S_LIST, 0); rows(); return RM_NONE; }
        if(!S.listed) { rescan(); rows(); return RM_NONE; }
    }
    if(p & UI_BTN_AGAIN && (p & UI_BTN_UP ? !old : p & UI_BTN_DOWN && old == S.n - 1)) return RM_NONE;      /* 押し続けた時は端で止まる (0x40FF0) */
    if(p & UI_BTN_UP) S.cursor = (S.cursor + S.n - 1) % S.n;
    if(p & UI_BTN_DOWN) S.cursor = (S.cursor + 1) % S.n;
    if(S.cursor != old) { *sound = MENU_SND_MOVE; return RM_NONE; }
    if(S.state == S_LIST && p & (UI_BTN_LEFT | UI_BTN_RIGHT)) {
        int d = p & UI_BTN_LEFT ? -1 : 1;
        for(int s = S.slot + d; s >= 0 && s < PROG_SLOTS; s += d) if(m >> s & 1) { S.slot = s; *sound = MENU_SND_MOVE; rescan(); rows(); break; }
        return RM_NONE;
    }
    if(back || (ok && S.cursor == S.n - 1)) {
        *sound = MENU_SND_CANCEL;
        if(S.state == S_LIST) return RM_EXIT;
        if(S.state == S_ERASE) go(S_ITEM, 1); else go(S_LIST, S.state == S_ITEM ? S.item + saveRow() : 0);
        rows(); return RM_NONE;
    }
    if(!ok) return RM_NONE;
    if(S.off[S.cursor]) { *sound = MENU_SND_CANCEL; return RM_NONE; }
    *sound = MENU_SND_OK;
    switch(S.state) {
        case S_LIST:
            if(saveRow() && S.cursor == 0) { go(S_SIZE, 0); break; }
            S.item = S.cursor - saveRow(); memcpy(S.row[RC_ITEMS + 1], S.row[S.cursor], sizeof S.row[0]); go(S_ITEM, 0); break;
        case S_ITEM: if(S.cursor == 0) { start(W_LOAD); voice = 0x101007A; } else { go(S_ERASE, 0); voice = 0x101005C; } break;      /* 0x70FED 再生、0x70F60 消す前の問い */
        case S_ERASE: if(S.cursor == 1) start(W_DELETE); else go(S_ITEM, 1); break;
        case S_SIZE: {
            int bl; S.q = S.cursor; drop();
            if(S.q == Q_BEST) { fits(Q_BEST, &S.out, &bl); start(W_SAVE); break; }
            size_t n = (rpySaveSize(S.last) / 100 * COARSE_PART / RPY_BLOCK + 6) * RPY_BLOCK;      /* 足りなければ輪が古い方を捨てる */
            S.mem = memalign(32, n); S.play = malloc(sizeof *S.play);
            if(!S.mem || !S.play || !rpyOpenRec(S.play, S.last) || !rpyRecInit(&S.out, S.mem, n, RPY_RING)) { drop(); say(message(RC_MEM), ""); break; }
            S.out.step = RPY_COARSE; S.out.acts = S.q == Q_SMALL ? S.last->acts : NULL; S.out.tick = S.play->first; go(S_PACK, 0); break; }
        default: break;
    }
    rows(); return RM_NONE;
}
void rmDraw(void) {
    const char *row[RC_ITEMS + 2]; char foot[2][72]; float part = -1;
    for(int i = 0; i < S.n; i++) row[i] = S.row[i];
    foot[0][0] = foot[1][0] = 0;
    if(S.state == S_TEXT) { memcpy(foot, S.text, sizeof foot); if(S.frame % 60 < 40) snprintf(S.head, sizeof S.head, "%s", T("PRESS THE A BUTTON")); else S.head[0] = 0; }
    else if(S.state == S_LIST && S.listed && S.list.err != RC_OK) snprintf(foot[0], sizeof foot[0], "%s", T(message(S.list.err)));
    else if(S.state == S_LIST && S.listed && S.list.more) snprintf(foot[1], sizeof foot[1], T("AND %d MORE"), S.list.more);
    else if(S.state == S_ERASE && T("ERASE THIS REPLAY?")[0] != 'E') snprintf(foot[0], sizeof foot[0], "%s", T("ERASE THIS REPLAY?"));      /* 日本語では行が「いいえ」と「はい」なので、元の問いの文を足す */
    else if(S.state == S_PACK) part = S.play && S.play->end > S.play->first ? (S.play->tick - (float)S.play->first) / (float)(S.play->end - S.play->first) : 0;
    else if(S.state == S_WORK && S.work != W_LIST) {
        part = S.wanted ? 0 : (float)rcPercent() * .01f;
        snprintf(foot[0], sizeof foot[0], "%s", T(S.wanted ? "PLEASE WAIT." : S.dead ? "STOPPING..." : S.work == W_LOAD ? "B: STOP" : "DO NOT REMOVE THE CARD OR TURN THE POWER OFF."));
        if(S.work == W_SAVE && !S.dead) snprintf(foot[1], sizeof foot[1], "%s", T("B: STOP"));
    }
    ui_panel_draw(S.head, row, S.n, S.cursor, S.off, S.frame, foot[0], foot[1], part);
}
uint32_t rmTest(int frame) {                                      /* 自己試験: 保存(大きさ3種を順に)、最後の1本を再生 */
    static int run, saved; if(frame == 0) { run++; saved = 0; }
    if(frame % 70 != 69 || S.state == S_WORK || S.state == S_PACK) return 0;
    if(S.state == S_TEXT) { saved = 1; return UI_BTN_A; }
    if(S.state == S_SIZE) return S.cursor < run % 3 ? UI_BTN_DOWN : S.off[S.cursor] ? UI_BTN_B : UI_BTN_A;
    if(S.state == S_LIST && (saved || !saveRow())) return S.cursor < S.n - 2 ? UI_BTN_DOWN : UI_BTN_A;
    return UI_BTN_A;
}
int rmNumber(void) { const char *s = S.list.item[S.item].name; return S.item < S.list.count && strlen(s) >= 10 ? (s[7] - '0') * 100 + (s[8] - '0') * 10 + s[9] - '0' : -1; }
void *rmFile(const void **rpy, size_t *len) { void *o = S.own; *rpy = S.rpy; *len = S.len; S.own = NULL; return o; }
