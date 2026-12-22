/* PC test: the viewer's own drawing code (citydraw.c, scenery.c) reads and draws the Crazy X packs.  Linked with src/host/host.c (ASan/UBSan).
   Runs from crazyx_test.sh:  load DATA_DIR OUT_DIR x1f 24 1000 */
#include <kos.h>
#include "citydraw.h"
#include "scenery.h"
#include "crazyx_ref.h"
extern char **environ;
static ctpk_header_t hd; static ctpk_dir_t *dir; static uint8_t *file, **ch;
static const void *get(int i) { return ch[i]; }
int viewer_main(void) {
    pvr_init_params_t pp = {{32, 0, 16, 0, 16}, 40000 * 32 + 65536, 0, 0, 0, 2, 0}; pvr_init(&pp);
    size_t v0 = pvr_mem_available(), v1, v2; if (!scenery_load_file("/cd/ac.sky")) { printf("BAD sky\n"); return 1; } v1 = pvr_mem_available();
    file_t f = fs_open("/cd/ac.pak", O_RDONLY); size_t n = fs_total(f); file = memalign(32, n); if (fs_read(f, file, n) != (ssize_t)n) return 1; fs_close(f);
    memcpy(&hd, file, sizeof hd); if (hd.magic != CTPK_MAGIC || hd.version != CTPK2_VERSION) { printf("BAD header\n"); return 1; }
    dir = (void *)(file + hd.chunk_dir_offset); const ctpk_texture_t *tx = (void *)(file + hd.texture_dir_offset); pvr_ptr_t *ad = calloc(hd.texture_count + 1, sizeof *ad); ch = calloc(hd.chunk_count, sizeof *ch);
    for (uint32_t i = 0; i < hd.texture_count; i++) { if (!(ad[i] = pvr_mem_malloc(tx[i].size))) { printf("BAD no VRAM\n"); return 1; } pvr_txr_load(file + hd.texture_data_offset + tx[i].offset, ad[i], tx[i].size); }
    v2 = pvr_mem_available();
    for (uint32_t i = 0; i < hd.chunk_count; i++) { ch[i] = memalign(32, dir[i].size); memcpy(ch[i], file + dir[i].offset, dir[i].size); if (!cd_fix_chunk(ch[i], dir[i].size, tx, ad)) { printf("BAD chunk %u\n", i); return 1; } }
    extern const char *load_city; const CxStage *s = NULL; for (int i = 0; i < CX_STAGES; i++) if (!strcmp(cx_stage(i)->file, load_city)) s = cx_stage(i);
    int most = 0, drop = 0, sky = 0; if (!s) return 1;
    for (int k = 0;; k++) {
        float a = s->yaw * 9.58738e-5f + k * .2618f, F[3] = {sinf(a) * .97f, -.243f, cosf(a) * .97f}, R[3] = {-cosf(a), 0, sinf(a)}, U[3], e[3] = {s->start[0], s->start[1] + 25, s->start[2]}; matrix_t m; pvr_dr_state_t dr; int sent;
        U[0] = R[1]*F[2] - R[2]*F[1]; U[1] = R[2]*F[0] - R[0]*F[2]; U[2] = R[0]*F[1] - R[1]*F[0];
        for (int c = 0; c < 4; c++) { float r = c < 3 ? R[c] : -(R[0]*e[0] + R[1]*e[1] + R[2]*e[2]), u = c < 3 ? U[c] : -(U[0]*e[0] + U[1]*e[1] + U[2]*e[2]), w = c < 3 ? F[c] : -(F[0]*e[0] + F[1]*e[1] + F[2]*e[2]); m[c][0] = 320*w + FOCAL*r; m[c][1] = 240*w - FOCAL*u; m[c][2] = 0; m[c][3] = w; }
        if (k == 23) printf("load: chunks %u textures %u VRAM pak %zu sky %zu KB, most TA %d of 40000 (sky %d), dropped %d, far %.0f\n", hd.chunk_count, hd.texture_count, (v1 - v2) >> 10, (v0 - v1) >> 10, most, sky, drop, hd.draw_distance);
        pvr_wait_ready(); pvr_scene_begin(); cd_begin(e, F, R, U, hd.draw_distance); cd_collect(dir, (int)hd.chunk_count, get); scenery_begin(m, e, (uint32_t)k * 7, 0); sent = 0;
        for (int l = 0; l < 3; l++) { pvr_dr_init(&dr); pvr_dr_init(&cd_dr); pvr_list_begin(l * 2); sent += scenery_draw(l, &dr, 32000 - sent); cd_draw_city(l, 40000 - sent); pvr_list_finish(); }
        if (sent + cd_stat.sent > most) most = sent + cd_stat.sent; if (sent > sky) sky = sent; drop += cd_stat.dropped + scenery_dropped; pvr_scene_finish();
    }
}
