"""mix_host.py F H L : F, H, L = the flat copies made by tools/regress/build.sh. Turns the silent PC machine of the soak test into one that plays: the real
audio.c, sound.c, stage_sound.c, voice.c, carsound.c on aica_sim.c. Only copies are changed. Called by mix.sh"""
import sys, re, os
F, H, L = sys.argv[1:4]
def rd(p): return open(p, encoding='utf8', newline='').read().replace('\r\n', '\n')
def wr(p, t): open(p, 'w', encoding='utf8', newline='').write(t)
def rep(t, a, b, n=1):
    assert t.count(a) == n, (t.count(a), a); return t.replace(a, b)
for f in ('sound.h', 'stage_sound.h'):                      # the declarations of the console, not the empty macros of the PC build
    p = F + '/' + f; t = rd(p); a = t.index('#ifdef CT3_HOST'); b = t.index('#else', a); t = t[:a] + t[b + 5:].replace('#endif\n#endif', '#endif', 1); wr(p, t)
p = F + '/sound.c'; t = rd(p); t = rep(t, 'engine = bank(fn);', 'engine = bank(fn); sim_engine = engine;'); t = rep(t, 'static file_t music', 'aud_bank *sim_engine; static file_t music'); wr(p, t)
p = F + '/sound.c'; t = rd(p); t = rep(t, '    say_want = id;\n    return 1;', '    say_want = id; sim_want(id);\n    return 1;'); t = rep(t, 'void sound_begin(unsigned id) { if', 'void sound_begin(unsigned id) { sim_want(id); if'); t = rep(t, 'void sound_long(unsigned id) { if(on) {', 'void sound_long(unsigned id) { sim_want(id); if(on) {'); t = 'void sim_want(unsigned);\n' + t; wr(p, t)
p = F + '/stage_sound.c'; t = rd(p); t = rep(t, '#ifndef CT3_HOST\n', '#if 1\n'); wr(p, t)
p = F + '/drive.c'; t = rd(p); t = rep(t, '{ return groundAt(&W, V(x, y, z), 5.f, o) != -1; }', '{ extern int host_attr; return (host_attr = groundAt(&W, V(x, y, z), 5.f, o)) != -1; }'); wr(p, t)
p = H + '/bot.h'; t = rd(p)      # put=X,Y,Z,DX,DZ: the car stands there, looking along DX DZ
t = rep(t, '    if(!strncmp(s, "turn=", 5))', '    if(!strncmp(s, "put=", 4)) { float a[5] = { 0, 0, 0, 0, 1 }; sscanf(s + 4, "%f,%f,%f,%f,%f", a, a + 1, a + 2, a + 3, a + 4); memcpy(bot_to, a, 12); bot_ahead[0] = a[3]; bot_ahead[1] = 0; bot_ahead[2] = a[4]; bot_ask = 1; return 1; }\n    if(!strncmp(s, "turn=", 5))'); 
t = rep(t, 'static int bot_set(const char *s) {', '''int host_attr;
/* scan=Y0,Y1,STEP: where the ground has the attributes 17..21 (below the streets) with ,X,Z,R: any ground within R of X,Z: to find places for put= */
static void scan(const char *s) { float a = -2000, b = 2000, st = 400, X = 0, Z = 0, R = 0, g; int all = sscanf(s, "%f,%f,%f,%f,%f,%f", &a, &b, &st, &X, &Z, &R) == 6; if(!all) R = 16000; for(float x = X - R; x <= X + R; x += st) for(float z = Z - R; z <= Z + R; z += st) for(float y = b; y > a; y -= 60) if(drive_ground(x, y, z, &g)) { if(g > y + 6 || g < a) break; if(g > b) continue; if((host_attr >= 17 && host_attr <= 21) || all) printf("SCAN %.0f %.0f %.0f attr %d\\n", x, g, z, host_attr); y = g - 5; } }
static int bot_set(const char *s) {
    if(!strncmp(s, "scan=", 5)) { scan(s + 5); return 1; }''')
wr(p, t)
p = H + '/kos.h'; t = rd(p); a = t.index('struct aud_bank;\nvoid host_snd'); b = t.index('#include "disc.h"'); c = t.index('#ifdef main'); d = t.index('#endif', c)
t = t[:a] + '#ifdef SOAK\n' + t[b:c] + t[d + 7:]
i = t.rindex('#endif')
t = t[:i] + '''#undef timer_ms_gettime64
int host_trylock(pthread_mutex_t *);
#define mutex_trylock host_trylock
static inline int irq_disable(void) { return 0; }
static inline void irq_restore(int o) { (void)o; }
uint64_t timer_ms_gettime64(void); int snd_init(void); uint32_t snd_mem_malloc(size_t n); void snd_mem_free(uint32_t a); uint32_t snd_mem_available(void);
int snd_sfx_chn_alloc(void); void snd_sfx_chn_free(int c); int snd_sh4_to_aica(void *p, uint32_t n); void snd_sh4_to_aica_start(void); void snd_sh4_to_aica_stop(void); uint16_t snd_get_pos(unsigned c); void spu_memload_sq(uintptr_t d, void *s, size_t n);
''' + t[i:]; wr(p, t)
p = H + '/steps.h'; t = rd(p); a = t.index('/* every line lasts 1.5 s */'); b = t.index('int __real_drive_step'); t = t[:a] + t[b:]; t = re.sub(r'\nvoid host_voices\(.*', '\n', t); wr(p, t)
p = H + '/host.c'; t = rd(p)
t = rep(t, 'if(T[b].wake > clk) clk = T[b].wake;', 'if(T[b].wake > clk) { clk = T[b].wake; sim_run(clk); }')
t = rep(t, 'static void turn(void) {', 'void sim_run(double); void sim_finish(void); void sim_picture(void); void sim_say(const char *); double sim_clock(void) { return clk; }\nstatic void turn(void) {')
t = rep(t, 'int __wrap_usleep(', 'int host_trylock(pthread_mutex_t *m) { if(*(int *)m) return -1; *(int *)m = me + 1; return 0; }\nint __wrap_usleep(')
t = rep(t, '    rest(t / 2);\n    if(!okf(f, "read (closed meanwhile)")) return -1;\n    c = read(', '    rest(t / 2); sim_read(F[f].name, n, t);\n    if(!okf(f, "read (closed meanwhile)")) return -1;\n    c = read(')
t = rep(t, 'static void turn(void) {', 'void sim_read(const char *, size_t, double);\nstatic void turn(void) {')
t = rep(t, 'if(gsteps == 1 && in_v < 2) {', 'if(0) {')           # no jump of the clock
t = rep(t, 'static int once; if(once++) _exit(code);', 'static int once; if(once++) _exit(code); sim_finish();')
t = rep(t, '    if(*want) picture();', '    sim_picture(); if(*want) picture();'); wr(p, t)
p = H + '/script.h'; t = rd(p); t = rep(t, 'if(!strcmp(a[0], "say")) { ', 'if(!strcmp(a[0], "say")) { sim_say(rest_); '); wr(p, t)
