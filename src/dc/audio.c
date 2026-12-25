/* See audio.h. Built on the stock KallistiOS sound driver (snd_sh4_to_aica channel commands). */
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/aica_comm.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "audio.h"

#define VOICES   24
/* What the AICA calls the loop end: samples played, or that minus 1. KallistiOS uses n for effects and n-1 for streams and explains neither.
   A wrong value shifts the ADPCM data by one sample per ring pass, so probe() below looks at the chip itself. Until it knows: n. */
#define AUD_LOOPEND(n, fx) ((n) - (aud_loop_end[fx] == 1))
#define PROBE    8                  /* samples in the loop of the probe */
#define BLK      2048               /* bytes per channel in one frame */
#define FSMP     4096               /* samples in one frame */
#define SLOTS    15                 /* frames in the sound RAM ring: 61440 samples, below the 16-bit limit */
#ifndef FIFO
#define FIFO_MUSIC 64               /* the two streams for songs: 256 KB = 5.8 s: one visit to the disc instead of four, 64 KB in a command */
#define FIFO     16                 /* frames in main RAM (64 KB per stereo stream); more = fewer seeks */
#endif
#define START    8                  /* frames in the ring before key-on */
#define HOLD     2048               /* samples left when the stream is held */
#define SPREAD   3                  /* frames for the ring in one picture, besides those played since the last one: 12 KB of a stereo song, .5 ms. The whole ring at once takes 2.4 ms */
#define VSIZE    32768              /* the longest voice line */
#define VPOOL    (3 * VSIZE)        /* sound RAM for lines; more does not fit next to drive.snd, hud.snd, traf.snd, the rails and any engine bank */
#define VLEND    (2 * SLOTS * BLK)  /* ring of the cheers right before it: also for lines while there is no crowd (aud_vox_wide) */
#define PIECE    2048               /* bytes of a kept line that go up at once: 0.1 s or more of it. A copy keeps the interrupts off, 32 KB would be 2 to 3 ms */
#define LINES    32                 /* lines in there at the same time; a line is 12 KB on average, a horn 5 to 17 */

typedef struct { uint32_t id, off, bytes, n, ls, rate; int16_t cb; uint8_t loop, vol; uint32_t voices; } ent;   /* 32 bytes, as in the file */
typedef struct { char magic[4]; uint32_t count, data, size, big, leak, pad[2]; } bankhdr;
#define KPIECES  24
#define KBYTES   65536
typedef struct { uint32_t from, to, at, n; uint8_t *mem; } kpiece;       /* the lines from..to of the data: n bytes of the file from at on */
struct aud_bank { uint32_t ram, count, data; aud_read_fn rd; void *user; ent *e; aud_room_fn get; aud_free_fn give; int pieces, bad; volatile int kept; kpiece k[KPIECES]; };     /* the first kept of the pieces are in main RAM */
typedef struct { char magic[4]; uint32_t rate, ch, frames, loop, blk, vol, leak, pad; } strhdr;

typedef struct { int ch, gen, on, own, loop, rate, base, vol, pan, slot, soft; uint32_t group, n, serial, freq; float left; uint64_t t, end; const aud_bank *b; } voice;
typedef struct { aud_bank *volatile b; uint32_t id, at, size, used; const uint8_t *rest; volatile uint32_t up; } vslot;      /* rest: a line kept in main RAM on its way up, up bytes are there (more()). at..at+size of the pool; size 0 = free entry; b NULL = being filled; used: larger = later */
/* The room (docs/AUDIO.md): an approximation of the original's I3DL2 reverb with the stock sound driver, no program for the DSP. A tap is the same data once more:
   no sound RAM. Taps never take a channel from anything else */
#define ECHOES 16
#define TAPS   4
typedef struct { volatile int state; int ch, slot, gen, delay; const voice *of; const aud_bank *b; aica_channel_t c; uint64_t t, end; } echo;    /* state 0 = free, 1 = waits for t, 2 = sounds until end */
typedef struct {
    int ch[2]; uint32_t ram, size; uint8_t *fifo; aud_read_fn rd; void *user; strhdr h; int vol, pan, err;
    volatile int open, playing, wait, cut, frozen;
    uint32_t next, wr;              /* I/O thread: next file frame, frames put into the FIFO */
    volatile uint32_t in, eof;      /* published copies of wr; eof = frame count at the end (0: none) */
    volatile uint32_t rdp;          /* game thread: frames taken from the FIFO */
    uint32_t put, done; int lastslot, held, left; uint64_t t0, seen;    /* left: samples in the ring at the time `seen` */
} stream;

static voice V[VOICES];
static vslot VS[LINES];
static volatile int moving = -1;            /* the line more() is copying */
static echo E[ECHOES];
static int room;
static uint32_t vram, vfrom, vuse;       /* the pool, VLEND + VPOOL bytes; where the part for lines begins, 0 or VLEND */
static stream S[AUD_STREAMS];
static uint32_t serial;
static int ready;
static mutex_t slock = MUTEX_INITIALIZER;   /* stream open/close against aud_update */
static uint8_t silence[BLK] __attribute__((aligned(32)));
unsigned aud_underruns;
int aud_loop_end[2] = { -1, -1 };
static int probe_ch = -1;

static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

static void chcmd(uint32_t id, uint32_t what, const aica_channel_t *c) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, chan);
    memset(tmp, 0, sizeof(tmp));
    if(c) *chan = *c;
    cmd->cmd = AICA_CMD_CHAN; cmd->size = AICA_CMDSTR_CHANNEL_SIZE; cmd->cmd_id = id; chan->cmd = what;
    snd_sh4_to_aica(tmp, cmd->size);
}
static void chset(int ch, uint32_t what, uint32_t v) {
    aica_channel_t c = {0};
    c.freq = c.vol = c.pan = v;
    chcmd(ch, AICA_CH_CMD_UPDATE | what, &c);
}

int aud_init(void) {
    int i, j;
    if(ready) return 0;
    if(snd_init() < 0) return -1;
    memset(V, 0, sizeof(V)); memset(VS, 0, sizeof(VS)); memset(S, 0, sizeof(S)); memset(silence, 0x80, sizeof(silence));
    /* The driver's synchronous start takes a 32-bit channel mask, so the streams get the low channels. */
    for(i = 0; i < AUD_STREAMS; i++) {
        for(j = 0; j < 2; j++) if((S[i].ch[j] = snd_sfx_chn_alloc()) < 0 || S[i].ch[j] > 31) return -1;
        if(i == AUD_CHEER) S[i].ram = vram = snd_mem_malloc(VLEND + VPOOL); else S[i].ram = snd_mem_malloc(2 * SLOTS * BLK);
        if(!S[i].ram || !(S[i].fifo = memalign(32, (S[i].size = i && i != AUD_SONG2 ? FIFO : FIFO_MUSIC) * 2 * BLK))) return -1;
    }
    for(i = 0; i < VOICES; i++) { if((V[i].ch = snd_sfx_chn_alloc()) < 0) return -1; V[i].slot = -1; }
    vfrom = 0;
    probe_ch = snd_sfx_chn_alloc();
    memset(E, 0, sizeof(E));
    for(i = 0; i < ECHOES; i++) E[i].ch = snd_sfx_chn_alloc();      /* none left: fewer taps */
    ready = 1;
    return 0;
}

void aud_shutdown(void) {
    int i;
    if(!ready) return;
    for(i = 0; i < VOICES; i++) { chcmd(V[i].ch, AICA_CH_CMD_STOP, NULL); snd_sfx_chn_free(V[i].ch); }
    for(i = 0; i < AUD_STREAMS; i++) {
        aud_stream_close(i); snd_mem_free(S[i].ram); free(S[i].fifo); snd_sfx_chn_free(S[i].ch[0]); snd_sfx_chn_free(S[i].ch[1]);
    }
    if(probe_ch >= 0) { chcmd(probe_ch, AICA_CH_CMD_STOP, NULL); snd_sfx_chn_free(probe_ch); probe_ch = -1; }
    for(i = 0; i < ECHOES; i++) if(E[i].ch >= 0) { chcmd(E[i].ch, AICA_CH_CMD_STOP, NULL); snd_sfx_chn_free(E[i].ch); E[i].ch = -1; E[i].state = 0; }
    ready = 0;
}

/* ---- effects */
static int to_ram(aud_read_fn rd, void *user, uint32_t off, uint32_t ram, uint32_t len) {
    static uint8_t *own; static mutex_t busy = MUTEX_INITIALIZER;       /* kept: in a full city the largest piece is some 18 KB, and a line that found no 16 was not spoken */
    const int mine = !mutex_trylock(&busy);                 /* the disc thread and the game may both load */
    if(mine && !own) own = memalign(32, AUD_READ_MAX);
    uint8_t *t = mine ? own : memalign(32, AUD_READ_MAX);
    int r = t ? 0 : -1;
    while(!r && len) {
        uint32_t n = len > AUD_READ_MAX ? AUD_READ_MAX : len;
        if(!(r = rd(user, off, t, n))) for(uint32_t i = 0; i < n; i += PIECE) spu_memload_sq(ram + i, t + i, n - i > PIECE ? PIECE : n - i);      /* interrupts are off meanwhile: PIECE */
        off += n; ram += n; len -= n;
    }
    if(mine) mutex_unlock(&busy); else free(t);
    return r;
}

static aud_bank *bank_open(aud_read_fn rd, void *user, const char *magic, bankhdr *hd) {
    uint32_t sec[8] __attribute__((aligned(32))), i, n;
    aud_bank *b;
    if(rd(user, 0, sec, 32)) return NULL;
    memcpy(hd, sec, 32);
    if(memcmp(hd->magic, magic, 4) || hd->count > 65535 || !(b = calloc(1, sizeof(*b)))) return NULL;
    n = hd->count * sizeof(ent);
    b->count = hd->count; b->data = hd->data; b->rd = rd; b->user = user; b->e = memalign(32, n + 32);
    for(i = 0; b->e && i < n; i += AUD_READ_MAX)
        if(rd(user, 32 + i, (uint8_t *)b->e + i, n - i > AUD_READ_MAX ? AUD_READ_MAX : n - i)) { free(b->e); b->e = NULL; }
    if(!b->e) { free(b); return NULL; }
    return b;
}

aud_bank *aud_bank_load(aud_read_fn rd, void *user) {
    bankhdr h;
    aud_bank *b = ready ? bank_open(rd, user, "CTSB", &h) : NULL;
    if(!b) return NULL;
    if(!(b->ram = snd_mem_malloc(h.size)) || to_ram(rd, user, b->data, b->ram, h.size)) { aud_bank_free(b); return NULL; }
    return b;
}
aud_bank *aud_vox_open(aud_read_fn rd, void *user) { bankhdr h; return ready ? bank_open(rd, user, "CTSV", &h) : NULL; }

static const ent *find(const aud_bank *b, uint32_t id) {
    uint32_t lo = 0, hi = b->count;
    while(lo < hi) { uint32_t m = (lo + hi) / 2; if(b->e[m].id < id) lo = m + 1; else hi = m; }
    return lo < b->count && b->e[lo].id == id ? &b->e[lo] : NULL;
}
int aud_has(const aud_bank *b, uint32_t id) { return b && find(b, id); }
static void vstop(voice *v);
/* a line in main RAM, NULL = it is not there */
static const uint8_t *kept(const aud_bank *b, const ent *e) {
    uint32_t n = (e->bytes + 31) & ~31;
    for(int i = 0; i < b->kept; i++) { const kpiece *k = &b->k[i]; if(e->off >= k->from && e->off + n <= k->to) return k->mem + (b->data + e->off - k->at); }
    return NULL;
}
int aud_vox_kept(const aud_bank *b, uint32_t id) { const ent *e = b && b->kept ? find(b, id) : NULL; return e && kept(b, e); }
int aud_vox_keep(aud_bank *b, uint32_t first, uint32_t last, aud_room_fn get, aud_free_fn give) {
    uint32_t i, from = 0, all = 0;
    if(!b || b->ram || b->pieces) return 0;
    b->get = get; b->give = give;
    while(b->pieces < KPIECES) {              /* whole lines, whole sectors */
        kpiece *k = &b->k[b->pieces];
        uint32_t lo = 0xFFFFFFFF, to = 0, most;
        for(i = 0; i < b->count; i++) if(b->e[i].id >= first && b->e[i].id <= last && b->e[i].off >= from && b->e[i].off < lo) lo = b->e[i].off;
        if(lo == 0xFFFFFFFF) break;
        k->at = (b->data + lo) & ~2047; most = k->at + KBYTES - b->data;
        for(i = 0; i < b->count; i++) if(b->e[i].id >= first && b->e[i].id <= last && b->e[i].off >= lo) { uint32_t end = b->e[i].off + ((b->e[i].bytes + 31) & ~31); if(end <= most && end > to) to = end; }
        if(!to) { from = lo + 1; continue; }                /* longer than a piece: stays on the disc */
        k->from = lo; k->to = from = to; k->n = b->data + to - k->at; all += k->n; b->pieces++;
    }
    for(i = 0; i + 1 < (uint32_t)b->pieces; i++) b->k[i].n = (b->k[i].n + 2047) & ~2047;      /* not the last one, it may be the end of the file */
    return (int)all;
}
int aud_vox_more(aud_bank *b, int go) {
    if(!b || b->kept == b->pieces || b->bad > 3) return 0;
    if(!go) return 1;
    kpiece *k = &b->k[b->kept];
    if(!k->mem && !(k->mem = b->get(k->n))) { b->bad = 9; return 1; }
    if(b->rd(b->user, k->at, k->mem, k->n)) { b->bad++; return 1; }
    b->bad = 0; __sync_synchronize(); b->kept++;            /* only now somebody may take lines from it */
    return 1;
}
void aud_vox_drop(aud_bank *b) {
    if(!b) return;
    for(int i = 0; i < LINES; i++) if(VS[i].b == b && VS[i].rest) {      /* still on its way up */
        for(int v = 0; v < VOICES; v++) if(V[v].on && V[v].slot == i) vstop(&V[v]);
        for(int e = 0; e < ECHOES; e++) if(E[e].state && E[e].slot == i) { if(E[e].state == 2) chcmd(E[e].ch, AICA_CH_CMD_STOP, NULL); E[e].state = 0; }
        VS[i].b = NULL; VS[i].rest = NULL; VS[i].size = 0;
    }
    b->kept = b->bad = 0;
    for(int i = 0; i < b->pieces; i++) if(b->k[i].mem) { b->give(b->k[i].mem); b->k[i].mem = NULL; }
}
static int slot_of(const aud_bank *b, uint32_t id) {
    int i;
    for(i = 0; i < LINES; i++) if(VS[i].b == b && VS[i].id == id) return i;
    return -1;
}
int aud_vox_there(const aud_bank *b, uint32_t id) { int i = slot_of(b, id); if(i >= 0) VS[i].used = ++vuse; return i >= 0; }
/* A place for size bytes: over what was not used for the longest time, never over a line that is played or being filled; over one that only taps still use
   if need be. Those taps go to cut[]. Interrupts are off. Returns the entry or -1 */
static int place(uint32_t size, int *cut, int *ncut) {
    uint8_t held[LINES] = { 0 };
    uint32_t best = 0xFFFFFFFF, at = 0;
    int i, k, s = -1;
    for(i = 0; i < ECHOES; i++) if(E[i].state && E[i].slot >= 0) held[E[i].slot] = 1;
    for(i = 0; i < VOICES; i++) if(V[i].on && V[i].slot >= 0) held[V[i].slot] = 2;
    for(k = -1; k < LINES && best; k++) {                   /* the begin of the pool, then the end of each line */
        uint32_t a = k < 0 ? vfrom : VS[k].at + VS[k].size, cost = 0;
        if((k >= 0 && !VS[k].size) || a < vfrom || a + size > VLEND + VPOOL) continue;      /* a < vfrom: behind a line that aud_vox_wide(0) is about to stop */
        for(i = 0; i < LINES && cost < best; i++) if(VS[i].size && VS[i].at < a + size && a < VS[i].at + VS[i].size) {
            uint32_t c = held[i] == 2 || !VS[i].b || i == moving ? 0xFFFFFFFF : held[i] ? VS[i].used | 0x80000000 : VS[i].used;
            if(c > cost) cost = c;
        }
        if(cost < best) { best = cost; at = a; }
    }
    if(best == 0xFFFFFFFF) return -1;
    for(i = 0; i < LINES; i++) {
        if(VS[i].size && VS[i].at < at + size && at < VS[i].at + VS[i].size) {
            for(k = 0; k < ECHOES; k++) if(E[k].state && E[k].slot == i) { if(E[k].state == 2) cut[(*ncut)++] = E[k].ch; E[k].state = 0; }
            VS[i].b = NULL; VS[i].rest = NULL; VS[i].size = 0;
        }
        if(!VS[i].size) s = i;
    }
    if(s >= 0) { VS[s].b = NULL; VS[s].at = at; VS[s].size = size; VS[s].rest = NULL; VS[s].used = ++vuse; }
    return s;
}

/* game thread: a line may be heard while the rest of it goes up, 2 KB per 1/60 s, the shortest first; 22 kHz need 11 KB a second */
static void more(uint64_t now) {
    static uint64_t was;
    int i, s, irq, k = clampi((int)((now - was) / 16), 1, 4);
    for(was = now; k > 0; k--) {
        irq = irq_disable();                                /* against place() on the disc thread */
        for(s = -1, i = 0; i < LINES; i++) if(VS[i].b && VS[i].rest && (s < 0 || VS[i].up < VS[s].up)) s = i;
        moving = s; irq_restore(irq);
        if(s < 0) return;
        uint32_t n = VS[s].size - VS[s].up > PIECE ? PIECE : VS[s].size - VS[s].up;
        spu_memload_sq(vram + VS[s].at + VS[s].up, (void *)(VS[s].rest + VS[s].up), n);
        if((VS[s].up += n) == VS[s].size) VS[s].rest = NULL;
        moving = -1;
    }
}
int aud_vox_load(aud_bank *b, uint32_t id) {
    const ent *e = find(b, id);                             /* the game thread may load a kept line while the disc thread reads another */
    int i, s, irq, r, cut[ECHOES], ncut = 0;
    uint32_t n;
    if(!e || e->bytes > VSIZE || b->ram) return -1;
    if(slot_of(b, id) >= 0) return 0;
    n = (e->bytes + 31) & ~31;
    irq = irq_disable(); s = place(n, cut, &ncut); irq_restore(irq);
    if(s < 0) return -1;
    for(i = 0; i < ncut; i++) chcmd(cut[i], AICA_CH_CMD_STOP, NULL);
    const uint8_t *p = kept(b, e);
    if(p) {
        VS[s].up = n > PIECE ? PIECE : n; spu_memload_sq(vram + VS[s].at, (void *)p, VS[s].up); VS[s].rest = VS[s].up < n ? p : NULL; r = 0;
    }
    else r = to_ram(b->rd, b->user, b->data + e->off, vram + VS[s].at, n);
    __sync_synchronize();
    if(!r) { VS[s].id = id; __sync_synchronize(); VS[s].b = b; } else VS[s].size = 0;
    return r ? -1 : 0;
}

static voice *get(int h) {
    int i = (h & 255) - 1;
    return h > 0 && i >= 0 && i < VOICES && V[i].on && V[i].gen == h >> 8 ? &V[i] : NULL;
}
/* A silent loop of 8 samples at 172.27 Hz (6 ms per sample), first as the streams play, then as the effects do: with which loop end, 8 or 7, does it
   come round after 8 samples? For every length 4..12 the positions read are compared with a clock of that length: only the true one stays in step.
   The numbers themselves are not trusted (Flycast never shows more than loop end - 3; a chip may show steps of 4), and gaps between the reads do no harm. */
static int redo;
static void probe(uint64_t now) {
    static uint64_t next, t0;
    static int n, m, e, hits[PROBE + 2];
    static float re[13], im[13];
    aica_channel_t c = {0};
    int l, p, got = 0;
    if(probe_ch < 0 || now < next) return;
    if(!n) {
        memset(re, 0, sizeof(re)); memset(im, 0, sizeof(im)); memset(hits, 0, sizeof(hits));
        c.type = m ? AICA_SM_ADPCM : AICA_SM_ADPCM_LS; c.base = vram; c.length = PROBE; c.loop = 1; c.loopend = PROBE - e; c.freq = 172; c.pan = 128;
        chcmd(probe_ch, AICA_CH_CMD_START, &c); t0 = now; next = now + 100; n = 1; return;
    }
    next = now + 11;                                        /* the driver copies the position about every 10 ms */
    p = snd_get_pos(probe_ch); hits[p <= PROBE ? p : PROBE + 1]++;
    for(l = 4; l <= 12; l++) {
        uint32_t clock = (uint32_t)((now - t0) * 112896 / 10 % ((uint64_t)l << 16));                   /* samples since the start, 16.16 */
        float a = 6.2831853f * ((float)p - (float)clock / 65536.f) / (float)l;
        re[l] += cosf(a); im[l] += sinf(a);
    }
    if(++n <= 120) return;
    chcmd(probe_ch, AICA_CH_CMD_STOP, NULL);
    for(l = 12; l >= 4 && !got; l--) if(re[l] * re[l] + im[l] * im[l] > .36f * 120 * 120) got = l;     /* the longest: its divisors are in step too */
    printf("CT3DC: AICA channel %d %s loop end %d: %d samples (8: %d%% 9: %d%%, positions %d %d %d %d %d %d %d %d %d, beyond %d)\n", probe_ch, m ? "effect" : "stream", PROBE - e, got,
        (int)(sqrtf(re[8] * re[8] + im[8] * im[8]) / 1.2f), (int)(sqrtf(re[9] * re[9] + im[9] * im[9]) / 1.2f), hits[0], hits[1], hits[2], hits[3], hits[4], hits[5], hits[6], hits[7], hits[8], hits[9]);
    if(got == PROBE) { aud_loop_end[m] = e; redo = !m && e; }
    if(got == PROBE || e) { m++; e = 0; } else e = 1;       /* neither fits: stays -1, n is used */
    n = 0; next = now + 50;
    if(m == 2) { snd_sfx_chn_free(probe_ch); probe_ch = -1; m = 0; printf("CT3DC: AICA loop end minus: streams %d effects %d\n", aud_loop_end[0], aud_loop_end[1]); }
}
/* ---- the room */
void aud_room(int kind) { room = clampi(kind, 0, 2); }
/* sounds with a place in the original: only these buffers feed its reverb (flag bit 0 of their group in the TMBR tables, 0xA099B) */
static int placed(uint32_t id) {
    uint32_t b = id >> 24, g = id >> 16 & 255;
    return b == 0 ? g == 2 || (g >= 8 && g <= 10) : b == 1 ? g >= 2 : b == 2 ? 1 : g <= 1;
}
/* 1D22B8 (roof): decay 1.49 s, 0.88 s at 1 kHz, reverb -4 dB, 3 dB less at 1 kHz: the energy of each stretch of that tail in one tap.
   1D2288 (water): one reflection after 106 ms, the reverb after 206 ms with a decay of 0.25 s. Its level, louder than the sound itself, is not believed: the same as the reflection */
static void room_play(const voice *v, uint32_t id, const aica_channel_t *c) {
    static const struct { uint16_t ms; uint8_t vol; } T[2][TAPS] = { { { 40, 61 }, { 90, 50 }, { 160, 34 }, { 260, 21 } }, { { 106, 123 }, { 215, 123 } } };
    int i, k = 0, irq, r = room;
    if(!r || v->loop || !placed(id)) return;                /* a loop: the reverb only makes it a little louder, a second one beside it would whistle */
    for(i = 0; i < ECHOES && k < TAPS && T[r - 1][k].ms; i++) {
        echo *e = &E[i];
        uint32_t vol = c->vol * T[r - 1][k].vol >> 8;
        if(e->state || e->ch < 0) continue;
        if(!vol) break;
        e->c = *c; e->c.vol = vol; e->c.pan = k & 1 ? 104 : 152;        /* from the walls, in turn */
        e->of = v; e->gen = v->gen; e->b = v->b; e->delay = T[r - 1][k].ms; e->t = v->t + e->delay; e->end = v->end + e->delay;
        irq = irq_disable(); e->slot = v->slot; e->state = 1; irq_restore(irq);
        k++;
    }
}
static void room_end(const voice *v) {                      /* a sound that is broken off is broken off in its taps, each at its time */
    uint64_t now = timer_ms_gettime64();
    for(int i = 0; i < ECHOES; i++) if(E[i].state && E[i].of == v && E[i].gen == v->gen && now + E[i].delay < E[i].end) E[i].end = now + E[i].delay;
}
static void room_step(uint64_t now) {
    for(int i = 0; i < ECHOES; i++) {
        echo *e = &E[i];
        int irq, go = 0;
        if(!e->state) continue;
        irq = irq_disable();                                /* against aud_vox_load taking the slot */
        if(e->state == 1 && now >= e->t) { go = now < e->t + 100 && now < e->end; e->state = go ? 2 : 0; }      /* nobody called for a while: too late */
        else if(e->state == 2 && now >= e->end) { go = -1; e->state = 0; }
        irq_restore(irq);
        if(go > 0) { chcmd(e->ch, AICA_CH_CMD_START, &e->c); if(e->state != 2) go = -1; }                       /* the slot was taken just now */
        if(go < 0) chcmd(e->ch, AICA_CH_CMD_STOP, NULL);
    }
}
static void vstop(voice *v) { if(v->on) { chcmd(v->ch, AICA_CH_CMD_STOP, NULL); room_end(v); } v->on = 0; v->slot = -1; }
/* a sound without a loop ends by the clock: `left` samples from time t at `freq` */
static void vend(voice *v, uint32_t freq) { v->freq = freq ? freq : 1; v->end = v->t + (uint64_t)(v->left * 1000.f / (float)v->freq) + 20; }

void aud_bank_free(aud_bank *b) {
    int i;
    if(!b) return;
    for(i = 0; i < VOICES; i++) if(V[i].on && V[i].b == b) vstop(&V[i]);
    for(i = 0; i < ECHOES; i++) if(E[i].state && E[i].b == b) { if(E[i].state == 2) chcmd(E[i].ch, AICA_CH_CMD_STOP, NULL); E[i].state = 0; }
    for(i = 0; i < LINES; i++) if(VS[i].b == b) { VS[i].b = NULL; VS[i].rest = NULL; VS[i].size = 0; }
    if(b->ram) snd_mem_free(b->ram);
    for(i = 0; i < b->pieces; i++) if(b->k[i].mem) b->give(b->k[i].mem);
    free(b->e); free(b);
}

void aud_vox_wide(int on) {
    int i, k;
    if(!ready) return;
    if(on) { if(!S[AUD_CHEER].open) vfrom = 0; return; }
    if(vfrom) return;
    vfrom = VLEND; __sync_synchronize();                    /* from now on the disc thread takes nothing in there */
    for(i = 0; i < LINES; i++) {
        while(VS[i].size && VS[i].at < VLEND && !VS[i].b) thd_sleep(2);        /* the disc thread is filling it */
        if(!VS[i].size || VS[i].at >= VLEND) continue;
        for(k = 0; k < VOICES; k++) if(V[k].on && V[k].slot == i) vstop(&V[k]);
        for(k = 0; k < ECHOES; k++) if(E[k].state && E[k].slot == i) { if(E[k].state == 2) chcmd(E[k].ch, AICA_CH_CMD_STOP, NULL); E[k].state = 0; }
        VS[i].b = NULL; VS[i].rest = NULL; VS[i].size = 0;
    }
}

int aud_effects = 255, aud_voices = 255, aud_drive;
/* The balance of a drive, not the original's (docs/AUDIO.md): the song is 6 dB louder there (sound.c), so the announcer goes up with it, and what is loud and has a place goes
   down: the loops (water, cable car) 6 dB, crashes and things run over 3 dB. Of 256, on top of the volume in the file */
static int trim(uint32_t id) {
    uint32_t g = id >> 16;
    return !aud_drive ? 256 : g == 9 ? 128 : g == 2 || g == 10 ? 181 : g == 0x101 ? 512 : 256;
}
static int level(const aud_bank *b, int own, int base, int vol) { return own ? clampi(vol, 0, 255) : clampi(clampi(clampi(vol, 0, 510) * (b->ram ? aud_effects : aud_voices) / 255, 0, 255) * base / 255, 0, 255); }
int aud_speaking(void) {
    for(int i = 0; i < VOICES; i++) if(V[i].on && V[i].slot >= 0 && (V[i].group == 0x101 || (V[i].group >= 0x104 && V[i].group < 0x300))) return 1;
    return 0;
}
/* The sum of all channels is limited to 16 bits. A loud sound that begins while others are loud (two customers at once, a crash while somebody speaks) begins up to 2 dB
   lower, of 256; what sounds already, the music and the engine stay as they are */
#define FULL (aud_drive ? 285 : 300)      /* the louder song takes its part */
static int soft(int vol, int line) {                        /* line: a line out of a .vox. Only with one of them does the sum get so high */
    int i, sum = 0;
    for(i = 0; i < VOICES; i++) if(V[i].on && !V[i].loop && !V[i].own) { sum += V[i].vol; line |= V[i].slot >= 0; }
    if(!sum || !line || vol < 64 || sum + vol <= FULL) return 256;
    return clampi((FULL - sum) * 256 / vol, 203, 256);
}
int aud_play(aud_bank *b, uint32_t id, int vol, int pan, int pitch, int flags) {
    const ent *e = b ? find(b, id) : NULL;
    voice *v = NULL, *old = NULL;
    uint32_t used = 0, i;
    aica_channel_t c = {0};
    int s = -1, irq, quiet, base;
    if(!e) return 0;
    base = flags & AUD_OWN ? e->vol : e->vol * trim(id) >> 8;
    for(i = 0; i < VOICES; i++) {
        if(!V[i].on) { if(!v) v = &V[i]; continue; }
        if(V[i].b == b && V[i].group == id >> 16) { used++; if(!old || V[i].serial < old->serial) old = &V[i]; }
    }
    if(used >= e->voices || !v) { if(!(flags & AUD_STEAL) || !old) return 0; vstop(old); v = old; }
    quiet = soft(level(b, flags & AUD_OWN, base, vol), !b->ram);
    irq = irq_disable();                                    /* against aud_vox_load taking the slot */
    if(!b->ram && (s = slot_of(b, id)) < 0) { irq_restore(irq); return 0; }
    v->on = 1; v->slot = s; if(s >= 0) VS[s].used = ++vuse;
    irq_restore(irq);
    v->b = b; v->own = flags & AUD_OWN; v->gen = (v->gen + 1) & 0x3FFFFF; v->loop = e->loop; v->rate = e->rate; v->base = base; v->group = id >> 16; v->serial = ++serial; v->n = e->n;
    c.base = b->ram ? b->ram + e->off : vram + VS[s].at;
    c.type = AICA_SM_ADPCM; c.length = e->n; c.loop = e->loop; c.loopstart = e->loop ? e->ls : 0; c.loopend = AUD_LOOPEND(e->n, 1);
    c.freq = (e->rate * (uint32_t)clampi(pitch, 1, 4096)) >> 8; c.vol = level(b, v->own, base, vol); v->soft = e->loop || v->own ? 256 : quiet; c.vol = v->vol = c.vol * v->soft >> 8; c.pan = v->pan = clampi(pan, 0, 255);
    v->t = timer_ms_gettime64(); v->left = (float)e->n; vend(v, c.freq);
    chcmd(v->ch, AICA_CH_CMD_START, &c);
    room_play(v, id, &c);
    return v->gen << 8 | ((int)(v - V) + 1);
}
void aud_stop(int h) { voice *v = get(h); if(v) vstop(v); }
void aud_volume(int h, int vol) { voice *v = get(h); if(v && (vol = level(v->b, v->own, v->base, vol) * v->soft >> 8) != v->vol) chset(v->ch, AICA_CH_UPDATE_SET_VOL, v->vol = vol); }     /* unchanged: no command */
void aud_pan(int h, int pan) { voice *v = get(h); if(v && (pan = clampi(pan, 0, 255)) != v->pan) chset(v->ch, AICA_CH_UPDATE_SET_PAN, v->pan = pan); }
void aud_pitch(int h, int pitch) { aud_rate(h, (uint32_t)clampi(pitch, 1, 4096) << 8); }
void aud_rate(int h, uint32_t q16) {
    voice *v = get(h); uint32_t f; uint64_t now;
    if(!v) return;
    f = (uint32_t)(((uint64_t)(uint32_t)v->rate * (q16 < 1048576 ? q16 : 1048576)) >> 16);
    if(f == v->freq) return;
    if(!v->loop) { now = timer_ms_gettime64(); v->left -= (float)(uint32_t)(now - v->t) * (float)v->freq / 1000.f; if(v->left < 0) v->left = 0; v->t = now; }
    vend(v, f);
    chset(v->ch, AICA_CH_UPDATE_SET_FREQ, f);
}
int aud_playing(int h) { return get(h) != NULL; }

/* ---- streams */
int aud_stream_open(int s, aud_read_fn rd, void *user, int vol) {
    stream *t = &S[s];
    uint8_t sec[64] __attribute__((aligned(32)));
    if(!ready || (s == AUD_CHEER && !vfrom)) return -1;     /* its ring holds lines */
    aud_stream_close(s);
    if(rd(user, 0, sec, 64)) return -1;
    memcpy(&t->h, sec, sizeof(t->h));
    if(memcmp(t->h.magic, "CTBM", 4) || t->h.blk != BLK || t->h.ch < 1 || t->h.ch > 2 || !t->h.frames || (t->h.loop != 0xFFFFFFFF && t->h.loop >= t->h.frames)) return -1;
    t->rd = rd; t->user = user; t->vol = clampi(vol, 0, 255); t->pan = 128; t->err = 0; t->next = t->wr = t->in = t->eof = t->rdp = t->put = t->done = 0;
    t->lastslot = t->held = t->playing = t->wait = t->cut = t->frozen = 0;
    __sync_synchronize();
    t->open = 1;
    return 0;
}

int aud_stream_fill(int s) {
    stream *t = &S[s];
    uint32_t fb = t->h.ch * BLK, n, at, most = t->size * BLK / 2 / fb;       /* a quarter of the FIFO */
    if(!t->open || t->eof) return 0;
    if(t->wr - t->rdp >= t->size) return 0;                    /* full */
    n = t->size - (t->wr - t->rdp); at = t->wr % t->size;
    if(n > most) n = most;
    if(n > t->h.frames - t->next) n = t->h.frames - t->next;
    /* wait until a full read fits, unless the file or the FIFO wraps here */
    if(!n || (n < most && n < t->h.frames - t->next && n < t->size - at)) return 0;
    if(n > t->size - at) n = t->size - at;
    if(t->rd(t->user, 2048 + t->next * fb, t->fifo + at * fb, n * fb)) { if(++t->err > 2) aud_stream_close(s); return -1; }      /* tried again next time; the third time in a row ends the stream */
    t->err = 0;
    t->next += n; t->wr += n;
    __sync_synchronize();
    t->in = t->wr;
    if(t->next == t->h.frames) { if(t->h.loop != 0xFFFFFFFF) t->next = t->h.loop; else t->eof = t->wr; }
    return 1;
}

static void svol(stream *t) {
    uint32_t c, v = t->held ? 0 : t->vol * t->h.vol / 255;
    for(c = 0; c < t->h.ch; c++) chset(t->ch[c], AICA_CH_UPDATE_SET_VOL, v);
}
/* A held stream runs at the lowest rate the driver can set (172 Hz), silent: the ADPCM decoder keeps its state,
   so the music continues without a wrong step size or offset. */
static void hold(stream *t, int on) {
    uint32_t c;
    t->held = on; svol(t);
    snd_sh4_to_aica_stop();
    for(c = 0; c < t->h.ch; c++) chset(t->ch[c], AICA_CH_UPDATE_SET_FREQ, on ? 0 : t->h.rate);
    snd_sh4_to_aica_start();
}
static void sstop(stream *t) { t->playing = 0; chcmd(t->ch[0], AICA_CH_CMD_STOP, NULL); chcmd(t->ch[1], AICA_CH_CMD_STOP, NULL); }

static void put_frame(stream *t, const uint8_t *src) {
    uint32_t c, at = (t->put % SLOTS) * BLK;
    for(c = 0; c < t->h.ch; c++) spu_memload_sq(t->ram + c * SLOTS * BLK + at, src ? (void *)(src + c * BLK) : silence, BLK);
    t->put++;
}

static int fluent;                                          /* pictures are running: the next call comes in time. Else (loading) the ring gets all there is */
/* 1 = enough for a key-on: as much in the ring as it takes, or the first pictures' share of it with the rest at hand: 3 frames last .28 s, each picture brings 3 more */
static int enough(const stream *t) {
    uint32_t n = t->in - t->rdp, here = t->put - t->done;
    if(t != &S[AUD_CHEER] && here >= SPREAD) return here + n >= START || (t->eof && t->in == t->eof);
    return here >= START || (t->eof && t->rdp == t->eof);
}

static void pump(stream *t) {
    uint32_t fb = t->h.ch * BLK, pos = 0, c;
    int left, more = t == &S[AUD_CHEER] ? 4 : fluent ? SPREAD : SLOTS;
    aica_channel_t k = {0};
    uint64_t now = timer_ms_gettime64();
    if(t->playing) {
        /* Nobody called for longer than the ring lasts: the chip has decoded old data, its ADPCM state is wrong and would spoil the rest of
           the song (too loud, distorted). Only a new key-on from the first frame helps: end here, sound.c opens a song again */
        if(!t->held && (now - t->seen) * t->h.rate / 1000 >= (uint32_t)t->left) { aud_underruns++; sstop(t); t->cut = 1; t->open = 0; return; }
        if(now < t->t0) return;           /* the driver has not reset the position yet */
        pos = snd_get_pos(t->ch[0]);
        /* still the place of the song before (a busy sound processor): believed, a second of the new one would be left out */
        if(now - t->t0 < 1000 && pos > (now - t->t0 + 60) * t->h.rate / 1000) return;
        if(pos >= SLOTS * FSMP) pos = SLOTS * FSMP - 1;
        c = (pos / FSMP + SLOTS - t->lastslot) % SLOTS; t->done += c; t->lastslot = pos / FSMP;
        if(t != &S[AUD_CHEER]) more += c;       /* never less than was played: the ring only gets fuller */
        if(t->eof && t->done >= t->eof) { sstop(t); t->open = 0; return; }
        if(t->held && t->done >= t->put) { sstop(t); t->cut = 1; t->open = 0; return; }       /* held for 12 s: old data again, as above; later put - done would be negative and nothing would ever be put */
    }
    /* the frame being played is never overwritten */
    while(t->put - t->done < SLOTS && more-- > 0) {         /* a song or a cheer begins in the middle of a drive: spread the copying over some pictures */
        if(t->rdp != t->in) { put_frame(t, t->fifo + (t->rdp % t->size) * fb); __sync_synchronize(); t->rdp++; }
        else if(t->eof && t->put >= t->eof && t->put < t->eof + 3) put_frame(t, NULL);
        else break;
    }
    if(!t->playing) {
        if(t->wait || t->frozen || !enough(t)) return;
        k.type = AICA_SM_ADPCM_LS; k.length = SLOTS * FSMP; k.loop = 1; k.loopend = AUD_LOOPEND(SLOTS * FSMP, 0); k.freq = t->h.rate; k.vol = t->vol * t->h.vol / 255;
        snd_sh4_to_aica_stop();
        for(c = 0; c < t->h.ch; c++) {
            k.base = t->ram + c * SLOTS * BLK; k.pan = t->h.ch == 2 ? c * 255 : (uint32_t)t->pan;
            chcmd(t->ch[c], AICA_CH_CMD_START | AICA_CH_START_DELAY, &k);
        }
        chcmd((1u << t->ch[0]) | (t->h.ch == 2 ? 1u << t->ch[1] : 0), AICA_CH_CMD_START | AICA_CH_START_SYNC, NULL);
        snd_sh4_to_aica_start();
        t->seen = timer_ms_gettime64(); t->left = (int)t->put * FSMP; t->t0 = t->seen + 30; t->playing = 1;
        return;
    }
    left = (int)(t->put - t->done) * FSMP - (int)(pos % FSMP); t->left = left; t->seen = now;
    if(t->frozen) return;
    if(!t->held && left < HOLD) { aud_underruns++; hold(t, 1); }
    else if(t->held && enough(t) && (left >= (SPREAD - 1) * FSMP || t->eof)) hold(t, 0);
}

int aud_stream_ms(int s) {
    stream *t = &S[s];
    uint32_t n = (t->put - t->done) + (t->in - t->rdp);
    return t->open ? (int)((uint64_t)n * FSMP * 1000 / t->h.rate) : 0;
}
int aud_stream_turn(int s) {
    stream *t = &S[s];
    if(!t->open || !t->playing || t->held || t->h.loop == 0xFFFFFFFF) return -1;
    int64_t len = (int64_t)(t->h.frames - t->h.loop) * FSMP, at = (int64_t)t->put * FSMP - t->left + (int64_t)((timer_ms_gettime64() - t->seen) * t->h.rate / 1000) - (int64_t)t->h.loop * FSMP;
    at %= len; if(at < 0) at += len;
    return (int)(at * 65536 / len);
}
int aud_stream_left_ms(int s) {
    stream *t = &S[s];
    if(!t->open) return 0;
    if(t->h.loop != 0xFFFFFFFF) return 0x7fffffff;
    return (int)((uint64_t)((t->h.frames - t->next) + (t->in - t->rdp) + (t->put - t->done)) * FSMP * 1000 / t->h.rate);
}
void aud_stream_volume(int s, int vol) { vol = clampi(vol, 0, 255); if(vol == S[s].vol) return; S[s].vol = vol; if(S[s].playing) svol(&S[s]); }
void aud_stream_pan(int s, int pan) { stream *t = &S[s]; pan = clampi(pan, 0, 255); if(pan == t->pan) return; t->pan = pan; if(t->playing && t->h.ch == 1) chset(t->ch[0], AICA_CH_UPDATE_SET_PAN, pan); }
void aud_stream_close(int s) {
    mutex_lock(&slock); S[s].open = 0; if(S[s].playing) sstop(&S[s]); mutex_unlock(&slock);
}
int  aud_stream_active(int s) { return S[s].open; }
void aud_stream_wait(int s, int on) { S[s].wait = on; }
void aud_stream_freeze(int s, int on) {
    stream *t = &S[s];
    mutex_lock(&slock);
    if(t->open) { if(on && t->playing && !t->held) hold(t, 1); t->frozen = on; }        /* off: pump() lets it go on as after an empty buffer */
    mutex_unlock(&slock);
}
int  aud_stream_cut(int s) { return S[s].cut; }

void aud_update(void) {
    static uint64_t was;
    uint64_t now = timer_ms_gettime64();
    int i;
    if(!ready) return;
    fluent = now - was < 40; was = now;
    probe(now);
    for(i = 0; i < VOICES; i++) if(V[i].on && !V[i].loop && now >= V[i].end) vstop(&V[i]);
    room_step(now); more(now);
    if(mutex_trylock(&slock)) return;                       /* being closed: next frame */
    if(redo) { redo = 0; for(i = 0; i < AUD_STREAMS; i += AUD_SONG2) if(S[i].playing) { sstop(&S[i]); S[i].cut = 1; S[i].open = 0; } }                      /* the music began with the wrong loop end: sound.c opens a song again */
    for(i = 0; i < AUD_STREAMS; i++) if(S[i].open) pump(&S[i]);
    mutex_unlock(&slock);
}
