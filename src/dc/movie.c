/* See movie.h. File format and measurements: docs/MOVIE.md */
#include <kos.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "movie.h"

#ifndef MOVIE_RING
#define MOVIE_RING   (1024 * 1024)      /* read ahead; the converter checks its files against this size */
#endif
#define CHUNK        (32 * 1024)
#define STREAM       1                  /* audio.c stream: the second one, so that a music thread filling stream 0 never touches it */
#define MAXDEC       3                  /* pictures decoded per call when behind */
#define TABLE        2048               /* 256 x 4 texels */

typedef struct { char magic[4]; uint16_t ver, ndict, w, h, tw, th; uint32_t frames, fn, fd, ao, al, vo, vl, maxp, pre; } hdr;
typedef struct { uint32_t size, flags, nraw, ndict; } pkt;      /* flags bit 0: tables follow, every block is coded */
typedef struct { uint32_t at, n; } run;                         /* in groups of 16 bytes = 4 blocks = 8x8 texels */

struct movie {
    hdr h; file_t f; uint8_t *ring, *own; void (*give)(void *p); int lent; uint32_t size, total;         /* total = bytes to read, whole sectors */
    volatile uint32_t wr, rd; volatile int err; int miss;                        /* wr: reading thread, rd: movie_frame */
    uint8_t *img; uint32_t imgsize, groups, nruns; run *runs; uint32_t dict[512]; int have, dirty;
    pvr_ptr_t tex[2]; int front; uint32_t *snd; int vol, sound, loop, started, shown;
    uint32_t next; uint64_t t0; movie_stat st;
};
movie_stat movie_last;
int movie_rgb565;
static uint8_t cnt[256];                /* per code byte: blocks with 4 numbers | blocks with a table entry << 4 */

static uint32_t unmix(uint32_t v) { uint32_t r = 0, i; for(i = 0; i < 16; i++) r |= (v >> (2 * i) & 1) << i; return r; }
static int pot(uint32_t v) { return v >= 16 && v <= 1024 && !(v & (v - 1)); }
static int fail(movie_t *m, const char *why) { if(!m->err) printf("CT3DC: movie: %s\n", why); m->err = 1; return -1; }

static int sane(const hdr *h, uint32_t len) {
    if(memcmp(h->magic, "CTMV", 4) || h->ver != 1 || h->ndict != 512 || !pot(h->tw) || !pot(h->th)) return 0;
    if(!h->w || !h->h || h->w % 8 || h->h % 16 || h->w > h->tw || h->h > h->th || !h->frames || h->frames > 200000) return 0;
    if(!h->fn || !h->fd || h->fn > 1000000 || h->fd > 1000000 || h->fn / h->fd > 60 || h->fd / h->fn > 10) return 0;
    if(h->vo < 2048 || h->vo % 2048 || h->vo > len || h->vl > len - h->vo || h->vl < h->frames * sizeof(pkt)) return 0;
    if(h->maxp < sizeof(pkt) || h->maxp > MOVIE_RING / 4 || h->pre > MOVIE_RING - CHUNK) return 0;
    return !h->al || (h->ao >= 2048 && h->ao % 2048 == 0 && h->al >= 2048 && h->ao < h->vo && h->al <= h->vo - h->ao && h->al < 4 << 20);
}

/* the parts of the texture memory that lie inside the picture; a texture that is not square is a row of squares */
static int layout(movie_t *m) {
    uint32_t w = m->h.w / 2, h = m->h.h / 2, s = (m->h.tw < m->h.th ? m->h.tw : m->h.th) / 2, n = m->h.tw * m->h.th / 4 / 32, i, pass;
    for(pass = 0; pass < 2; pass++) {
        uint32_t k = 0, end = ~0u;
        for(i = 0; i < n; i++) {
            uint32_t a = i * 32, q = a / (s * s) * s, r = a % (s * s), y = unmix(r), x = unmix(r >> 1);
            if(m->h.tw > m->h.th) x += q; else y += q;
            if(x >= w || y >= h) continue;
            if(i != end) { if(pass) { m->runs[k].at = i * 2; m->runs[k].n = 0; } k++; }
            if(pass) { m->runs[k - 1].n += 2; m->groups += 2; }
            end = i + 1;
        }
        m->nruns = k;
        if(!pass && !(m->runs = malloc(k * sizeof(run)))) return -1;
    }
    return m->groups * 64 == (uint32_t)m->h.w * m->h.h ? 0 : -1;
}

/* the caller's place helps out where the memory lies in pieces */
enum { OWN = 1, IMG = 2, SND = 4 };     /* in movie.lent */
static void *need(movie_t *m, const movie_opts *o, uint32_t n, int what) { void *p = memalign(32, n); if(!p && o && o->take && (p = o->take(n))) m->lent |= what; return p; }
static void drop(const movie_t *m, void *p, int what) { if(m->lent & what) m->give(p); else free(p); }
static movie_t *fresh(const hdr *h, uint32_t len, const movie_opts *o) {
    movie_t *m; int i, k;
    if(!sane(h, len) || !(m = calloc(1, sizeof(*m)))) return NULL;
    for(i = 0; i < 256; i++) for(k = cnt[i] = 0; k < 4; k++) { int c = i >> (2 * k) & 3; cnt[i] += c == 3 ? 1 : c ? 16 : 0; }
    m->h = *h; m->f = FILEHND_INVALID; m->shown = -1; m->total = (h->vl + 2047) & ~2047u;
    m->imgsize = TABLE + h->tw * h->th / 4;                     /* a multiple of 32, as pvr_mem_malloc and the transfer need */
    if(o && o->take) m->give = o->give;
    m->img = need(m, o, m->imgsize, IMG);
    m->tex[0] = pvr_mem_malloc(m->imgsize); m->tex[1] = pvr_mem_malloc(m->imgsize);
    if(!m->img || !m->tex[0] || !m->tex[1] || layout(m)) { printf("CT3DC: movie: out of memory\n"); movie_close(m); return NULL; }
    memset(m->img, 0, m->imgsize);
    m->st.ram = sizeof(*m) + m->imgsize + m->nruns * sizeof(run); m->st.vram = 2 * m->imgsize; m->st.lowest = ~0u;
    return m;
}

movie_t *movie_open_mem(const void *data, uint32_t len) {
    movie_t *m;
    hdr h;
    if(!data || ((uintptr_t)data & 31) || len < 2048) return NULL;
    memcpy(&h, data, sizeof(h)); h.al = 0;
    if(!(m = fresh(&h, len, NULL))) return NULL;
    m->ring = (uint8_t *)data + h.vo; m->size = m->wr = m->total = h.vl; m->loop = 1; m->h.pre = 0;
    return m;
}

static int get(file_t f, void *dst, uint32_t n) { return fs_read(f, dst, n) == (ssize_t)n ? 0 : -1; }

static movie_t *open_with(const char *path, int vol, const movie_opts *o) {
    file_t f = fs_open(path, O_RDONLY);
    uint8_t *sec = memalign(32, 2048);
    movie_t *m = NULL;
    uint32_t n;
    if(f == FILEHND_INVALID || !sec) printf("CT3DC: movie: no %s\n", path);
    else if(get(f, sec, 2048) || !(m = fresh((const hdr *)sec, fs_total(f), o))) printf("CT3DC: movie: cannot use %s\n", path);
    free(sec);
    if(!m) { if(f != FILEHND_INVALID) fs_close(f); return NULL; }
    m->f = f; m->vol = vol; m->size = m->total < MOVIE_RING ? (m->total + CHUNK - 1) / CHUNK * CHUNK : MOVIE_RING;
    n = (m->h.maxp + 31) & ~31u;
    if(o && o->take) {                                          /* the memory lies in pieces: a shorter way ahead is better than no film */
        while(!(m->own = o->take(m->size + n)) && m->size > MOVIE_RING / 4) m->size -= m->size > MOVIE_RING / 2 ? MOVIE_RING / 4 : MOVIE_RING / 8;
        if(m->own) m->lent |= OWN;
    }
    while(!m->own && !(m->own = memalign(32, m->size + n)) && m->size >= m->h.pre + 7 * CHUNK && m->size > 640 * 1024) m->size -= 4 * CHUNK;
    m->ring = m->own; m->st.ram += m->size + m->h.maxp;
    if(m->h.al) {
        n = (m->h.al + 2047) & ~2047u; m->snd = need(m, o, n, SND); m->st.ram += n;
        if(!m->snd || fs_seek(f, m->h.ao, SEEK_SET) != (off_t)m->h.ao || get(f, m->snd, n)) { drop(m, m->snd, SND); m->lent &= ~SND; m->snd = NULL; m->h.al = 0; }    /* silent */
    }
    if(!m->own || fs_total(f) < (size_t)m->h.vo + m->total || fs_seek(f, m->h.vo, SEEK_SET) != (off_t)m->h.vo) { fail(m, "cannot start"); movie_close(m); return NULL; }
    return m;
}
movie_t *movie_open(const char *path, int vol) { return open_with(path, vol, NULL); }

void movie_close(movie_t *m) {
    int i;
    if(!m) return;
    if(m->sound) aud_stream_close(STREAM);
    if(m->f != FILEHND_INVALID) fs_close(m->f);
    for(i = 0; i < 2; i++) if(m->tex[i]) pvr_mem_free(m->tex[i]);
    drop(m, m->own, OWN); drop(m, m->snd, SND); drop(m, m->img, IMG); free(m->runs); free(m);
}

/* ---- reading */
int movie_room(const movie_t *m) {
    uint32_t n = m->total - m->wr;
    return m->own && !m->err && n && m->wr + (n < CHUNK ? n : CHUNK) - m->rd <= m->size;
}
int movie_fill(movie_t *m) {
    uint32_t n = m->total - m->wr, at = m->wr % m->size;
    if(m->err) return -1;
    if(!movie_room(m)) return 0;
    if(n > CHUNK) n = CHUNK;
    /* the lid, or a bad place on the disc: the next call tries the same piece again. gdrom.c has tried it 7 times already, the fifth time here is the end */
    if(get(m->f, m->ring + at, n)) { if(++m->miss > 4 || fs_seek(m->f, m->h.vo + m->wr, SEEK_SET) != (off_t)(m->h.vo + m->wr)) return fail(m, "read error"); return -1; }
    m->miss = 0;
    /* a packet that crosses the end of the ring is read on from a copy of the beginning */
    if(at < m->h.maxp) memcpy(m->ring + m->size + at, m->ring + at, n < m->h.maxp - at ? n : m->h.maxp - at);
    __sync_synchronize();
    m->wr += n;
    return 1;
}

/* ---- pictures */
static const pkt *peek(const movie_t *m, uint32_t at) {         /* the packet at stream position `at` if it is complete */
    uint32_t have = m->wr - at;
    const pkt *p = (const pkt *)(m->ring + at % m->size);
    __sync_synchronize();
    return have >= sizeof(pkt) && have >= p->size ? p : NULL;
}
static int good(const movie_t *m, const pkt *p) {
    uint32_t nb = m->groups * 4;
    return p->size <= m->h.maxp && p->size >= sizeof(pkt) && p->nraw <= nb && p->ndict <= nb - p->nraw &&
           p->size == ((sizeof(pkt) + (p->flags & 1 ? TABLE + 2048 : 0) + p->nraw * 4 + m->groups + p->ndict + 3) & ~3u);
}

static int decode(movie_t *m, const pkt *p) {
    const uint8_t *q = (const uint8_t *)(p + 1), *c, *e;
    const uint32_t *raw, *d0 = m->dict, *d1 = m->dict + 256;
    uint32_t *o, sum = 0, i, r;
    if(p->flags & 1) { memcpy(m->img, q, TABLE); memcpy(m->dict, q + TABLE, 2048); q += TABLE + 2048; }
    else if(!m->have) return fail(m, "no first picture");
    raw = (const uint32_t *)q; c = q + p->nraw * 4; e = c + m->groups;
    if(!(p->flags & 1) && !p->nraw && !p->ndict) return 0;                      /* the same picture again */
    {   uint32_t a = 0, b = 0;                                                  /* the loop below trusts these numbers */
        for(i = 0; i < m->groups; i++) { sum = cnt[c[i]]; a += sum & 15; b += sum >> 4; }
        if(a != p->nraw || b != p->ndict) return fail(m, "damaged picture"); }
    for(r = 0; r < m->nruns; r++) {
        o = (uint32_t *)(m->img + TABLE) + m->runs[r].at * 4;
        for(i = m->runs[r].n; i; i--, o += 4) {
            uint32_t k = *c++;
            int j;
            if(!k) continue;
            if(k == 0xFF) { o[0] = raw[0]; o[1] = raw[1]; o[2] = raw[2]; o[3] = raw[3]; raw += 4; continue; }
            for(j = 0; j < 4; j++, k >>= 2) switch(k & 3) { case 1: o[j] = d0[*e++]; break; case 2: o[j] = d1[*e++]; break; case 3: o[j] = *raw++; break; }
        }
    }
    m->have = m->dirty = 1;
    return 0;
}

static int cl(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void load(movie_t *m) {
    int b = !m->front;
    uint8_t *t = m->tex[b];
    uint32_t r;
    if(movie_rgb565) {
        static uint16_t rgb[1024] __attribute__((aligned(32)));
        const uint8_t *s = m->img;
        int i, k;
        for(i = 0; i < 1024; i += 4, s += 8) for(k = 0; k < 4; k++) {           /* left texels carry U, right ones V */
            int y = s[(k & 3) * 2 + 1], u = s[(k & 1) * 2] - 128, v = s[(k & 1) * 2 + 4] - 128;
            rgb[i + k] = cl(y + v * 11 / 8 + 4) >> 3 << 11 | cl(y - (u * 11 + v * 22) / 32 + 2) >> 2 << 5 | cl(y + u * 55 / 32 + 4) >> 3;
        }
        pvr_txr_load(rgb, t, TABLE);
    }
    else pvr_txr_load(m->img, t, TABLE);
    for(r = 0; r < m->nruns; r++) { uint32_t a = TABLE + m->runs[r].at * 16; pvr_txr_load(m->img + a, t + a, m->runs[r].n * 16); }
    m->front = b; m->dirty = 0;
}

static int sread(void *user, uint32_t off, void *dst, uint32_t len) {
    movie_t *m = user;
    if(off > m->h.al || len > m->h.al - off) return -1;
    memcpy(dst, (uint8_t *)m->snd + off, len);
    return 0;
}
static uint32_t took(uint64_t t, uint32_t *sum, uint32_t *max) { uint32_t d = (uint32_t)(timer_us_gettime64() - t); *sum += d; if(d > *max) *max = d; return d; }

int movie_frame(movie_t *m) {
    uint32_t due, k, left, at, seen = 0;
    const pkt *p;
    uint64_t t;
    if(!m->started) {
        k = m->h.pre + 2 * CHUNK; if(k > m->size - CHUNK) k = m->size - CHUNK;
        if(m->own && !m->err && m->wr < m->total && m->wr < k) { m->st.waits++; return 0; }
        if(m->snd && !aud_stream_open(STREAM, sread, m, m->vol)) {      /* starts inside aud_update when 8 blocks are there */
            m->sound = 1; while(aud_stream_fill(STREAM) > 0) ;
            aud_update();
        }
        m->t0 = timer_us_gettime64(); m->started = 1;
    }
    if(m->sound) while(aud_stream_fill(STREAM) > 0) ;                   /* copies from RAM */
    t = timer_us_gettime64();
    due = (uint32_t)((t - m->t0) * m->h.fn / ((uint64_t)m->h.fd * 1000000));
    if(m->loop && due >= m->h.frames && m->next >= m->h.frames) {
        uint64_t len = (uint64_t)m->h.frames * m->h.fd * 1000000 / m->h.fn;
        m->t0 += due / m->h.frames * len; due %= m->h.frames; m->next = 0; m->rd = 0;
    }
    /* far behind: go on at the newest picture that needs no earlier one */
    if(due < m->h.frames && due > m->next + 4) {
        uint32_t best = 0, bat = 0;
        for(k = m->next, at = m->rd; k <= due && (p = peek(m, at)); k++, at += p->size) { if(!good(m, p)) break; if(p->flags & 1) { best = k; bat = at; } }
        if(best > m->next) { m->st.dropped += best - m->next; m->next = best; m->rd = bat; }
    }
    for(k = 0; k < MAXDEC && m->next < m->h.frames && m->next <= due; k++) {
        if(!(p = peek(m, m->rd))) {
            if(m->wr - m->rd >= sizeof(pkt) && !good(m, (const pkt *)(m->ring + m->rd % m->size))) return fail(m, "damaged packet");
            if(m->err || m->wr == m->total) return fail(m, "ends too early");
            m->st.late++; break;
        }
        if(!good(m, p)) return fail(m, "damaged packet");
        if(decode(m, p)) return -1;
        m->rd += p->size; m->next++; seen++;
    }
    if(seen) {
        took(t, &m->st.dec_us, &m->st.dec_max); m->st.dropped += seen - 1; m->st.shown++;
        if(m->dirty) { t = timer_us_gettime64(); load(m); took(t, &m->st.load_us, &m->st.load_max); }
        m->shown = m->next - 1;
    }
    left = m->wr - m->rd;
    if(m->own && m->wr < m->total && left < m->st.lowest) m->st.lowest = left;
    return !m->loop && m->next >= m->h.frames && due >= m->h.frames;
}

int movie_shown(const movie_t *m) { return m->shown; }
int movie_texture(const movie_t *m, movie_tex *t) {
    if(m->shown < 0) return -1;
    t->ptr = m->tex[m->front]; t->fmt = (movie_rgb565 ? PVR_TXRFMT_RGB565 : PVR_TXRFMT_YUV422) | PVR_TXRFMT_VQ_ENABLE | PVR_TXRFMT_TWIDDLED;
    t->tw = m->h.tw; t->th = m->h.th; t->w = m->h.w; t->h = m->h.h;
    return 0;
}
void movie_stats(const movie_t *m, movie_stat *s) { *s = m->st; }

static void quad(float x, float y, float w, float h, float z, float u0, float v0, float u1, float v1, uint32_t argb) {
    pvr_vertex_t v;
    int i;
    memset(&v, 0, sizeof(v)); v.z = z; v.argb = argb;
    for(i = 0; i < 4; i++) {
        v.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.x = i & 2 ? x + w : x; v.y = i & 1 ? y : y + h; v.u = i & 2 ? u1 : u0; v.v = i & 1 ? v0 : v1;
        pvr_prim(&v, sizeof(v));
    }
}
void movie_draw(movie_t *m, float x, float y, float w, float h, float z, uint32_t argb) {
    pvr_poly_cxt_t c;
    pvr_poly_hdr_t hd;
    movie_tex t;
    if(movie_texture(m, &t)) return;
    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, t.fmt, t.tw, t.th, t.ptr, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE; c.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(&hd, &c);
    pvr_prim(&hd, sizeof(hd));
    /* the original also leaves out one texel at every edge (0x1BBDF0) */
    quad(x, y, w, h, z, 1.f / t.tw, 1.f / t.th, (t.w - 1.f) / t.tw, (t.h - 1.f) / t.th, argb);
}

/* ---- everything in one call */
static movie_t *playing;                /* by movie_play */
void movie_pause(int on) {
    static uint64_t since;
    if(!playing || !playing->started || on == !!since) return;
    if(on) since = timer_us_gettime64(); else { playing->t0 += timer_us_gettime64() - since; since = 0; }
    if(playing->sound) aud_stream_freeze(STREAM, on);
}
typedef struct { movie_t *m; semaphore_t sem; volatile int quit, idle; } reader;
static void *read_thread(void *a) {
    reader *r = a;
    for(;;) {
        r->idle = 1;
        sem_wait(&r->sem);              /* never sem_wait_timed: docs/AUDIO.md */
        while(!r->quit && movie_fill(r->m) > 0) ;
        if(r->quit) return NULL;
    }
}

int movie_play(const char *path, const movie_opts *o) {
    static const movie_opts none = { 0, 255, 0, 0, 0, 0, NULL, 0, 0, NULL, NULL, NULL, NULL, NULL };
    reader r;
    kthread_t *th;
    uint32_t old = ~0u, now;
    int st = 0, res, stuck = 0, last = -1, cued = 0, lent = 0;
    if(!o) o = &none;
    memset(&r, 0, sizeof(r)); memset(&movie_last, 0, sizeof(movie_last));
    if(o->share) o->share(0);
    if(!(r.m = open_with(path, o->vol, o))) return MOVIE_FAILED;
    sem_init(&r.sem, 0); playing = r.m;
    if(!(th = thd_create(false, read_thread, &r))) { playing = NULL; sem_destroy(&r.sem); movie_close(r.m); return MOVIE_FAILED; }
    for(res = MOVIE_END;;) {
        pvr_wait_ready();
        aud_update();
        if((st = movie_frame(r.m))) { if(st < 0) res = MOVIE_FAILED; break; }
        if(o->on_cue && !cued && movie_shown(r.m) >= o->cue) { cued = 1; o->on_cue(); }
        if(o->frames > 0 && movie_shown(r.m) >= o->frames) break;
        if(o->share) {          /* full: the drive belongs to the others until 0.3 MB are used up, half a second. What is left then is good for a second and more */
            uint32_t left = r.m->wr - r.m->rd, all = r.m->wr >= r.m->total;
            if(!lent && r.idle && (all || (!movie_room(r.m) && r.m->size > MOVIE_RING / 2))) o->share(lent = 1); else if(lent && !all && left < r.m->size - MOVIE_RING * 5 / 16) o->share(lent = 0);
        }
        if(r.idle && !lent && movie_room(r.m)) { r.idle = 0; sem_signal(&r.sem); }
        if(movie_shown(r.m) == last && ++stuck > 1200) { printf("CT3DC: movie: no data for 20 s\n"); res = MOVIE_FAILED; break; }
        if(movie_shown(r.m) != last) { last = movie_shown(r.m); stuck = 0; }
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        if(last < 0 || o->w > 0) {      /* black until the first picture, and around a smaller one */
            pvr_poly_cxt_t c;
            pvr_poly_hdr_t hd;
            pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY); c.gen.culling = PVR_CULLING_NONE; pvr_poly_compile(&hd, &c);
            pvr_prim(&hd, sizeof(hd)); quad(0, 0, 640, 480, 0.5f, 0, 0, 0, 0, 0xFF000000);
        }
        if(o->w > 0) movie_draw(r.m, o->x, o->y, o->w, o->h, 1, 0xFFFFFFFF); else movie_draw(r.m, 0, 0, 640, 480, 1, 0xFFFFFFFF);
        pvr_list_finish();
        if(o->over) { pvr_list_begin(PVR_LIST_TR_POLY); o->over((last < 0 ? 0 : last) * 2); pvr_list_finish(); }
        pvr_scene_finish();
        now = 0;
        MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
            if(c) now |= c->buttons;
        MAPLE_FOREACH_END()
        if(now & ~old & o->skip) { res = MOVIE_SKIPPED; break; }        /* a button that is still held from before does not count */
        old = now;
        if(o->tick) o->tick();
    }
    playing = NULL; r.quit = 1; sem_signal(&r.sem); thd_join(th, NULL); sem_destroy(&r.sem);
    pvr_wait_ready(); pvr_wait_render_done();
    movie_stats(r.m, &movie_last); movie_close(r.m);
    return res;
}
