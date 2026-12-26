/* script.h - the player: reads an input script, sets the pads. The only reader: host.c (PC, regression check and soak test) and tools/soak/dc/dcscript.h (Dreamcast, built by tools/soak/build_dc.sh). Words: docs/SOAK.md.
 * The including file gives: clk, LOGN, LINES, want_all, printf (plain), finish(code), at_title(), mark(compare), mem_report(text), set_machine("key=value") */
static uint32_t rs = 1; static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; return rs ^= rs << 5; }     /* one stream for the script */
static double kv(const char *s) { const char *q = strchr(s, '='); return q ? atof(q + 1) : 0; }
/* ---------------------------------------------------------------- log */
static char lg[LOGN + 4096]; static size_t ln, lp;      /* everything the game said; the script has read up to lp */
static int script_over, screen_now = -1;                             /* menu picture on show, -1 = something else */
static void heard(const char *s);
static double moved_at, at_ease;
int host_left = -1;                                      /* "set left=N": N seconds on the clock of the city from now on (steps.h) */
#ifdef SOAK
#include "window.h"
static double pressed_at; static int n_back, n_again;    /* sections of the script left out because the game refused the round and went back to its title; buttons pressed once more */
#endif
int host_printf(const char *f, ...) {
    char b[2048]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof b, f, a); va_end(a);
    if(n > 2047) n = 2047;
    if(ln + n > LOGN) { size_t k = ln / 2; memmove(lg, lg + k, ln - k); ln -= k; lp = lp > k ? lp - k : 0; }
    memcpy(lg + ln, b, n + 1); ln += n; heard(b);
    if(want_all || (strncmp(b, "STEP", 4) && (strncmp(b, "CT3DC: ", 7) || b[9] != ' ' || !strstr(b, "fps") || (int)clk % 30 == 0))) fprintf(stdout, "[%.2f] %s%s", clk, b, n && b[n - 1] == '\n' ? "" : "\n");
    if(!strncmp(b, "MENU screen ", 12)) screen_now = atoi(b + 12); else if(!strncmp(b, "OPTIONS left", 12)) screen_now = 1; else if(!strncmp(b, "MENU start", 10) || !strncmp(b, "OPTIONS screen", 14) || !strncmp(b, "MOVIE", 5) || !strncmp(b, "REPLAY", 6)) screen_now = -1;
#ifdef SOAK
    if(!strncmp(b, "MENU screen ", 12) || !strncmp(b, "OPTIONS", 7)) moved_at = clk;
#endif
    if(!strncmp(b, "MENU screen 0", 13)) at_title();
    return n;
}

/* ---------------------------------------------------------------- the player */
static int map_go(int to, uint32_t *b), bot_set(const char *); static void say_state(const char *s); extern int host_clear, host_earn, host_timeup, host_see;
static cont_state_t pad[4];
#ifdef AGAIN
static void ag_arm(const char *, int, const char *), ag_open(void); static int row_go(int, uint32_t *); static int ag_on, ag_armed, ag_step, ag_steps;
#endif
static char *line[LINES]; static int nline, pc, fresh = 1; static double t0, tmo = 400; static struct { int from, left; } loop[8]; static int nloop, press_n;
static uint32_t btn(const char *s) {
    static const struct { const char *n; uint32_t b; } K[] = { { "START", CONT_START }, { "UP", CONT_DPAD_UP }, { "DOWN", CONT_DPAD_DOWN }, { "LEFT", CONT_DPAD_LEFT }, { "RIGHT", CONT_DPAD_RIGHT }, { "A", CONT_A }, { "B", CONT_B }, { "X", CONT_X }, { "Y", CONT_Y } };
    uint32_t r = 0; char t[64]; snprintf(t, 64, "%s", s);
    for(char *q = strtok(t, "+"); q; q = strtok(NULL, "+")) { int ok = 0; for(int i = 0; i < 9; i++) if(!strcmp(q, K[i].n)) { r |= K[i].b; ok = 1; } if(!ok && strcmp(q, "-")) { printf("SCRIPT line %d: button %s?\n", pc + 1, q); finish(5); } }
    return r;
}
static void set(const char *s) {
    if(!strncmp(s, "seed=", 5)) { rs = (uint32_t)kv(s) * 2654435761u | 1; set_machine(s); } else if(!strncmp(s, "timeout=", 8)) tmo = kv(s);
    else if(!strncmp(s, "demo=", 5)) host_demo = (int)kv(s); else if(!strncmp(s, "poke=", 5)) host_poke = (int)kv(s); else if(!strncmp(s, "time=", 5)) host_time = (int)kv(s); else if(!strncmp(s, "unlock=", 7)) host_unlock = 1; else if(!strncmp(s, "clear=", 6)) host_clear = (int)kv(s); else if(!strncmp(s, "earn=", 5)) host_earn = (int)kv(s); else if(!strncmp(s, "timeup=", 7)) host_timeup = (int)kv(s); else if(!strncmp(s, "see=", 4)) host_see = (int)kv(s); else if(!strncmp(s, "left=", 5)) host_left = (int)kv(s);
    else if(bot_set(s)) ;
    else if(!set_machine(s)) { printf("SCRIPT line %d: %s?\n", pc + 1, s); finish(5); }
}
static struct { uint32_t b; int st; int x, y, l, r; } mk; static int mk_n; static char mk_kind[16];
static void monkey(void) {
    static const uint32_t MB[] = { CONT_DPAD_UP, CONT_DPAD_DOWN, CONT_DPAD_DOWN, CONT_DPAD_LEFT, CONT_DPAD_RIGHT, CONT_A, CONT_A, CONT_A, CONT_START, CONT_B, CONT_X, CONT_Y };
    if(--mk_n <= 0) {
        uint32_t r = rnd() % 100; int drive = !strcmp(mk_kind, "drive"), menu = !strcmp(mk_kind, "menu"), wild = !strcmp(mk_kind, "wild");
        mk_n = wild ? 1 + rnd() % 3 : 2 + rnd() % (drive ? 25 : 6); mk.b = 0;
        if(drive) { mk.x = r < 40 ? 0 : (int)(rnd() % 256) - 128; mk.y = 0; mk.r = r < 75 ? 255 : 0; mk.l = r > 88 ? 255 : 0; if(r % 7 == 0) mk.b = CONT_A; if(r % 11 == 0) mk.b |= CONT_B; if(r % 13 == 0) mk.b |= CONT_Y; }
        else { if(r < (menu ? 60 : 75)) mk.b = MB[rnd() % 12]; if(r % 9 == 0) mk.b |= MB[rnd() % 12]; mk.x = menu || r < 50 ? 0 : (int)(rnd() % 256) - 128; mk.y = menu || r < 70 ? 0 : (int)(rnd() % 256) - 128; mk.l = menu || r > 30 ? 0 : rnd() % 256; mk.r = menu || r % 2 ? 0 : rnd() % 256; }
    }
    pad[0].buttons = mk.b; pad[0].joyx = mk.x; pad[0].joyy = mk.y; pad[0].ltrig = mk.l; pad[0].rtrig = mk.r;
}
#ifdef SOAK
/* The game could not load a round (no file, no memory), said so and went back to its title, or it stayed in the menu because a replay or the options are not there. That is its right answer to a trouble
 * that lasts, but only if it still does something: B must lead from the menu to the title, START must open the menu there and B must close it again, each within 40 s (a demonstration may be loading). Then the script goes on behind its next "title"; in the end it says how much was left out and exits with 7, not 0 */
static int back_k; static double back_t; static char *back_at;
static const char *const refusal[][2] = { { "CT3DC: round not loaded", "MENU screen 0" }, { "cannot be opened", "MENU screen" }, { "CT3DC: no opt.pak", "" } };      /* the notice, where the game is afterwards */
static int went_back(void) { for(int i = 0; i < 3; i++) { char *q = strstr(lg + lp, refusal[i][0]); if(q && strstr(q, refusal[i][1])) { back_at = q; return i ? 3 : 1; } } return 0; }
static void back(void) {
    if(!back_k) { back_k = went_back(); printf("BACK [%.2f] line %d: %.*s\n", clk, pc + 1, (int)strcspn(back_at, "\n"), back_at); back_t = clk; press_n = 0; }
    if(back_k == 3 && screen_now == 0) { back_k = 1; back_t = clk; press_n = 0; }
    if(back_k == 1 && screen_now == 1) { back_k = 2; back_t = clk; press_n = 0; }
    if(back_k == 2 && screen_now == 0) {
        memset(pad, 0, sizeof pad); back_k = 0; n_back++; lp = ln; nloop = 0;
        while(pc < nline && strcmp(line[pc], "title")) pc++;
        pc++; fresh = 1; return;
    }
    if(clk > back_t + 40) { printf("SCRIPT [%.2f] line %d: the title does not answer (%s)\n", clk, pc + 1, back_k == 1 ? "START" : back_k == 2 ? "B" : "B in the menu"); finish(5); }
    memset(pad, 0, sizeof pad); if(clk > moved_at + 1 && press_n++ % 24 < 2) pad[0].buttons = back_k == 1 ? CONT_START : CONT_B;
}
/* a menu waits, the script waits: the button came while the disc held the menu up (slow=), or the list in the place of the map asks for the driver too (no map.pak). A player presses again; only in these
 * two cases, three times at most, and it is counted */
static int again_k; static char *last_press;
static int once_more(void) {
    if(again_k > 0) { pad[0].buttons = again_k > 3 ? btn(last_press) : 0; again_k--; return 1; }
    if((slow_max <= 0 && win_loaded(WIN_MAP)) || !last_press || screen_now < 1 || clk < t0 + 20 || clk < pressed_at + 20 || clk < moved_at + 20 || press_n >= 3) return 0;
    press_n++; n_again++; again_k = 6; pressed_at = clk; printf("AGAIN [%.2f] line %d: %s, menu screen %d\n", clk, pc + 1, last_press, screen_now); return 1;
}
#endif
static void script(void) {
#ifdef SOAK
    if(back_k) { back(); if(back_k) return; }
#endif
    for(;;) {
#ifdef SOAK
        if(pc >= nline) { if(n_back || n_again) printf("LEFT OUT %d, PRESSED AGAIN %d\n", n_back, n_again); finish(n_back ? 7 : 0); return; }
#else
        if(pc >= nline) { finish(0); return; }
#endif
        if(script_over) return;                         /* on the Dreamcast finish() comes back */
        char b[512], *a[5] = { "", "", "", "", "" }; int n = 0; snprintf(b, sizeof b, "%s", line[pc]);
        char *rest_ = strchr(line[pc], ' '); rest_ = rest_ ? rest_ + 1 : ""; for(char *q = strtok(b, " \t"); q && n < 5; q = strtok(NULL, " \t")) a[n++] = q;
        if(!n || *a[0] == '#') { pc++; continue; }
        if(fresh) { t0 = clk; fresh = 0; press_n = 0; }
#define NEXT { pc++; fresh = 1; continue; }
        if(!strcmp(a[0], "log")) { char *q = strstr(lg + lp, rest_); if(q) { lp = q - lg + strlen(rest_); NEXT }
#ifdef SOAK
            if(went_back()) { back(); return; }
            if(!strcmp(rest_, "STAGE clear") && (q = strstr(lg + lp, "STAGE result")) && clk > t0 + 8) { lp = q - lg; last_press = "A"; again_k = 6; press_n = 0; printf("RESULT [%.2f] line %d: no stage.pak, the plain result waits for A\n", clk, pc + 1); pc++; fresh = 1; return; }
            if(once_more()) return;
#endif
            if(clk - t0 > tmo) { printf("SCRIPT [%.2f] line %d: \"%s\" did not come in %.0f s\n", clk, pc + 1, rest_, tmo); finish(5); } return; }
        if(!strcmp(a[0], "absent")) { char *q = strstr(lg + lp, rest_); if(q) { printf("SCRIPT [%.2f] line %d: \"%s\" came\n", clk, pc + 1, rest_); finish(5); } NEXT }     /* since the last match */
        if(!strcmp(a[0], "seek")) { lp = ln; NEXT }
        if(!strcmp(a[0], "say")) { printf("SAY [%.2f] %s\n", clk, rest_); NEXT }
        
#ifdef SOAK
        /* the menus take no button while something slides: wait as a player does, except in "repeat" (button mashing) */
        /* a monkey left the game at its title: the demonstration may begin at any moment and would take the START. After it the title is there anew */
        if(!strcmp(a[0], "press") && !press_n && at_ease && clk < t0 + 400) { if(moved_at <= at_ease) return; at_ease = 0; }
        if(!strcmp(a[0], "press") && !press_n && !nloop && (clk < moved_at + 1.0 || clk < pressed_at + (screen_now == 3 ? 1.2 : 0.3))) return;
        if(!strcmp(a[0], "press")) { pressed_at = clk; static char lp_[16]; snprintf(lp_, sizeof lp_, "%s", a[1]); last_press = lp_; }
        else if(strcmp(a[0], "log") && strcmp(a[0], "wait")) last_press = NULL;
#endif
        if(!strcmp(a[0], "press")) { int k = n > 2 ? atoi(a[2]) : 1; if(press_n++ < k) { pad[0].buttons |= btn(a[1]); return; } pad[0].buttons &= ~btn(a[1]); if(press_n < k + 3) return; NEXT }     /* k pictures down, 2 up */
        if(!strcmp(a[0], "hold")) { pad[0].buttons = btn(a[1]); NEXT }
        if(!strcmp(a[0], "stick")) { pad[0].joyx = atoi(a[1]); pad[0].joyy = atoi(a[2]); NEXT }
        if(!strcmp(a[0], "trig")) { pad[0].ltrig = atoi(a[1]); pad[0].rtrig = atoi(a[2]); NEXT }
        if(!strcmp(a[0], "wait")) { if(clk - t0 < atof(a[1])) return; NEXT }
        if(!strcmp(a[0], "set")) { set(rest_); NEXT }
        if(!strcmp(a[0], "repeat")) { loop[nloop].from = pc + 1; loop[nloop++].left = atoi(a[1]); NEXT }
        if(!strcmp(a[0], "end")) { if(--loop[nloop - 1].left > 0) { pc = loop[nloop - 1].from; fresh = 1; continue; } nloop--; NEXT }
        if(!strcmp(a[0], "monkey")) { if(clk - t0 < atof(a[2])) { snprintf(mk_kind, 16, "%s", a[1]); monkey(); return; } memset(pad, 0, sizeof pad); NEXT }
        if(!strcmp(a[0], "title")) {                    /* from anywhere back to the title with buttons a player would use */
            if(screen_now == 0) { at_ease = !press_n && pc && !strncmp(line[pc - 1], "monkey", 6) ? clk : 0; memset(pad, 0, sizeof pad); lp = ln; NEXT }
            if(clk - t0 > tmo) { printf("SCRIPT [%.2f] line %d: no way back to the title\n", clk, pc + 1); finish(5); }
#ifdef SOAK
            {   /* in the menus B; else the pause menu, by turns the way of a round (DOWN DOWN = MENU) and of a replay (UP = MENU), then YES; after a long time the buttons that always lead to the title */
                static const struct { int at; uint32_t b[2]; } W[] = { { 5, { CONT_START, CONT_START } }, { 20, { CONT_DPAD_DOWN, 0 } }, { 35, { CONT_DPAD_DOWN, CONT_DPAD_UP } }, { 50, { CONT_A, CONT_A } }, { 65, { CONT_DPAD_UP, CONT_DPAD_UP } }, { 80, { CONT_A, CONT_A } }, { 120, { CONT_B, CONT_B } }, { 160, { CONT_B, CONT_B } } };
                int n_ = ++press_n, k_ = n_ % 200, c_ = n_ / 200 & 1; memset(pad, 0, sizeof pad); if(screen_now > 0) { pad[0].buttons = n_ % 40 == 39 ? CONT_B : 0; return; }
                for(int i = 0; i < 8; i++) if(W[i].at == k_) pad[0].buttons = W[i].b[c_];
                if(n_ > 1600 && n_ % 200 == 199) { printf("TITLE by the five buttons\n"); pad[0].buttons = CONT_A | CONT_B | CONT_X | CONT_Y | CONT_START; }
                return; }
#endif
            int k = ++press_n % 90; pad[0].buttons = k == 5 && screen_now != 5 ? CONT_START : k == 40 || k == 80 ? CONT_B : 0;       /* the menus take no button while their rows slide in; START on the map begins a stage */ return; }
        if(!strcmp(a[0], "goto") && !press_n && screen_now == 5 && clk < moved_at + 1.0) return;
        if(!strcmp(a[0], "goto")) { if(press_n++ % 5) { pad[0].buttons = 0; if(press_n % 5) return; } int e = map_go(atoi(a[1]), &pad[0].buttons); if(!e) { if(clk - t0 > 120) { printf("SCRIPT [%.2f] line %d: the cursor does not get to %s\n", clk, pc + 1, a[1]); finish(5); } return; } pad[0].buttons = 0; if(e < 0) { printf("SCRIPT line %d: no way to %s on the map\n", pc + 1, a[1]); finish(5); } NEXT }      /* the map of the stages or the list of the replays (99 = EXIT): by the buttons of a player, one step in 5 pictures */
        if(!strcmp(a[0], "state")) { say_state(rest_); NEXT }      /* what is open: the numbers of the menu, and the stages the cursor can get to */
        if(!strcmp(a[0], "shot")) { if(!press_n++) { shot_name(a[1]); return; } NEXT }
        if(!strcmp(a[0], "mem")) { mem_report(rest_); NEXT }
        if(!strcmp(a[0], "base") || !strcmp(a[0], "same")) { mark(a[0][0] == 's'); NEXT }
#ifdef AGAIN
        if(!strcmp(a[0], "arm")) { ag_arm(a[1], atoi(a[2]), a[3]); NEXT }
        if(!strcmp(a[0], "row")) { if(press_n++ % 6) { pad[0].buttons = 0; if(press_n % 6) return; } int e = row_go(atoi(a[1]), &pad[0].buttons); if(!e) { if(clk - t0 > 60) { printf("SCRIPT [%.2f] line %d: the cursor does not get to %s\n", clk, pc + 1, a[1]); finish(5); } return; } pad[0].buttons = 0; NEXT }
        if(!strcmp(a[0], "played")) { if(!ag_on || ag_step < ag_steps) { if(!ag_on && !ag_armed && clk - t0 > tmo) { printf("SCRIPT [%.2f] line %d: not played\n", clk, pc + 1); finish(5); } return; } ag_on = 0; NEXT }
#endif
        if(!strcmp(a[0], "quit")) finish(0);
        printf("SCRIPT line %d: %s?\n", pc + 1, line[pc]); finish(5);
    }
}
