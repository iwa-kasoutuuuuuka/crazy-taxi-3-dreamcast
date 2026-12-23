/* PC model of the AICA side for the real src/dc/audio.c, linked into the PC build of the viewer (sim.sh).
 * As in KallistiOS' ARM driver (sound/arm/aica.c): volume table (0.376 dB steps), pan (3 dB steps, 15 = off), 10-bit pitch, key-on, sync start.
 * As in Flycast: ADPCM without leak, state kept (type 2: put back) at the loop, linear interpolation, sum limited to 16 bits.
 * Not known from hardware: LEA, headroom of the sum, time between a command and its effect (here none). */
#include "kos.h"
#include <dc/sound/aica_comm.h>
#include "audio.h"
#define FS 44100
enum { C_MUSIC, C_ENGINE, C_TYRE, C_CAR, C_CRASH, C_HUD, C_PROP, C_ANNOUNCE, C_PASS, C_DRIVER, C_STAGE, C_LONG, C_CHEER, C_ROOM, C_DRIFT, C_STREET, C_NOISE, C_WATER, NC };
static const char *const CN[NC] = { "music", "engine", "tyre/road", "gear/brake/hop", "crash", "hud", "props", "announcer", "customers", "driver", "stage", "stream 1", "stream 2", "room", "drift", "street", "horn/pass", "water/loops" };
typedef struct { int on, armed, h, s, lh, ls, have, prev, cur, cat, pan, tl, type, loop, env, vmax, v0; double frac, step; uint32_t base, p, n, lsa, lea, id; double t0; float vl, vr; } CH;
static CH ch[64]; static uint8_t ram[2 << 20]; static int used[64]; static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static double wt[1 << 16], at; static uint32_t early;      /* wt: when these 32 bytes were written; early: read before the rest of the line came */
extern double sim_clock(void); static FILE *wav, *lg; static uint32_t frames, clip, clipsec[4096], cmds, cmdmax, cmdframe, starts, most, bad, wild; static double pk; static double e2[NC], sec2[NC]; static double pks[NC]; static uint32_t act[NC], win[NC]; static float loud[NC][8192]; static uint32_t nblk, bn; static double b2[NC];
static int lea_minus = 0; static uint8_t fresh[1024]; static uint32_t stale; static double stale_at, stale_from; static char stale_t[2000];      /* fresh: 2048-byte frame of sound RAM not played by a stream yet */
static FILE *lvl; static FILE *stem[NC]; static uint32_t stem_at[NC];      /* SIM_STEM=prefix: every kind of sound for itself, prefix<number>.raw, 16 bits stereo; silence is left out as a hole */
static int nc_warn; static double busy[65];
static struct { uint32_t at, n; int used; } mb[256]; static int nmb;
void sim_finish(void); static uint8_t TLV[256]; static void init(void) { static int d; if(d) return; d = 1; atexit(sim_finish); for(int i = 0; i < 256; i++) { double v = i ? 16 * log2(255.0 / i) : 255; TLV[i] = v > 255 ? 255 : (uint8_t)v; }
    nmb = 1; mb[0].at = 0x30000; mb[0].n = 0x200000 - 0x30000; lg = fopen(getenv("SIM_LOG") ? getenv("SIM_LOG") : "sim.txt", "w"); wav = fopen(getenv("SIM_WAV") ? getenv("SIM_WAV") : "sim.wav", "wb"); uint32_t z[11] = {0}; fwrite(z, 4, 11, wav); lea_minus = getenv("SIM_LEA") ? atoi(getenv("SIM_LEA")) : 0; }
void sim_finish(void);
static void gains(CH *c) { double g = c->tl >= 255 ? 0 : pow(2, -c->tl / 16.0); int x = c->pan, k = x == 128 ? 0 : x < 128 ? (127 - x) >> 3 : (x - 128) >> 3; double f = k == 15 ? 0 : pow(10, -.15 * k); c->vl = g * (x > 128 ? f : 1); c->vr = g * (x < 128 ? f : 1); }
static double pitch(uint32_t f) { uint32_t b = 5644800; int o = 7; while(f < b && o > -8) { b >>= 1; o--; } uint32_t m = ((f << 10) / b) & 1023; return pow(2, o) * (1 + m / 1024.0); }     /* 44100 Hz = 1 */
static int nib(CH *c) { static const int q[8] = {230, 230, 230, 230, 307, 409, 512, 614}; uint32_t a = c->base + (c->p >> 1); int n = ram[a & 0x1fffff] >> (c->p & 1) * 4 & 15, d = ((1 + 2 * (n & 7)) * c->s) >> 3; if(a >= 0x200000) wild++; else if(c->type != 3 && !(a & 31) && c->id >> 24 && c->id != 0x8000000 && wt[a >> 5] < wt[c->base >> 5]) early++;
    if(d > 32767) d = 32767; c->h += n & 8 ? -d : d; c->h = c->h > 32767 ? 32767 : c->h < -32768 ? -32768 : c->h; c->s = (c->s * q[n & 7]) >> 8; c->s = c->s < 127 ? 127 : c->s > 24576 ? 24576 : c->s; return c->h; }
static void one(CH *c) {     /* next sample */
    if(c->loop && c->p == c->lsa && !c->have) { c->lh = c->h; c->ls = c->s; c->have = 1; }
    if(c->type == 3 && c->lea > 4096 && !(c->p & 4095) && !(c->base & 2047 & 31)) { uint32_t f = (c->base + (c->p >> 1)) >> 11; if(!fresh[f]) { stale++; if(at - stale_at > 1) { snprintf(stale_t + strlen(stale_t), sizeof stale_t - strlen(stale_t), "%s%.1f", *stale_t ? ", " : "", at); } stale_at = at; } fresh[f] = 0; }
    c->prev = c->cur; c->cur = nib(c); c->p++;
    static int fly = -1; if(fly < 0) fly = getenv("SIM_FLY") != NULL;
    if((fly && c->type == 3 ? c->p & ~3u : c->p) >= c->lea) { if(!c->loop) { c->on = 2; return; } c->p = c->lsa; if(c->type == 2) { c->h = c->lh; c->s = c->ls; } } }
static void stems(int16_t q[][2 * FS], uint8_t *on, uint32_t n) {
    static const char *pre; static int asked; if(!asked++) pre = getenv("SIM_STEM"); static uint32_t sum; if(!pre) { memset(on, 0, NC); return; }
    for(int k = 0; k < NC; k++) if(on[k]) { if(!stem[k]) { char b[600]; snprintf(b, sizeof b, "%s%02d.raw", pre, k); stem[k] = fopen(b, "wb"); } if(stem[k]) { fseek(stem[k], (long)sum * 4, SEEK_SET); fwrite(q[k], 4, n, stem[k]); } memset(q[k], 0, n * 4); on[k] = 0; }
    sum += n; }
void sim_run(double clk) {     /* everything up to this moment */
    pthread_mutex_lock(&mx); init(); static int16_t o[2 * FS], q[NC][2 * FS]; static uint8_t qon[NC]; uint32_t n = 0;
    while(at < clk) { double l = 0, r = 0, cl[NC] = {0}, cr[NC] = {0}; uint32_t on = 0; at += 1.0 / FS;
        for(int i = 0; i < 64; i++) { CH *c = &ch[i]; if(!c->on) continue; on++; c->frac += c->step; while(c->frac >= 1 && c->on) { c->frac -= 1; if(c->on == 2) { c->on = 0; break; } one(c); } if(!c->on) continue;
            double v = c->prev + (c->cur - c->prev) * c->frac, a = v * c->vl, b = v * c->vr; l += a; r += b; cl[c->cat] += a; cr[c->cat] += b; }
        if(on > most) most = on; busy[on < 64 ? on : 64]++;
        for(int k = 0; k < NC; k++) if(cl[k] != 0 || cr[k] != 0) { q[k][n * 2] = (int16_t)lrint(fmax(-32768, fmin(32767, cl[k]))); q[k][n * 2 + 1] = (int16_t)lrint(fmax(-32768, fmin(32767, cr[k]))); qon[k] = 1; double w = (cl[k] * cl[k] + cr[k] * cr[k]) / 2; cl[k] = fmax(fabs(cl[k]), fabs(cr[k])); e2[k] += w; b2[k] += w; act[k]++; if(fabs(cl[k]) > pks[k]) pks[k] = fabs(cl[k]); }
        double m = fabs(l) > fabs(r) ? fabs(l) : fabs(r); if(m > pk) pk = m; if(m > 32767) { clip++; static double was = -9; if(at - was > .1) { fprintf(lg, "%.3f CLIP %.2f:", at, m / 32768); for(int i = 0; i < 64; i++) if(ch[i].on) { double w = ch[i].cur * fmax(ch[i].vl, ch[i].vr) / 32768; if(fabs(w) > .1) fprintf(lg, " %s/%07x %.2f", CN[ch[i].cat], ch[i].id, w); } fputc('\n', lg); } was = at; if(at < 4096) clipsec[(int)at]++; }
        o[n * 2] = l > 32767 ? 32767 : l < -32768 ? -32768 : l; o[n * 2 + 1] = r > 32767 ? 32767 : r < -32768 ? -32768 : r; frames++;
        if(++bn == FS / 20) { if(nblk < 8192) { for(int k = 0; k < NC; k++) loud[k][nblk] = b2[k] / bn; nblk++; } memset(b2, 0, sizeof b2); bn = 0; }
        if(++n == FS) { fwrite(o, 4, n, wav); stems(q, qon, n); n = 0; } }
    fwrite(o, 4, n, wav); stems(q, qon, n); pthread_mutex_unlock(&mx); }
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
void sim_finish(void) { static int d; if(d++) return; pthread_mutex_lock(&mx); init(); uint32_t H[11] = {0x46464952, 36 + frames * 4, 0x45564157, 0x20746D66, 16, 0x20001, FS, FS * 4, 0x100004, 0x61746164, frames * 4}; rewind(wav); fwrite(H, 4, 11, wav); fclose(wav);
    printf("SIM %.1f s, sum peak %.0f (%.1f dB over 16 bits), limited samples %u (%.3f %%), most channels %u, starts %u, most commands between two pictures %u, all commands %u, reads outside sound RAM %u, errors %u, streams held %u\n", at, pk, 20 * log10(pk / 32768 + 1e-9), clip, 100.0 * clip / (frames + 1), most, starts, cmdmax, cmds, wild, bad, aud_underruns);
    if(early) { printf("SIM CHECK %u blocks of lines played before they were there\n", early); bad += early; }
    printf("SIM old music data played again: %.1f s, beginning at %s\n", stale * 4096.0 / FS / 2, *stale_t ? stale_t : "-");
    for(int k = 0; k < NC; k++) if(act[k]) { static float q[8192]; int n = 0; for(uint32_t i = 0; i < nblk; i++) if(loud[k][i] > 1) q[n++] = loud[k][i]; qsort(q, n, 4, cmpf); printf("SIM  %-15s sounding %5.1f s  RMS while sounding %6.1f dBFS  loud parts (95 %%) %6.1f  peak %6.1f\n", CN[k], (double)act[k] / FS, 10 * log10(e2[k] / act[k] / 1073741824.0 + 1e-12), n ? 10 * log10(q[n * 95 / 100] / 1073741824.0) : -99, 20 * log10(pks[k] / 32768 + 1e-9)); }
    { double s = 0, a = 0; int k99 = 0; for(int i = 0; i < 65; i++) s += busy[i]; for(int i = 0; i < 65; i++) { a += busy[i]; if(a >= .99 * s) { k99 = i; break; } } printf("SIM channels sounding: 99 %% of the time at most %d\n", k99); }
    for(int i = 0; i < 64; i++) if(ch[i].on && ch[i].loop && i >= 2 * AUD_STREAMS) fprintf(lg, "%.3f still %s %07x since %.1f\n", at, CN[ch[i].cat], ch[i].id, ch[i].t0);
    for(int k = 0; k < NC; k++) if(stem[k]) fclose(stem[k]);
    fflush(lg); pthread_mutex_unlock(&mx); }
void sim_say(const char *s) { init(); fprintf(lg, "%.3f MARK %s\n", at, s); }
void sim_want(unsigned id) { init(); fprintf(lg, "%.3f WANT %07x\n", at, id); }
void sim_picture(void) { if(cmdframe > cmdmax) cmdmax = cmdframe; cmdframe = 0; }
/* ---- KallistiOS side */
extern double sim_clock(void);
uint64_t timer_ms_gettime64(void) { return (uint64_t)(sim_clock() * 1000); }
int snd_init(void) { init(); return 0; }
uint32_t snd_mem_malloc(size_t n) { init(); n = (n + 31) & ~31u; for(int i = 0; i < nmb; i++) if(!mb[i].used && mb[i].n >= n) { if(mb[i].n > n) { memmove(mb + i + 2, mb + i + 1, (nmb - i - 1) * sizeof *mb); mb[i + 1].at = mb[i].at + n; mb[i + 1].n = mb[i].n - n; mb[i + 1].used = 0; mb[i].n = n; nmb++; } mb[i].used = 1; return mb[i].at; } printf("SIM no sound RAM for %zu\n", n), fflush(stdout); return 0; }
void snd_mem_free(uint32_t a) { for(int i = 0; i < nmb; i++) if(mb[i].at == a && mb[i].used) { mb[i].used = 0; if(i + 1 < nmb && !mb[i + 1].used) { mb[i].n += mb[i + 1].n; memmove(mb + i + 1, mb + i + 2, (nmb - i - 2) * sizeof *mb); nmb--; } if(i && !mb[i - 1].used) { mb[i - 1].n += mb[i].n; memmove(mb + i, mb + i + 1, (nmb - i - 1) * sizeof *mb); nmb--; } return; } bad++; }
uint32_t snd_mem_available(void) { uint32_t m = 0; for(int i = 0; i < nmb; i++) if(!mb[i].used && mb[i].n > m) m = mb[i].n; return m; }
int snd_sfx_chn_alloc(void) { for(int i = 0; i < 64; i++) if(!used[i]) { used[i] = 1; return i; } return -1; } void snd_sfx_chn_free(int c) { used[c] = 0; }
void snd_sh4_to_aica_start(void) {} void snd_sh4_to_aica_stop(void) {}
void spu_memload_sq(uintptr_t d, void *s, size_t n) { pthread_mutex_lock(&mx); if(d < 0x30000 || d + n > sizeof ram || d & 31 || (uintptr_t)s & 31) bad++; else { memcpy(ram + d, s, n); for(size_t i = 0; i < n; i += 32) wt[(d + i) >> 5] = sim_clock(); fresh[d >> 11] = 1; } pthread_mutex_unlock(&mx); }
uint16_t snd_get_pos(unsigned c) { static int f = -1; if(f < 0) f = getenv("SIM_FLY") != NULL; return f && ch[c].lea > 3 && ch[c].p > ch[c].lea - 3 ? ch[c].lea - 3 : ch[c].p; }     /* SIM_FLY: as Flycast 2.7 */
int snd_sh4_to_aica(void *p, uint32_t sz) { aica_cmd_t *k = p; aica_channel_t *a = (void *)k->cmd_data; uint32_t w = a->cmd & 15; pthread_mutex_lock(&mx); CH *c = &ch[k->cmd_id & 63]; (void)sz; cmds++; cmdframe++;
    if(w == 1 && a->cmd & AICA_CH_START_SYNC) { for(int i = 0; i < 32; i++) if(k->cmd_id >> i & 1) { if(!ch[i].armed) bad++; if(i > 1 && i < 2 * AUD_STREAMS) { ch[i].cat = i / 2 == AUD_SONG2 ? C_MUSIC : i < 4 ? C_LONG : C_CHEER; fprintf(lg, "%.3f %s begins, attenuation %d pan %d\n", at, CN[ch[i].cat], ch[i].tl, ch[i].pan); } ch[i].on = 1; ch[i].armed = 0; } }
    else if(w == 1) { int cat = c->cat; memset(c, 0, sizeof *c); c->cat = cat; c->t0 = at; c->vmax = c->v0 = a->vol; c->s = 127; c->base = a->base; c->type = a->type; c->loop = a->loop; c->lsa = a->loopstart & 0xffff; c->lea = (a->loopend & 0xffff) - lea_minus * !!a->loop; c->step = pitch(a->freq); c->tl = TLV[a->vol & 255]; c->pan = a->pan; gains(c); c->on = !(a->cmd & AICA_CH_START_DELAY); c->armed = !c->on; starts++; if((k->cmd_id & 63) > 32) { c->cat = C_ROOM; fprintf(lg, "%.3f room channel %u base %06x vol %d pan %d\n", at, (unsigned)k->cmd_id, (unsigned)a->base, a->vol, a->pan); } if(a->length > 65535 || a->vol > 255 || a->pan > 255 || c->step > 2) bad++; }
    else if(w == 2) { double left = c->on == 1 && !c->loop && c->type == 2 ? ((double)c->lea - c->p) / (c->step * FS) : 0; if(c->on && c->id && (c->loop || left > .05)) fprintf(lg, "%.3f stop %s %07x after %.2f%s", at, CN[c->cat], c->id, at - c->t0, c->loop ? " loop\n" : ""); if(left > .05) { if(c->id) fprintf(lg, " cut %.2f\n", left); } c->on = c->armed = 0; }
    else if(w == 3) { if(a->cmd & AICA_CH_UPDATE_SET_FREQ) { c->step = pitch(a->freq); if(c->step > 2) bad++; } if(a->cmd & AICA_CH_UPDATE_SET_VOL) { c->tl = TLV[a->vol & 255]; if(c->id && (int)a->vol > c->vmax) { c->vmax = a->vol; if(c->cat != C_ENGINE) fprintf(lg, "%.3f up %s %07x chip %d begin %d\n", at, CN[c->cat], c->id, c->vmax, c->v0); } } if(a->cmd & AICA_CH_UPDATE_SET_PAN) c->pan = a->pan; gains(c); }
    pthread_mutex_unlock(&mx); return 0; }
/* ---- every sound asked for by the game */
extern aud_bank *sim_engine;
int sim_play(aud_bank *b, uint32_t id, int vol, int pan, int pitch, int flags) {
    int h = aud_play(b, id, vol, pan, pitch, flags), g = id >> 16, cat = b && b == sim_engine ? C_ENGINE : id == 0x10000 ? C_DRIFT : g == 9 || g == 8 ? C_WATER : g == 1 ? C_TYRE : g == 2 ? C_CRASH : g == 3 || g == 4 ? C_HUD : g == 10 ? C_PROP : g >> 8 == 3 ? C_STAGE : g >> 8 == 2 ? C_DRIVER : g == 0x101 ? C_ANNOUNCE : g == 0x102 ? C_NOISE : g == 0x103 ? C_STREET : g >> 8 == 1 ? C_PASS : C_CAR;
    if(h) { pthread_mutex_lock(&mx); ch[2 * AUD_STREAMS + (h & 255) - 1].cat = cat; ch[2 * AUD_STREAMS + (h & 255) - 1].id = id ? id : 0x8000000; pthread_mutex_unlock(&mx); }
    fprintf(lg, "%.3f %s %07x vol %d pan %d rate %d %s\n", sim_clock(), CN[cat], id, vol, pan, pitch, h ? "ok" : !b ? "NOBANK" : aud_has(b, id) ? "REFUSED" : "ELSEWHERE"); return h; }
/* ---- what the game asked of voice.c, for mix_late.py: every wish, every load and who ended a line */
#include "voice.h"
int sim_load(aud_bank *b, uint32_t id) { double t = sim_clock(); int k = aud_vox_kept(b, id), r = aud_vox_load(b, id); fprintf(lg, "%.3f LOAD %07x %s %s %.3f\n", sim_clock(), id, k ? "ram" : "disc", r ? "failed" : "done", sim_clock() - t); return r; }
void sim_read(const char *f, size_t n, double t) { init(); fprintf(lg, "%.3f READ %s %zu %.3f\n", sim_clock(), f, n, t); }
void sim_noise(Voice *v, uint32_t id, const float *pos, int level) { fprintf(lg, "%.3f ASK noise %07x\n", sim_clock(), id); vo_noise(v, id, pos, level); }
void sim_street(Voice *v, uint32_t id, const float pos[3]) { fprintf(lg, "%.3f ASK street %07x\n", sim_clock(), id); vo_street(v, id, pos); }
int sim_game(Voice *v, uint32_t id) { int r = vo_game(v, id); if(r) fprintf(lg, "%.3f ASK info %07x\n", sim_clock(), id); return r; }
void sim_events(Voice *v, const PgWorld *w) {
    for(int i = 0; i < w->nev; i++) { int o = w->ev[i].op; if(o == PG_EV_STOP) fprintf(lg, "%.3f STOP %d\n", sim_clock(), (int)w->ev[i].id & 7); else if(o == PG_EV_DRIVER || o == PG_EV_PASS || o == PG_EV_PASS3D || o == PG_EV_WORLD) fprintf(lg, "%.3f ASK %s %07x\n", sim_clock(), o == PG_EV_WORLD ? "street" : "queue", (unsigned)w->ev[i].id); }
    vo_events(v, w); }
void sim_stop(Voice *v, int who) { fprintf(lg, "%.3f STOP %d\n", sim_clock(), who); vo_stop(v, who); }
