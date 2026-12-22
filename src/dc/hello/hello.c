/* Toolchain smoke test: one shaded PVR triangle, Start exits, frame stats on the debug console. */
#include <kos.h>

KOS_INIT_FLAGS(INIT_DEFAULT);

static void vtx(uint32_t flags, float x, float y, uint32_t argb) {
    pvr_vertex_t v = { .flags = flags, .x = x, .y = y, .z = 1.0f, .argb = argb };
    pvr_prim(&v, sizeof(v));
}

int main(void) {
    pvr_poly_cxt_t cxt;
    pvr_poly_hdr_t hdr;
    int frame = 0;

    pvr_init_defaults();
    pvr_set_bg_color(0.1f, 0.2f, 0.5f);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cxt);
    printf("CT3DC: hello, pvr mem free %lu\n", (unsigned long)pvr_mem_available());

    for(;;) {
        float s = fsin(frame * 0.03f) * 120.0f;

        pvr_wait_ready();
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        pvr_prim(&hdr, sizeof(hdr));
        vtx(PVR_CMD_VERTEX, 320.0f - s, 100.0f, 0xffffd000);
        vtx(PVR_CMD_VERTEX, 480.0f, 380.0f, 0xffff4000);
        vtx(PVR_CMD_VERTEX_EOL, 160.0f, 380.0f, 0xffffffff);
        pvr_list_finish();
        pvr_scene_finish();

        if(++frame % 300 == 0) {
            pvr_stats_t st;
            pvr_get_stats(&st);
            printf("CT3DC: frame %d, %.1f fps\n", frame, (double)st.frame_rate);
        }

        MAPLE_FOREACH_BEGIN(MAPLE_FUNC_CONTROLLER, cont_state_t, c)
            if(c->buttons & CONT_START) return 0;
        MAPLE_FOREACH_END()
    }
}
