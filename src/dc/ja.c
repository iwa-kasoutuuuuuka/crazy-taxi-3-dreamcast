/* ja.c - ja.h と docs/SMALL.md を参照。番地は元の default.xbe */
#include <kos.h>
#include <malloc.h>
#include <string.h>
#if __has_include(<dc/flashrom.h>)
#include <dc/flashrom.h>
#endif
#include "ja.h"
#include "ja_data.h"

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static struct { int n; struct { uint32_t tcw, tsp; pvr_ptr_t mem; } t[JA_TEX]; } S[JA_SETS];
static int lang = -1, forced = -1;

int ja_on(void) {
    if(forced >= 0) return forced;
    if(lang < 0) {
#ifndef FLASHROM_LANG_JAPANESE
        lang = 1;
#else
        flashrom_syscfg_t c;
        if(flashrom_get_syscfg(&c) == 0) lang = c.language == FLASHROM_LANG_JAPANESE;
        else lang = flashrom_get_region() == FLASHROM_REGION_JAPAN;             /* 設定が読めない本体 */
#endif
    }
    return lang;
}
void ja_force(int l) { forced = l; }

void ja_free(int set) {
    for(int i = 0; i < JA_TEX; i++) if(S[set].t[i].mem) pvr_mem_free(S[set].t[i].mem);
    memset(&S[set], 0, sizeof(S[set]));
}
static int pow2(uint32_t v) { return v >= 8 && v <= 1024 && !(v & (v - 1)); }
static int load(int set, const uint8_t *b, size_t size) {
    const uint32_t *h = (const uint32_t *)b;
    if(size < 64 || memcmp(b, "CTUI", 4) || h[1] != 1 || !h[2] || h[2] > JA_TEX || h[3] || h[4] != JA_DATA_ID || h[6] != size || h[5] > size || (h[5] & 31) || h[5] < 32 + 32 * h[2]) return 0;
    for(uint32_t i = 0; i < h[2]; i++) { const uint32_t *e = h + 8 + 8 * i; if(e[0] != (1u << 30 | 2u << 27) || !pow2(e[1]) || !pow2(e[2]) || (e[3] & 31) || (e[4] & 31) || e[3] < h[5] || e[3] > size || e[4] > size - e[3] || e[4] < 2048 + e[1] * e[2] / 4) return 0; }
    for(int i = 0; i < J_COUNT; i++) if(JPIC[i].set == set && (JPIC[i].tex >= h[2] || JPIC[i].x + JPIC[i].w > h[8 + 8 * JPIC[i].tex + 1] || JPIC[i].y + JPIC[i].h > h[8 + 8 * JPIC[i].tex + 2])) return 0;
    for(uint32_t i = 0; i < h[2]; i++) {
        const uint32_t *e = h + 8 + 8 * i; pvr_ptr_t m = pvr_mem_malloc(e[4]);
        if(!m) { ja_free(set); return 0; }
        pvr_txr_load(b + e[3], m, e[4]);
        S[set].t[i].mem = m; S[set].t[i].tcw = e[0] | (((uint32_t)(uintptr_t)m & 0x7fffff) >> 3); S[set].t[i].tsp = (uint32_t)(__builtin_ctz(e[1]) - 3) << 3 | (uint32_t)(__builtin_ctz(e[2]) - 3);
    }
    S[set].n = (int)h[2];
    return 1;
}
int ja_load(int set) {
    static const char *const fn[JA_SETS] = { "/cd/ja_menu.pak", "/cd/ja_hud.pak", "/cd/ja_card.pak", "/cd/ja_load.pak" };
    if(set < 0 || set >= JA_SETS || S[set].n) return 1;
    if(set != JA_MENU && set != JA_LOAD && !ja_on()) return 1;
    file_t f = fs_open(fn[set], O_RDONLY); int ok = 0;
    if(f == FILEHND_INVALID) { printf("CT3DC: no %s\n", fn[set]); return 0; }
    size_t n = fs_total(f); void *b = n > 64 && n < (1u << 20) ? memalign(32, (n + 31) & ~(size_t)31) : NULL;
    if(b && fs_read(f, b, n) == (ssize_t)n) ok = load(set, b, n);
    free(b); fs_close(f);
    if(!ok) printf("CT3DC: %s not used\n", fn[set]);
    return ok;
}

static void pic(int id, float x, float y, uint32_t c, ja_put_t put) {
    const ja_pic_t *p = &JPIC[id];
    if(S[p->set].n > p->tex) put(S[p->set].t[p->tex].tcw, S[p->set].t[p->tex].tsp, x, y, p->w, p->h, p->x, p->y, p->w, p->h, c);
}
static void at(int id, uint32_t c, ja_put_t put) { pic(id, JPIC[id].dx, JPIC[id].dy, c, put); }        /* 元の画面の位置 */

int ja_help_kind(int kind, ja_tile_t tile, ja_put_t put) {
    if(!ja_on() || !S[JA_MENU].n) return 0;
    for(int k = 0; k < N(JHELP); k++) if(JHELP[k].kind == kind) {
        for(int i = 0; i < JHELP[k].tiles; i++) tile(10.0f + 30.0f * (float)i, 406);
        at(JHELP[k].pic, 0xffffffffu, put); return 1;
    }
    return 0;
}
int ja_help(const char *en, ja_tile_t tile, ja_put_t put) {
    static const struct { const char *en; int kind; } T[4] = { { "Use the D-pad to select. / Press the A button to accept.", 0 }, { "Use the D-pad to select. / Use the D-pad to change.", 2 }, { "Use the D-pad to select.", 8 }, { "Use the D-pad to select. / Press the B button to cancel.", 16 } };
    for(int i = 0; i < N(T); i++) if(!strcmp(en, T[i].en)) return ja_help_kind(T[i].kind, tile, put);
    return 0;
}

/* 英文の始まり -> 絵。上から順に見る。カードの文は、元のハードディスクの文の中から同じ意味の物を選んだ */
static const struct { const char *en; uint16_t pic; } T[] = {
    { "Saving to memory card", J_SAVING }, { "No memory card. Play", J_NOSAVE }, { "Not enough free blocks", J_FULL }, { "The memory card", J_SAVEFAIL }, { "Unable to use the memory card", J_SAVEFAIL },
    { "Unable to save", J_SAVEFAIL }, { "Unable to load", J_LOADFAIL },
    { "No memory card", J_S_NOCARD }, { "No saved game", J_S_NONE }, { "There is no saved game", J_S_NONE }, { "This game is saved here", J_S_HERE }, { "Another saved game", J_S_ANOTHER }, { "Save of a newer version", J_S_NEWER },      /* 元に無い文 (ja_own.py) */
    { "OVERWRITE THE SAVED GAME?", J_S_OVER }, { "LOAD THE SAVED GAME?", J_S_LOAD }, { "Changes that are not saved", J_S_LOSE }, { "Records and options are replaced", J_S_REPLACE }, { "AUTOSAVE: OFF", J_S_AUTOOFF }, { "AUTOSAVE:", J_S_AUTO },
    { "The game has been saved", J_S_SAVED }, { "The game has been loaded", J_S_LOADED }, { "Please wait", J_S_WAIT }, { "ALL OPEN", J_O_ALL }, { "ORIGINAL", J_O_RULES },
    { "X:  CARRIAGE", J_X_HORSE }, { "X:  CAR", J_X_TAXI }, { "X:  BIKE", J_X_BIKE }, { "X:  STROLLER", J_X_BABY }, { "A B X Y L R: CAMERA", J_R_KEYS }, { "STICK: SPEED", J_R_TAPE },
    { "Checking...", J_LOADING }, { "The save is damaged", J_DAMAGED }, { "Unable to read", J_LOADFAIL }, { "Free blocks", J_FREE },      /* SAVE & LOAD */
    { "Return to Menu?", J_TOMENUQ }, { "Return to Menu", J_TOMENU }, { "Replay the last run", J_WATCHRUN }, { "Save the last run", J_SAVERUN }, { "Delete this replay?", J_DELETEQ }, { "Do you wish to delete this replay?", J_DELETEQ },
    { "Delete the highlighted replay and then save", J_DELSAVE }, { "Delete the highlighted replay", J_DELETE }, { "Watch the highlighted replay", J_WATCH }, { "Not enough room for the replay", J_RPFULL }, { "YES", J_YES }, { "NO", J_NO },
};
static int find(const char *s) {
    if(!strncmp(s, "The saved game on ", 18)) return strstr(s, "damaged") ? J_DAMAGED : strstr(s, "newer") ? J_S_NEWER : J_LOADFAIL;
    for(int i = 0; i < N(T); i++) { size_t n = strlen(T[i].en); if(!strncmp(s, T[i].en, n) && (n > 3 || !s[n])) return T[i].pic; }        /* YES と NO は全部が同じ時だけ */
    return -1;
}
int ja_text(const char *en, float x, float y, int align, uint32_t c, ja_put_t put) {
    int id = ja_on() ? find(en) : -1;
    if(id < 0 || S[JPIC[id].set].n <= JPIC[id].tex) return 0;
    pic(id, align == 1 ? x - (float)(JPIC[id].w / 2) : align == 2 ? x - JPIC[id].w : x, y + JPIC[id].dy, c, put);
    return 1;
}
int ja_text_width(const char *en) { int id = ja_on() ? find(en) : -1; return id < 0 || S[JPIC[id].set].n <= JPIC[id].tex ? 0 : JPIC[id].w; }
int ja_warn(int w, ja_put_t put) {              /* 位置は 0x53F90 (179,240)、0x54079、0x54109、0x54199 */
    static const struct { uint16_t pic; int16_t x, y; } W[4] = { { J_W_PICKUP, 179, 240 }, { J_W_WRONG, 217, 240 }, { J_W_EXIT, 222, 90 }, { J_W_BRAKE, 248, 90 } };
    if(!ja_on() || !S[JA_HUD].n || w < 0 || w > 3) return 0;
    pic(W[w].pic, (float)(W[w].x + JPIC[W[w].pic].dx), (float)(W[w].y + JPIC[W[w].pic].dy), 0xffffffffu, put);
    return 1;
}

int ja_hints(ja_put_t put) {
    if(!S[JA_LOAD].n) return 0;
    at(ja_on() ? J_HINTJ0 : J_HINTE0, 0xffffffffu, put); at(ja_on() ? J_HINTJ1 : J_HINTE1, 0xffffffffu, put);
    return 1;
}
const char *ja_card(const char *en) {
    if(ja_on() && S[JA_CARD].n) for(int i = 0; i < N(JCARD); i++) if(!strcmp(en, JCARD[i].en)) return JCARD[i].ja;
    return en;
}
int ja_card_width(int ch) { ch -= 0x80; return ch >= 0 && ch < N(JCARDPIC) ? JPIC[JCARDPIC[ch]].w : 0; }
void ja_card_put(int ch, float x, float y, float k, uint32_t c, ja_put_t put) {
    if(!ja_card_width(ch)) return;
    const ja_pic_t *p = &JPIC[JCARDPIC[ch - 0x80]];
    if(S[p->set].n > p->tex) put(S[p->set].t[p->tex].tcw, S[p->set].t[p->tex].tsp, x, y, p->w * k, p->h * k, p->x, p->y, p->w, p->h, c);
}
int ja_note(const char *en, uint16_t *buf, int stride) {
    static const uint16_t grey[4] = { 0, 0x528a, 0xad55, 0xffff };
    if(ja_on()) for(int i = 0; i <= N(JNOTE); i++) {
        const char *s = i < N(JNOTE) ? JNOTE[i].en : JNOTE_SAVE.en; const uint8_t *bits = i < N(JNOTE) ? JNOTE[i].bits : JNOTE_SAVE.bits; const int w = i < N(JNOTE) ? JNOTE[i].w : JNOTE_SAVE.w;      /* w は 4 の倍数 */
        if(strncmp(en, s, strlen(s)) || w > stride) continue;
        for(int y = 0; y < JNOTE_H; y++, buf += stride) for(int x = 0; x < w; x += 4) { const unsigned b = *bits++; if(b) for(int k = 0; k < 4; k++) buf[x + k] = grey[b >> 2 * k & 3]; }
        return 1;
    }
    return 0;
}

static void lines(float x, float y, const char *s, ja_line_t text) {
    char b[80];
    while(*s) {
        size_t n = strcspn(s, "\n"), k = n < sizeof(b) ? n : sizeof(b) - 1;
        memcpy(b, s, k); b[k] = 0; text(x, y, b); y += 21; s += n + (s[n] == '\n');
    }
}
void ja_brief(int id, int advice, int pad_b, ja_put_t put, ja_line_t text) {
    if(id < 0 || id >= 25 || !S[JA_MENU].n) return;
    at(advice ? J_H_ADVICE : J_H_RULE, 0xffffffffu, put);
    if(ja_on()) {
        at(J_Y_JA, 0xffffffffu, put);
        at(advice ? JSTAGE[id].advice : JSTAGE[id].rule, 0xffffffffu, put);
        if(advice) at(JSTAGE[id].how[!!pad_b], 0xffffffffu, put);
    } else {
        text(462, 296, "Y button");
        lines(173, 315, advice ? JSTAGE[id].e_advice : JSTAGE[id].e_rule, text);
        if(advice) lines(173, 361, pad_b && id < 3 ? JHOW_B[id] : JSTAGE[id].e_how, text);
    }
}
