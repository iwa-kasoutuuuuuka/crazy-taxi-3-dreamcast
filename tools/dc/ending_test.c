/* ending.c を PC で動かす。元のコードの記録 (build/work_end/ref) と比べる描画列を out へ書く。比べるのは tools/dc/ending_test.py */
#include <kos.h>
#include <unistd.h>
#include "ending.h"
#include "progress.h"
extern size_t tn, vram_limit; extern int bad, live; void dump(const char *);
static pvr_dr_state_t dr; static SaveData D; static int maxta, quads_max;
const SaveData *prog_data(void) { return &D; }
int32_t prog_pack_time(int f) { int t = (int)((float)f * 1.6666666f); return t + t / 6000 * 4000; }
static uint8_t file[1 << 20] __attribute__((aligned(32)));
static size_t slurp(const char *n) { int f = fs_open(n, 0); size_t k = f < 0 ? 0 : (size_t)fs_read(f, file, sizeof file); if(f >= 0) fs_close(f); return k; }
static void out(const char *n) { char b[64]; snprintf(b, 64, "out/%s.ta", n); dump(b); if(strncmp(n, "clear_200", 9) && strncmp(n, "ask0", 4) && strncmp(n, "fail", 4) && strncmp(n, "ded_100", 7) && strcmp(n, "roll_1555") && strcmp(n, "roll_4354") && strcmp(n, "note0_40") && strcmp(n, "note0_162") && strcmp(n, "note1_99") && strcmp(n, "note1_60") && strcmp(n, "note2_162") && strcmp(n, "note2_90") && strcmp(n, "note3_162") && strcmp(n, "note3_78") && truncate(b, (off_t)(4 + tn))) bad++; }     /* 絵にする物だけ VRAM も残す */
#define DRAW(call) do { tn = 0; int k_ = 0; for(int l = 0; l < 3; l++) k_ += call; if(k_ != (int)tn) { printf("size mismatch %s\n", #call); bad++; } if(k_ > maxta) maxta = k_; } while(0)
int main(void) {
    static const char *P[END_SETS] = { "note0", "note1", "note2", "note3", "roll", "stage" }; char b[96];
    setvbuf(stdout, NULL, _IOLBF, 0);
    end_note_t n; end_note_init(&n, 0); end_note_step(&n); DRAW(end_note_draw(&n, &dr, l)); if(tn) { printf("drew without data\n"); bad++; }
    for(int i = 0; i < END_SETS; i++) {
        snprintf(b, sizeof b, "data/%s.pak", P[i]); size_t k = slurp(b); uint32_t *w = (uint32_t *)file; int ok = 0;
        for(size_t c = 0; c < k; c += c < 1200 ? 4 : k / 50 + 32) ok += end_load_mem(i, file, c);                       /* 途中で切れた物、壊れた見出し */
        for(int c = 0; c < 7; c++) for(int v = 0; v < 3; v++) { uint32_t s = w[c]; w[c] = v == 0 ? ~s : v == 1 ? 0 : 0x7fffffe0; if(w[c] != s && end_load_mem(i, file, k)) { if(c < 8) ok++; } w[c] = s; }
        if(ok) { printf("%s: accepted %d bad files\n", P[i], ok); bad++; }
        end_free(i);
        vram_limit = 20000; if(end_load_file(i, b)) { printf("no VRAM accepted\n"); bad++; } vram_limit = 8 << 20;
        if(!end_load_file(i, b) || !end_loaded(i)) { printf("load %s failed\n", b); return 1; }
    }
    if(end_load_file(0, "data/none.pak") || end_loaded(-1) || end_loaded(END_SETS)) bad++;
    for(int k = 0; k < 4; k++) {
        end_note_init(&n, k); FILE *f; snprintf(b, sizeof b, "out/note%d.txt", k); f = fopen(b, "w"); int over = 0, t = 0;
        while(!over) {
            over = end_note_step(&n); for(int i = 0; i < n.nsnd; i++) fprintf(f, "%d %x\n", t, (unsigned)n.snd[i]);
            DRAW(end_note_draw(&n, &dr, l)); snprintf(b, sizeof b, "note%d_%d", k, t); if(t < 170 && (t < 100 || t % 9 == 0)) out(b); t++;
        }
        fprintf(f, "end %d\n", t); fclose(f); if(!end_note_step(&n)) bad++;
    }
    static const int F[] = { 62, 70, 100, 300, 311, 622, 933, 1244, 1555, 1866, 2177, 2488, 2799, 3110, 3421, 3732, 4043, 4354, 4665, 4976, 5287, 5598, 5909, 6220, 6531, 6842, 7153, 7464 };
    for(int c = 0; c < 3; c++) {
        end_show_t s; int ev = 0, i = 0; end_show_init(&s, c);
        for(;;) { ev = end_show_step(&s, 0); DRAW(end_show_draw(&s, &dr, l));
            if(ev) printf("city %d frame %d count %d ev %d voice %x\n", c, s.frame, s.count, ev, (unsigned)s.voice);
            if(!c && i < (int)(sizeof F / sizeof *F) && s.state == END_SHOW_ROLL && s.frame == F[i]) { i++; snprintf(b, sizeof b, "roll_%d", s.frame); out(b); }
            if(!c && s.state == END_SHOW_THANKS && (s.count == 5 || s.count == 9 || s.count == 12 || s.count == 100 || s.count == 165)) { snprintf(b, sizeof b, "ded_%d", s.count); out(b); }
            if(ev & END_EV_OVER) break; }
        end_show_init(&s, c); for(int k = 0; k < 500; k++) end_show_step(&s, 0);
        if(end_show_step(&s, 1) != (END_EV_QUIET | END_EV_OVER) || end_show_step(&s, 0) != END_EV_OVER) { printf("skip\n"); bad++; }
    }
    for(int s = 0; s < SAVE_STAGES; s++) for(int r = 0; r < SAVE_RANKS; r++) D.crazy[s][r].cabbie = SAVE_EMPTY;
    for(int s = -1; s <= SAVE_STAGES; s++) for(int v = 0; v < 40000; v += 3331) { end_clear_t c; end_clear_init(&c, s, v, v % 6); end_clear_voice(&c); for(int t = 0; t < 300; t += 13) DRAW(end_clear_draw(&c, t, &dr, l)); }
    static const int G[] = { 0, 30, 60, 61, 62, 63, 64, 65, 200 };
    end_clear_t c = { 5, 1234, 1, { { 1234, 0, 0 }, { 1500, 8, 1 }, { 2000, 12, 0 } } }; for(int i = 0; i < 9; i++) { DRAW(end_clear_draw(&c, G[i], &dr, l)); snprintf(b, sizeof b, "clear_%d", G[i]); out(b); }
    end_clear_t c2 = { 2, 5000, 2, { { 3000, 3, 2 }, { 5000, 0, 3 }, { 6001, 11, 0 } } }; DRAW(end_clear_draw(&c2, 100, &dr, l)); out("clear2_100");
    end_clear_t c7 = { 7, 77, 3, { { 100, 10, 0 }, { 90, 11, 3 }, { 77, 0, 0 } } }; DRAW(end_clear_draw(&c7, 100, &dr, l)); out("clear7_100");
    end_clear_t c0 = { 0, 12345, 0, { { 100000, 10, 0 }, { 90000, 11, 3 }, { 30077, 0, 0 } } }; DRAW(end_clear_draw(&c0, 100, &dr, l)); out("clear0_100");
    D.crazy[5][0] = (SaveRec){ 600, 0, 4, 2 }; D.crazy[5][1] = (SaveRec){ 9000, 0, SAVE_CHEAT, 0 }; end_clear_init(&c, 5, 600, 1); for(int i = 0; i < 3; i++) printf("top %d: %d %d %d\n", i, (int)c.top[i].value, c.top[i].cabbie, c.top[i].vehicle);
    DRAW(end_fail_draw(&dr, l)); out("fail"); DRAW(end_ask_draw(0, 0, &dr, l)); out("ask0"); DRAW(end_ask_draw(1, 0, &dr, l)); out("ask1");
    for(int i = 0; i < END_SETS; i++) end_free(i);
    if(live) { printf("%d textures left\n", live); bad++; }
    printf("bad %d, largest list %d bytes\n", bad, maxta); (void)quads_max; return bad != 0;
}
