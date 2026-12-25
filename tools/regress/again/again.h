/* again.h - the same round again and again (tools/regress/again/run.sh). Only with -DAGAIN; included by steps.h, words for the script:
 *   arm FILE N [NAME]   from the next start of a round on the pads come from FILE (lines "STEP BUTTONS JOYX LTRIG RTRIG" counted from the start of the round) for N steps; - = nothing is pressed
 *   played        waits for those N steps
 *   row N   the cursor of the menu to that row
 *   set cxtime=N  so many steps are left on the clock of the stage
 * Every round with a NAME writes NAME.steps (car, traffic), NAME.events (sounds, display, rules), NAME.mem (the static variables listed in the file syms= before its first step), pictures NAME_STEP.ppm (rshots=, steps of the round) */
#include <sys/syscall.h>
#include <fcntl.h>
static struct { int from; cont_state_t s; } ag_l[16384]; static int ag_n, ag_steps, ag_armed, ag_on, ag_round, ag_step, ag_shot[64], ag_nshot; static char ag_syms[300], ag_name[40], ag_next[40]; static uint32_t ag_draw; int host_cxtime = -1;
static int in_v, gsteps; static FILE *f_step, *f_ev;
static void ag_arm(const char *fn, int n, const char *name) {
    char q[256], b[128]; int t, x, l, r; FILE *f; snprintf(ag_next, sizeof ag_next, "%s", name); ag_n = 0; ag_steps = n; ag_armed = 1; ag_on = 0;
    if(!strcmp(fn, "-")) return;
    if(!(f = fopen(fn, "r"))) { fprintf(stdout, "no %s\n", fn); exit(2); }
    while(ag_n < 16384 && fgets(q, sizeof q, f)) if(sscanf(q, "%d %127s %d %d %d", &t, b, &x, &l, &r) == 5) { ag_l[ag_n].from = t; ag_l[ag_n++].s = (cont_state_t){ btn(b), l, r, x, 0 }; }
    fclose(f);
}
static cont_state_t ag_at(int n) { cont_state_t s = { 0 }; for(int i = 0; i < ag_n && ag_l[i].from <= n; i++) s = ag_l[i].s; return s; }
/* the static variables of the game; those of equal.txt get the value of the first round that has a name: k 0 = when the round begins, 1 = before its first step */
static struct { uintptr_t at; int n; void *was[2]; } ag_v[8192]; static int ag_nv = -1;
static void ag_equal(int k) {
    char q[256]; FILE *f; unsigned long a; int n;
    if(!*ag_syms || !*ag_name) return;
    if(ag_nv < 0) { ag_nv = 0; if((f = fopen(ag_syms, "r"))) { while(ag_nv < 8192 && fgets(q, sizeof q, f)) if(sscanf(q, "%lx %d", &a, &n) == 2) { ag_v[ag_nv].at = a; ag_v[ag_nv].n = n; if(strstr(q, " =") && !getenv("NOEQUAL")) for(int i = 0; i < 2; i++) ag_v[ag_nv].was[i] = __real_calloc(1, n + 1); ag_nv++; } fclose(f); } }
    for(int i = 0; i < ag_nv; i++) if(ag_v[i].was[k]) { char *w = ag_v[i].was[k]; n = ag_v[i].n; if(w[n]) memcpy((void *)ag_v[i].at, w, n); else { memcpy(w, (void *)ag_v[i].at, n); w[n] = 1; } }
}
static void ag_first(void) {                            /* before the first step */
    char b[600];
    if(ag_step || !*ag_syms || !*ag_name) return;
    snprintf(b, sizeof b, "%s/%s.mem", out, ag_name); int h = open(b, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    for(int i = 0; i < ag_nv; i++) if(syscall(SYS_write, h, ag_v[i].at, ag_v[i].n) != ag_v[i].n) exit(2);      /* past the address checks: a variable is copied whole */
    close(h); ag_equal(1);
}
static void ag_open(void) {
    char b[600]; if(f_step) { fclose(f_step); fclose(f_ev); }
    ag_round++; ag_step = 0; ag_draw = 0; ag_on = ag_armed; ag_armed = 0; memset(pad, 0, sizeof pad);
    snprintf(ag_name, sizeof ag_name, "%s", ag_next); *ag_next = 0;
    snprintf(b, sizeof b, *ag_name ? "%s/%s.steps" : "/dev/null", out, ag_name); f_step = fopen(b, "w"); snprintf(b, sizeof b, *ag_name ? "%s/%s.events" : "/dev/null", out, ag_name); f_ev = fopen(b, "w"); in_v = 2; if(!gsteps) gsteps = 1;
    fprintf(stdout, "ROUND %d %s\n", ag_round, ag_name);
    ag_equal(0);
}
static int ag_set(const char *s) {
    if(!strncmp(s, "rshots=", 7)) { for(const char *q = s + 6; q && ag_nshot < 64; q = strchr(q + 1, ',')) ag_shot[ag_nshot++] = atoi(q + 1); } else if(!strncmp(s, "cxtime=", 7)) host_cxtime = (int)kv(s); else if(!strncmp(s, "syms=", 5)) snprintf(ag_syms, sizeof ag_syms, "%s", s + 5); else return 0;
    return 1;
}
static void ag_picture(void) {                          /* a picture is finished */
    static int was; uint32_t h = 2166136261u; if(!ag_round || ag_step == was) return; was = ag_step;
    for(size_t i = 0; i + 32 <= tn && i < sizeof ta; i += 32) { const uint32_t *w = (const uint32_t *)(ta + i); if(w[0] >> 29 == 7) for(int k = 0; k < 8; k++) h = (h ^ w[k]) * 16777619u; }
    fprintf(f_ev, "%d DRAW %d %08x\n", ag_step, verts, h);
    if(*ag_name) for(int i = 0; i < ag_nshot; i++) if(ag_shot[i] == ag_step) snprintf(want, sizeof want, "%s_%05d", ag_name, ag_step);
}
/* the clock of the sea, the lamps and the figures: every round begins at the same time of day (run.sh puts it into the copy of viewer.c) */
unsigned host_t60(void) { return 60000u + (uint32_t)ag_step; }
