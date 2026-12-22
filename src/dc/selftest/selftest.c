/* Crazy Taxi 3 DC - self test for a real console: measures disc, bus, PVR and timing, shows tables on screen and serial.
 * How to read the numbers: docs/HARDWARE.md.  Data file: /cd/speed.bin (sector n starts with the word n ^ SEED).
 * Pages turn every 12 s; A or right = next, B or left = back, START = measure again, X + Y = show the crash screen on purpose.
 * Optional /cd/crash.txt, one digit: 1 assert, 2 illegal instruction, 3 odd address, 4 hang, 5 failures inside steps that are survived. */
#include <kos.h>
#include <malloc.h>
#include <stdarg.h>
#include <string.h>
#include <assert.h>
#include "crash.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define SEED  0x5EC7071Du
#define VBUF  (1280 * 1024)
#define BUF   (256 * 1024)

/* ---------------------------------------------------------------- result pages */
#define PAGES 5
#define LINES 16
static char text[PAGES][LINES][52];
static int nline[PAGES], page, failed;
static const char *const title[PAGES] = { "DISC", "SEEK", "BUS AND CPU", "PVR RENDER", "TIMING, MEMORY, ERRORS" };

static void out(const char *fmt, ...) {
    char s[96];
    va_list a;
    va_start(a, fmt); vsnprintf(s, sizeof(s), fmt, a); va_end(a);
    printf("SELFTEST %d: %s\n", page + 1, s);
    if(nline[page] < LINES) { s[48] = 0; strcpy(text[page][nline[page]++], s); }
}

static void show_page(int p) {
    char s[64];
    crash_clear(0x0008);
    snprintf(s, sizeof(s), "CT3 SELFTEST %d/%d  %s", p + 1, PAGES, title[p]);
    crash_text(32, 22, 1, 0xffe0, s);
    for(int i = 0; i < nline[p]; i++) crash_text(32, 50 + 24 * i, 1, strstr(text[p][i], "NG") ? 0xfa28 : 0xffff, text[p][i]);
    crash_text(32, 438, 1, 0xffe0, failed ? "SOME STEPS FAILED (NG)" : "ALL STEPS RAN");
}

/* ---------------------------------------------------------------- PVR events */
static const uint16_t evt[6] = { ASIC_EVT_PVR_ISP_OUTOFMEM, ASIC_EVT_PVR_STRIP_HALT, 0x0202, ASIC_EVT_PVR_OPB_OUTOFMEM, ASIC_EVT_PVR_TA_INPUT_ERR, ASIC_EVT_PVR_TA_INPUT_OVERFLOW };
static volatile uint32_t errs[6], late;
static volatile uint64_t t_vbl, t_done;
static asic_evt_handler_entry_t old_done;
static void on_err(uint32_t code, void *d) { (void)code; ++*(volatile uint32_t *)d; }
static void on_vbl(uint32_t code, void *d) { (void)code; (void)d; t_vbl = timer_ns_gettime64(); }
static void on_done(uint32_t code, void *d) { (void)d; t_done = timer_ns_gettime64(); if(old_done.hdl) old_done.hdl(code, old_done.data); }
static uint32_t err_sum(void) { uint32_t s = 0; for(int i = 0; i < 6; i++) s += errs[i]; return s; }
static int wait_pvr(void) { for(int i = 0; i < 30; i++) { if(pvr_wait_ready() == 0) return 1; late++; } return 0; }
static void idle_pvr(void) { wait_pvr(); pvr_wait_render_done(); uint64_t v = t_vbl; for(int i = 0; i < 60 && t_vbl == v; i++) thd_sleep(1); }

/* ---------------------------------------------------------------- steps */
static jmp_buf jb;
static uint8_t *buf;
static file_t fd = FILEHND_INVALID;
static uint32_t nsec, badsec;

static void run(const char *name, int seconds, void (*f)(void)) {
    static const char *cur;                             /* static: survive longjmp */
    static uint32_t e;
    e = err_sum();
    cur = name;
    crash_stage(name); crash_watchdog(seconds);
    idle_pvr();
    crash_clear(0x0008); crash_text(32, 200, 2, 0xffff, "MEASURING"); crash_text(32, 260, 1, 0xffe0, name);
    crash_text(32, 300, 1, 0xffff, "SCREEN MAY FLICKER. WAIT FOR THE TABLES.");
    if(!setjmp(jb)) { crash_trap(&jb); f(); }
    else { failed++; out("%s: NG", cur); out(" NG %.44s", crash_why()); }
    crash_trap(NULL);
    if(err_sum() != e) out("%s: NG, %lu PVR ERRORS", cur, (unsigned long)(err_sum() - e));
    crash_watchdog(0);
}

static float us(uint64_t t0) { return (float)(timer_us_gettime64() - t0); }

static void s_info(void) {
    int st = -1, type = -1, cable = vid_check_cable();
    cdrom_get_status(&st, &type);
    out("BUILD %s", __DATE__ " " __TIME__);
    out("CABLE %s  DISC %s", cable == CT_VGA ? "VGA" : cable == CT_RGB ? "RGB" : cable == CT_COMPOSITE ? "COMPOSITE" : "?",
        type == CD_GDROM ? "GD-ROM" : type == CD_CDROM_XA ? "CD-ROM XA" : type == CD_CDROM ? "CD-ROM" : "?");
}

static int read_sectors(uint32_t s, uint32_t n) {
    if(fs_seek(fd, (off_t)s * 2048, SEEK_SET) < 0 || fs_read(fd, buf, n * 2048) != (ssize_t)(n * 2048)) return 0;
    for(uint32_t i = 0; i < n; i++) if(*(uint32_t *)(buf + i * 2048) != ((s + i) ^ SEED)) badsec++;
    return 1;
}

static void seq(const char *name, uint32_t at, uint32_t total, uint32_t block) {
    if(!read_sectors(at, block)) { failed++; out("%s: NG READ", name); return; }
    uint64_t t = timer_us_gettime64();
    uint32_t n = 0;
    while(n < total && us(t) < 5e6f) { if(!read_sectors(at + block + n, block)) { failed++; out("%s: NG READ", name); return; } n += block; }
    out("%-22s %6.0f KB/S", name, (double)(n * 2.0e6f / us(t)));
}

static void s_open(void) {
    if((fd = fs_open("/cd/speed.bin", O_RDONLY)) == FILEHND_INVALID) { failed++; out("SPEED.BIN: NG, NOT FOUND"); return; }
    nsec = fs_total(fd) / 2048;
    out("SPEED.BIN %lu MB", (unsigned long)(nsec / 512));
}

static void s_seq(void) {
    if(nsec < 6000) return;
    seq("READ 128K, FILE START", 0, 1536, 64);
    seq("READ 128K, MIDDLE", nsec / 2, 1536, 64);
    seq("READ 128K, FILE END", nsec - 1700, 1536, 64);
    seq("READ 32K BLOCKS", 2000, 768, 16);
    seq("READ 12K BLOCKS", 3000, 600, 6);
    seq("READ 2K BLOCKS", 4000, 256, 1);
    if(badsec) { failed++; out("WRONG DATA: NG, %lu SECTORS", (unsigned long)badsec); } else out("DATA CHECK OK");
}

static void s_seek(void) {
    static const uint32_t dist[7] = { 1, 8, 64, 512, 2048, 6144, 16000 };
    if(nsec < 6000) return;
    out("JUMP, THEN READ 2K    AVG MS   MAX MS");
    for(int k = 0; k < 7; k++) {
        float sum = 0, mx = 0;
        int n = 0;
        if(dist[k] + 4000 > nsec) break;
        for(int i = 0; i < 10; i++) {                   /* alternately forward and back */
            uint32_t a = 100 + i * 211, b = a + 4 + dist[k];
            if(!read_sectors(i & 1 ? b : a, 4)) { failed++; out("SEEK: NG READ"); return; }
            uint64_t t = timer_us_gettime64();
            if(!read_sectors(i & 1 ? a : b, 1)) { failed++; out("SEEK: NG READ"); return; }
            float d = us(t) * 1e-3f;
            sum += d; n++;
            if(d > mx) mx = d;
        }
        out("%7lu KB SKIPPED     %6.1f   %6.1f", (unsigned long)(dist[k] * 2), (double)(sum / n), (double)mx);
    }
}

/* like the game: 12 KB pieces from a 12 MB file, in random order, sorted, joined; and the price of an odd length */
static void s_city(void) {
    uint32_t p[24], r = 12345;
    if(nsec < 6200) return;
    for(int i = 0; i < 24; i++) { r = r * 1103515245u + 12345u; p[i] = (r >> 8) % 6000; }
    for(int pass = 0; pass < 2; pass++) {
        uint64_t t = timer_us_gettime64();
        for(int i = 0; i < 24; i++) if(!read_sectors(p[i], 6)) { failed++; out("CITY: NG READ"); return; }
        out("%-22s %5.1f MS EACH", pass ? "12K PIECES, SORTED" : "12K PIECES, RANDOM", (double)(us(t) * 1e-3f / 24));
        for(int i = 1; i < 24; i++) for(int j = i; j > 0 && p[j] < p[j - 1]; j--) { uint32_t x = p[j]; p[j] = p[j - 1]; p[j - 1] = x; }
    }
    for(int odd = 0; odd < 2; odd++) {
        uint64_t t = timer_us_gettime64();
        for(int i = 0; i < 16; i++) { fs_seek(fd, (1000 + odd * 500 + i * 6) * 2048, SEEK_SET); fs_read(fd, buf, 12288 - odd * 1000); }
        out("%-22s %5.1f MS EACH", odd ? "11.3K IN ROW (TAIL)" : "12.0K IN ROW", (double)(us(t) * 1e-3f / 16));
    }
}

static void s_upload(void) {
    pvr_ptr_t v = pvr_mem_malloc(BUF);
    uint8_t *b2 = memalign(32, BUF);
    if(!v || !b2) { failed++; out("UPLOAD: NG, NO MEMORY"); return; }
    uint64_t t = timer_us_gettime64();
    for(int i = 0; i < 8; i++) pvr_txr_load(buf, v, BUF);
    out("%-24s %6.1f MB/S", "TEXTURE, STORE QUEUE", (double)(8 * BUF / us(t)));
    dcache_flush_range((uintptr_t)buf, BUF);
    t = timer_us_gettime64();
    int ok = 1;
    for(int i = 0; i < 8; i++) if(pvr_txr_load_dma(buf, v, BUF, true, NULL, NULL) < 0) ok = 0;
    if(ok) out("%-24s %6.1f MB/S", "TEXTURE, DMA", (double)(8 * BUF / us(t))); else { failed++; out("TEXTURE DMA: NG"); }
    t = timer_us_gettime64();
    for(int i = 0; i < 8; i++) memcpy(b2, buf, BUF);
    out("%-24s %6.1f MB/S", "MEMCPY RAM TO RAM", (double)(8 * BUF / us(t)));
    free(b2); pvr_mem_free(v);
}

/* ---------------------------------------------------------------- scenes */
#define NTEX 48
static pvr_ptr_t tx[NTEX];
static pvr_dr_state_t dr;

static void s_textures(void) {                          /* 128x128 with mip levels, about 2 MB, noise = worst case for the cache */
    uint32_t n = 43704, r = 1;
    uint16_t *p = (uint16_t *)buf;
    for(int k = 0; k < NTEX; k++) {
        if(!tx[k] && !(tx[k] = pvr_mem_malloc(n))) { failed++; out("TEXTURES: NG, VRAM FULL AT %d", k); return; }
        uint16_t base = (uint16_t)(k * 2621 | 0x4208);
        for(uint32_t i = 0; i < n / 2; i++) { r = r * 1103515245u + 12345u; p[i] = base ^ ((r >> 16) & 0x18e3); }
        pvr_txr_load(p, tx[k], n);
    }
}

static inline void put(uint32_t f, float x, float y, float z, float u, float v, uint32_t c) {
    pvr_vertex_t *o = pvr_dr_target(dr);
    o->flags = f; o->x = x; o->y = y; o->z = z; o->u = u; o->v = v; o->argb = c; o->oargb = 0;
    pvr_dr_commit(o);
}

static void head(int list, int t) {
    pvr_poly_cxt_t cx;
    pvr_poly_hdr_t h;
    pvr_poly_cxt_txr(&cx, list, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, 128, 128, tx[t], PVR_FILTER_BILINEAR);
    cx.txr.mipmap = PVR_MIPMAP_ENABLE;
    cx.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&h, &cx);
    void *o = pvr_dr_target(dr);
    memcpy(o, &h, 32);
    pvr_dr_commit(o);
}

/* opaque: rows of strips, "layers" full pictures behind each other, near ones first; translucent: full-screen or stacked small quads */
static int g_rows, g_cols, g_layers, g_tr, g_small;
static void scene(void) {
    pvr_scene_begin();
    pvr_dr_init(&dr);
    pvr_list_begin(PVR_LIST_OP_POLY);
    for(int l = 0; l < g_layers; l++) {
        float z = 1.0f / (10.0f + l * 10.0f), h = 480.0f / g_rows, w = 640.0f / g_cols;
        for(int r = 0; r < g_rows; r++) {
            head(PVR_LIST_OP_POLY, (r + l * 7) % NTEX);
            for(int c = 0; c <= g_cols; c++) {
                put(PVR_CMD_VERTEX, c * w, r * h + h, z, c * w / 128.0f, (r + 1) * h / 128.0f, 0xffffffff);
                put(c == g_cols ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, c * w, r * h, z, c * w / 128.0f, r * h / 128.0f, 0xffc0c0c0);
            }
        }
    }
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    for(int i = 0; i < g_tr; i++) {
        float z = 1.0f + i * 0.01f, x0 = g_small ? 288.0f : 0.0f, y0 = g_small ? 208.0f : 0.0f, x1 = g_small ? 352.0f : 640.0f, y1 = g_small ? 272.0f : 480.0f;
        if(!(i & 15)) head(PVR_LIST_TR_POLY, i / 16 % NTEX);
        put(PVR_CMD_VERTEX, x0, y1, z, 0, (y1 - y0) / 128.0f, 0x40ffffff); put(PVR_CMD_VERTEX, x0, y0, z, 0, 0, 0x40ffffff);
        put(PVR_CMD_VERTEX, x1, y1, z, (x1 - x0) / 128.0f, (y1 - y0) / 128.0f, 0x40ffffff); put(PVR_CMD_VERTEX_EOL, x1, y0, z, (x1 - x0) / 128.0f, 0, 0x40ffffff);
    }
    pvr_list_finish();
    pvr_dr_finish();
    pvr_scene_finish();
}

static void measure(const char *name, int rows, int cols, int layers, int tr, int small) {
    float rnd = 0, cpu = 0, mx = 0;
    pvr_stats_t st = { 0 };
    int n = 0;
    uint32_t e = err_sum(), l0 = late;
    uint64_t t0 = 0;
    g_rows = rows; g_cols = cols; g_layers = layers; g_tr = tr; g_small = small;
    for(int i = 0; i < 24; i++) {
        if(!wait_pvr()) { failed++; out("%s: NG, PVR STUCK", name); return; }
        if(i == 4) t0 = timer_us_gettime64();
        if(i >= 7) { pvr_get_stats(&st); float r = st.rnd_last_time * 1e-6f; rnd += r; n++; if(r > mx) mx = r; }
        uint64_t t = timer_us_gettime64();
        scene();
        if(i >= 4) cpu += us(t);
    }
    float frame = us(t0) / 20.0f;
    out("%-15s%5.1f %5.1f %5.1f %5.1f%5u", name, (double)(rnd / n), (double)mx, (double)(cpu * 0.001f / 20), (double)(frame * 0.001f), (unsigned)(st.vtx_buffer_used / 1024));
    if(err_sum() != e || late != l0) { failed++; out(" NG: %lu ERRORS, %lu TIMEOUTS", (unsigned long)(err_sum() - e), (unsigned long)(late - l0)); }
}

static void s_opaque(void) {
    static const int rows[7] = { 0, 13, 26, 52, 78, 104, 156 };         /* x 32 columns x 2 x 3 layers */
    out("SCENE          RENDER  MAX   CPU FRAME VB KB");
    for(int i = 0; i < 7; i++) {
        char s[24];
        snprintf(s, sizeof(s), "OPAQUE %5d", rows[i] * 32 * 2 * 3);
        measure(s, rows[i], 32, rows[i] ? 3 : 0, 0, 0);
    }
}
static void s_fill(void) { measure("OP 6 LAYERS", 26, 32, 6, 0, 0); }
static void s_trans(void) {
    static const int n[4] = { 1, 2, 4, 8 };
    char s[24];
    for(int i = 0; i < 4; i++) { snprintf(s, sizeof(s), "FULL TRANS %2d", n[i]); measure(s, 0, 1, 0, n[i], 0); }
    measure("SMALL TRANS 64", 0, 1, 0, 64, 1);
    measure("SMALL TRANS 256", 0, 1, 0, 256, 1);
}

/* vertex cost: tiny strips at the screen edge so that the picture itself costs nothing */
static void s_submit(void) {
    enum { N = 16000 };
    static struct { int16_t x, y, z, u; uint32_t c; int16_t v, pad; } src[1024] __attribute__((aligned(32)));
    static matrix_t m __attribute__((aligned(32))) = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0.001f }, { 0, 0, 100, 1 } };
    for(int i = 0; i < 1024; i++) { src[i].x = 40 + i % 7; src[i].y = 40 + i % 5; src[i].z = 10 + i % 3; src[i].c = 0xff808080; }
    for(int mode = 0; mode < 3; mode++) {
        if(!wait_pvr()) { failed++; out("SUBMIT: NG, PVR STUCK"); return; }
        pvr_scene_begin();
        pvr_dr_init(&dr);
        pvr_list_begin(PVR_LIST_OP_POLY);
        head(PVR_LIST_OP_POLY, 0);
        mat_load(&m);
        uint64_t t = timer_us_gettime64();
        if(mode == 0) for(int i = 0; i < N; i++) put((i & 15) == 15 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, 40.0f + (i & 3), 40.0f + (i & 1), 0.1f, 0, 0, 0xffffffff);
        else if(mode == 1) for(int i = 0; i < N; i++) {
            const __typeof__(*src) *s = &src[i & 1023];
            register float x __asm__("fr12") = s->x, y __asm__("fr13") = s->y, z __asm__("fr14") = s->z, w __asm__("fr15") = 1.0f;
            mat_trans_nodiv(x, y, z, w);
            float q = 1.0f / w;
            put((i & 15) == 15 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, x * q, y * q, q, s->u * 0.01f, s->v * 0.01f, s->c);
        }
        else for(int i = 0; i < N; i++) {
            pvr_vertex_t v = { .flags = (i & 15) == 15 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX, .x = 40.0f + (i & 3), .y = 40.0f + (i & 1), .z = 0.1f, .argb = 0xffffffff };
            pvr_prim(&v, 32);
        }
        float d = us(t);
        pvr_list_finish(); pvr_dr_finish(); pvr_scene_finish();
        static const char *const nm[3] = { "VERTEX, DIRECT", "VERTEX, TRANSFORM+DIRECT", "VERTEX, PVR_PRIM" };
        out("%-24s %6.0f NS", nm[mode], (double)(d * 1000.0f / N));
    }
}

static void s_wait(void) {
    float a = 0, am = 0, b = 0, bm = 0;
    uint64_t v0, v1;
    g_layers = 1; g_rows = 4; g_cols = 4; g_tr = 0;
    for(int i = 0; i < 64; i++) {
        if(!wait_pvr()) { failed++; out("WAIT: NG, PVR STUCK"); return; }
        float d = (float)(timer_ns_gettime64() - t_vbl) * 1e-3f;
        if(i >= 4) { a += d; if(d > am) am = d; }
        scene();
    }
    idle_pvr();
    for(int i = 0; i < 32; i++) {
        wait_pvr(); scene();
        for(int k = 0; k < 40 && pvr_check_ready() < 0; k++) thd_sleep(1);
        if(pvr_wait_render_done() < 0) { failed++; out("RENDER DONE: NG, TIMEOUT"); return; }
        float d = (float)(timer_ns_gettime64() - t_done) * 1e-3f;
        b += d; if(d > bm) bm = d;
    }
    out("WAKE UP LATE BY         AVG US   MAX US");
    out("PVR_WAIT_READY          %6.0f   %6.0f", (double)(a / 60), (double)am);
    out("PVR_WAIT_RENDER_DONE    %6.0f   %6.0f", (double)(b / 32), (double)bm);
    static const int ms[3] = { 1, 5, 16 };
    for(int k = 0; k < 3; k++) {
        float s = 0, mx = 0;
        for(int i = 0; i < 20; i++) { uint64_t t = timer_us_gettime64(); thd_sleep(ms[k]); float d = us(t) - ms[k] * 1000.0f; s += d; if(d > mx) mx = d; }
        out("THD_SLEEP(%-2d)           %6.0f   %6.0f", ms[k], (double)(s / 20), (double)mx);
    }
    v0 = t_vbl; for(int i = 0; i < 60; i++) { uint64_t v = t_vbl; while(t_vbl == v) thd_pass(); } v1 = t_vbl;
    out("PICTURE RATE            %6.2f HZ", (double)(60.0e9f / (float)(v1 - v0)));
}

static void s_memory(void) {
    size_t lo = 0, hi = 16 << 20;
    while(hi - lo > 4096) { size_t m = (lo + hi) / 2; void *p = malloc(m); if(p) { lo = m; free(p); } else hi = m; }
    out("LARGEST FREE RAM BLOCK  %6u KB", (unsigned)(lo / 1024));
    out("FREE VRAM               %6u KB", (unsigned)(pvr_mem_available() / 1024));
}

static void s_errors(void) {
    out("ISP MEM %lu  STRIP %lu  TA MEM %lu", (unsigned long)errs[0], (unsigned long)errs[1], (unsigned long)errs[2]);
    out("OPB %lu  TA INPUT %lu  OVERFLOW %lu", (unsigned long)errs[3], (unsigned long)errs[4], (unsigned long)errs[5]);
    out("PVR TIMEOUTS %lu   FAILED STEPS %d", (unsigned long)late, failed);
}

/* ---------------------------------------------------------------- failures on purpose */
static void f_assert(void) { assert(nsec == 0xdeadbeef); }
static void f_illegal(void) { __asm__ volatile(".word 0xfffd"); }
static void f_address(void) { volatile uint32_t *p = (volatile uint32_t *)(buf + 1); out("ODD ADDRESS READ GAVE %08lx", (unsigned long)*p); }
static void f_hang(void) { for(;;) thd_pass(); }

static int crash_file(void) {
    char c = 0;
    file_t f = fs_open("/cd/crash.txt", O_RDONLY);
    if(f == FILEHND_INVALID) return 0;
    fs_read(f, &c, 1); fs_close(f);
    return c - '0';
}

int main(void) {
    pvr_init_params_t pp = { { PVR_BINSIZE_32, PVR_BINSIZE_0, PVR_BINSIZE_16, PVR_BINSIZE_0, PVR_BINSIZE_16 }, VBUF, 0, 0, 0, 2, 0 };
    crash_init();
    crash_stage("PVR INIT"); crash_watchdog(20);
    pvr_init(&pp);
    for(int i = 0; i < 6; i++) { asic_evt_set_handler(evt[i], on_err, (void *)&errs[i]); asic_evt_enable(evt[i], ASIC_IRQ_DEFAULT); }
    old_done = asic_evt_set_handler(ASIC_EVT_PVR_RENDERDONE_TSP, on_done, NULL);
    vblank_handler_add(on_vbl, NULL);
    buf = memalign(32, BUF);
    if(!buf) { printf("SELFTEST: no memory\n"); return 1; }
    int bad = crash_file();

    for(;;) {
        memset(nline, 0, sizeof(nline)); failed = 0; badsec = 0; late = 0;
        for(int i = 0; i < 6; i++) errs[i] = 0;
        page = 0;
        run("INFO", 20, s_info);
        run("OPEN SPEED.BIN", 30, s_open);
        if(bad == 1 || bad == 2 || bad == 3 || bad == 4) {
            static void (*const f[4])(void) = { f_assert, f_illegal, f_address, f_hang };
            crash_stage("CRASH TEST ON PURPOSE"); crash_watchdog(5);
            f[bad - 1]();
            printf("SELFTEST: crash test %d did not stop the program\n", bad); crash_watchdog(0);
        }
        if(bad == 5) { run("TEST: ASSERT", 20, f_assert); run("TEST: ILLEGAL OPCODE", 20, f_illegal); run("TEST: ODD ADDRESS", 20, f_address); }
        run("SEQUENTIAL READ", 90, s_seq);
        page = 1;
        run("SEEK", 90, s_seek);
        run("CITY-LIKE READS", 60, s_city);
        if(fd != FILEHND_INVALID) fs_close(fd);
        fd = FILEHND_INVALID;
        page = 2;
        run("UPLOAD", 20, s_upload);
        run("TEXTURES", 20, s_textures);
        run("VERTEX SUBMIT", 20, s_submit);
        page = 3;
        run("OPAQUE SCENES", 60, s_opaque);
        run("OPAQUE LAYERS", 30, s_fill);
        run("TRANSLUCENT", 60, s_trans);
        page = 4;
        run("WAIT ACCURACY", 30, s_wait);
        run("MEMORY", 20, s_memory);
        run("ERROR COUNTERS", 20, s_errors);
        crash_stage("RESULT TABLES");
        idle_pvr();
        printf("SELFTEST: finished, %d failed\n", failed);

        uint32_t old = ~0u;
        for(int p = 0, again = 0; !again;) {
            int step = 1;
            show_page(p);
            for(uint64_t t = timer_ms_gettime64(); timer_ms_gettime64() - t < 12000;) {
                uint32_t b = 0, press;
                MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
                    b |= c->buttons;
                MAPLE_FOREACH_END()
                press = b & ~old; old = b;
                if((b & (CONT_X | CONT_Y)) == (CONT_X | CONT_Y)) { crash_stage("CRASH TEST (X+Y)"); f_assert(); }
                if(press & CONT_START) { again = 1; break; }
                if(press & (CONT_A | CONT_DPAD_RIGHT)) break;
                if(press & (CONT_B | CONT_DPAD_LEFT)) { step = PAGES - 1; break; }
                thd_sleep(16);
            }
            p = (p + step) % PAGES;
        }
    }
}
