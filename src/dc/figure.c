/* figure.c - see figure.h. The addresses are those of default.xbe; how they were read: docs/UI.md */
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "figure.h"
#include "chars.h"
#include "readahead.h"
#define FOCAL 554.2563f                     /* 320 / tan 30, 0xA9E60; w = 1 - z */
#define MAXV 256
#define MAXTX 32
#define IDLE_LIMIT 90                       /* pictures: after that the file is read directly */

/* by person 0..11 = figure type - 13. 0x1D1030: dance and how many times it runs in one loop of the song; 0x1A3C84: after the choice; 0x1A3CE8: place and yaw */
static const struct { uint32_t idle, chosen; float speed, x, y, z, yaw; } P[12] = {
    { 0x2479B4, 0x246000, 4, 10, -8.75f, -29.4f, -.3665f }, { 0x24A770, 0x248DE4, 4, 10, -8.8f, -29.6f, -.1571f }, { 0x24E04C, 0x24C230, 4, 10, -8.8f, -29.6f, 0 }, { 0x2502C8, 0x24E9A0, 10, 10, -8.8f, -29.6f, 0 },
    { 0x2527F8, 0x250CDC, 8, 10, -8.9f, -29.8f, -.4014f }, { 0x25490C, 0x253200, 8, 10, -8.65f, -28.4f, -.1396f }, { 0x2574F0, 0x255274, 4, 10, -8.8f, -29.2f, -.2269f }, { 0x25BE04, 0x2598FC, 4, 10, -9.5f, -31, -.2094f },
    { 0x260A38, 0x25EDE8, 2.6667f, 10, -8.65f, -29.2f, -.1745f }, { 0x2670FC, 0x26548C, 8, 10, -8.7f, -29.4f, -.2094f }, { 0x26A5C0, 0x26802C, 8, 10, -8.8f, -30.4f, -.2792f }, { 0x26D3E0, 0x26B9F0, 4, 11, -8.4f, -28.2f, -.2792f } };
/* what flattens the figure to its shadow: scale 1, .001, 1, turned by 0xF24A and 0xE870 and by 3 rad, as 0x7E7B0 leaves it on the matrix stack */
static const float FLAT[3][3] = { { -.8879f, 0, -.4601f }, { -.2515f, .0008f, .4853f }, { .3853f, .0005f, -.7435f } };

static struct { int person; uint8_t *pak; size_t size; int ntx; pvr_ptr_t tx[MAXTX]; const ctpk_texture_t *t; ct_char c; } F = { .person = -1 };
static struct { int n, age; pvr_ptr_t tx[MAXTX]; } gone;                  /* textures a picture may still be using */
static void *mot; static ct_motions set;
static int fresh;                                                          /* steps since this figure came: up to 5 = from motion 0 to its dance */
static float slide = 20, turn; static int still, seen = -1, waited, clock_;
static int step_cursor = -1, gesture;

static void drop_tx(void) { for(int i = 0; i < gone.n; i++) pvr_mem_free(gone.tx[i]); gone.n = 0; }
static void drop_figure(int keep_pak) {                 /* gone must be empty */
    memcpy(gone.tx, F.tx, sizeof(gone.tx)); gone.n = F.ntx; gone.age = 0; F.ntx = 0;
    if(!keep_pak) { free(F.pak); F.pak = NULL; F.person = -1; }
}
/* NULL = not yet (*wait = 1) or not on the disc */
static void *fetch(const char *name, size_t *n, int *wait) {
    char fn[24]; void *p = NULL;
    *wait = 0;
    if(!ra_ready(name, 0, 0) && ra_want(name, 0, 0, RA_DRIVER) && ++waited < IDLE_LIMIT) { *wait = 1; return NULL; }
    waited = 0;
    snprintf(fn, sizeof(fn), "/cd/%s", name);
    file_t f = fs_open(fn, O_RDONLY);
    if(f == FILEHND_INVALID) return NULL;
    *n = fs_total(f);
    if((p = memalign(32, (*n + 31) & ~(size_t)31))) {
        int ok = 0;
        for(int k = 0; k < 3 && !ok; k++) ok = fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, p, *n) == (ssize_t)*n;
        if(!ok) { free(p); p = NULL; }
    }
    fs_close(f);
    return p;
}
static void open_figure(int person, const void *map, size_t map_size) {
    const ctpk_header_t *h = (const ctpk_header_t *)F.pak; char name[8];
    snprintf(name, sizeof(name), "d%02d", person);
    const ct_figure *f = ct_figure_find(map, map_size, name);
    F.person = person;                                  /* a bad file is not read again and again */
    if(!f || F.size < sizeof(*h) || ct_char_open(&F.c, f, F.pak, F.size) <= 0 || h->texture_count > MAXTX) { free(F.pak); F.pak = NULL; return; }
    F.t = (const ctpk_texture_t *)(F.pak + h->texture_dir_offset);
    for(uint32_t i = 0; i < h->texture_count; i++) {
        uint32_t n = (F.t[i].size + 31) & ~31u;
        if(!(F.tx[i] = pvr_mem_malloc(n))) { printf("CT3DC: no VRAM for the driver in the menu\n"); return; }      /* the ones before are given back with the figure; fig_draw needs all of them */
        F.ntx = (int)i + 1;
        pvr_txr_load(F.pak + h->texture_data_offset + F.t[i].offset, F.tx[i], n);
    }
    slide = 20; fresh = 0;
}

void fig_menu(const menu_t *m, const void *map, size_t map_size) {
    static int no_mot;
    int want = menu_person(m), wait; size_t n;
    if(gone.n && ++gone.age > 3) drop_tx();
    if(m->screen < MENU_RULES) { if(F.pak && !gone.n) drop_figure(0); seen = -1; return; }
    if(!map || no_mot) return;
    if(!mot) {                                          /* 47 KB, from the list of rules on until the round begins */
        if((mot = fetch("menu.mot", &n, &wait)) && !ct_motions_open(&set, mot, n)) { free(mot); mot = NULL; }
        if(!mot && !wait) { no_mot = 1; printf("CT3DC: no menu.mot\n"); }
        return;
    }
    if(want != seen) { seen = want; still = waited = 0; }
    if(want < 0 || want == F.person || gone.n || ++still < 6) return;      /* the player is still on his way */
    char name[16]; snprintf(name, sizeof(name), "d%02d.pak", want);
    void *p = fetch(name, &n, &wait);
    if(wait) return;
    drop_figure(0); F.pak = p; F.size = n;
    if(p) open_figure(want, map, map_size); else F.person = want;
}

void fig_step(const menu_t *m, int t) {
    static const uint16_t LOOP[4] = { 598, 572, 618, 425 };                 /* steps: bgm01, bgm06, bgm11, bgm00; for the PC and while the song is not heard yet */
    int p = menu_person(m);
    if(m->screen != MENU_DRIVER || p < 0) { step_cursor = -1; slide = 20; fresh = 0; gesture = 0; return; }
    if(p != step_cursor) { step_cursor = p; slide = 20; fresh = 0; }                   /* 0x6EFC9 */
    if(F.person == p) { if(fresh < 6) fresh++; if(slide > P[p].x) slide -= 1; else slide = P[p].x; }
    gesture = m->gesture;
    if(gesture) return;                                                     /* the dance stops where it is, the gesture takes over */
    clock_++;
    int len = LOOP[m->stage >= 0 ? 3 : m->city < 0 || m->city > 2 ? 0 : m->city];
    float fine = (float)(clock_ % len) / (float)len;
    if(t < 0) { turn = fine; return; }
    /* the sound chip tells its place every 10 ms or so: go on with the clock and take over a little of the difference */
    float d = (float)t / 65536.0f - (turn += 1.0f / (float)len);
    d -= floorf(d + .5f);
    turn += d > .02f || d < -.02f ? d : d * .1f;
    turn -= floorf(turn);
}

static struct { float x, y, z; } tv[MAXV];
static int parts(const ct_part *part, int n, const ct_mtx root, float zq, uint32_t *head, int shadow, pvr_dr_state_t *dr) {
    static matrix_t mm __attribute__((aligned(32)));
    int sent = 0;
    for(int i = 0; i < n; i++) {
        const ctpk_chunk_t *c = part[i].chunk; const ctpk_mesh_t *me = (const ctpk_mesh_t *)(c + 1); ct_mtx t;
        ct_part_matrix(&part[i], t); ct_mul((const float (*)[3])t, root, t);
        for(int k = 0; k < 4; k++) {
            float w = (k == 3 ? 1.0f : 0.0f) - t[k][2];
            mm[k][0] = 320.0f * w + FOCAL * t[k][0]; mm[k][1] = 240.0f * w - FOCAL * t[k][1]; mm[k][2] = 0; mm[k][3] = w;
        }
        mat_load(&mm);
        for(int j = 0; j < c->mesh_count; j++, me++) {
            if(me->vertex_count > MAXV || !me->index_count || (shadow && me->list != CTPK_LIST_OP)) continue;
            const ctpk_vertex_t *vb = (const ctpk_vertex_t *)((const uint8_t *)c + c->vertex_offset) + me->first_vertex;
            const uint16_t *ix = (const uint16_t *)((const uint8_t *)c + c->index_offset) + me->first_index, *end = ix + me->index_count;
            int tex = !shadow && me->texture != CTPK_NO_TEXTURE;
            for(int k = 0; k < me->vertex_count; k++) {
                register float x __asm__("fr12") = vb[k].x, y __asm__("fr13") = vb[k].y, z __asm__("fr14") = vb[k].z, w __asm__("fr15") = 1.0f;
                mat_trans_nodiv(x, y, z, w);
                float q = w > 1.0f ? 1.0f / w : 1.0f;
                tv[k].x = x * q; tv[k].y = y * q; tv[k].z = zq + 2000.0f * q - (shadow ? 2.0f : 0.0f);
            }
            uint32_t h1 = 6u << 29 | (shadow || me->flags & CTPK_MESH_TWO_SIDED ? 0u : 3u << 27) | (tex ? 1u << 25 : 0) | 1u << 23, h2 = 1u << 29 | 2u << 22 | 3u << 6, h3 = 0;
            if(tex) {
                const ctpk_texture_t *x = &F.t[me->texture];
                h2 = 1u << 29 | 2u << 22 | (uint32_t)(me->uv_mode & 15) << 15 | 1u << 13 | (uint32_t)me->tex_env << 6 | (uint32_t)(x->mip_adjust & 15) << 8 | (uint32_t)(__builtin_ctz(x->width) - 3) << 3 | (uint32_t)(__builtin_ctz(x->height) - 3);
                h3 = x->tcw | ((((uint32_t)(uintptr_t)F.tx[me->texture] - x->reserved0) & 0x7fffff) >> 3);      /* reserved0: a short codebook lies before the picture */
            }
            if(head[0] != h1 || head[1] != h2 || head[2] != h3) {
                uint32_t *h = (uint32_t *)pvr_dr_target(*dr);
                h[0] = 0x808C0000u | (tex ? 8 : 0) | 2; h[1] = head[0] = h1; h[2] = head[1] = h2; h[3] = head[2] = h3; h[4] = h[5] = h[6] = h[7] = 0;
                pvr_dr_commit(h); sent += 32;
            }
            for(; ix < end; ix++) {
                const ctpk_vertex_t *v = &vb[*ix & CTPK_INDEX_MASK]; int k = *ix & CTPK_INDEX_MASK; uint32_t q = v->rgb565;
                pvr_vertex_t *o = pvr_dr_target(*dr);
                o->flags = *ix & CTPK_STRIP_END ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                o->x = tv[k].x; o->y = tv[k].y; o->z = tv[k].z; o->u = v->u * me->u_scale; o->v = v->v * me->v_scale;
                o->argb = shadow ? 0xff000000u : 0xff000000u | (q >> 11) * 255 / 31 << 16 | (q >> 5 & 63) * 255 / 63 << 8 | (q & 31) * 255 / 31; o->oargb = 0;
                pvr_dr_commit(o); sent += 32;
            }
        }
    }
    return sent;
}
int fig_draw(int p, float zq, pvr_dr_state_t *dr) {
    static ct_mtx node[CT_NODES]; ct_part part[CT_NODES]; ct_mtx root; float ch[CT_MAX_CH], b[CT_MAX_CH]; uint8_t sel[2]; uint32_t head[3] = { 0, 0, 0 };
    if(p < 0 || p > 11 || p != F.person || !F.pak || !F.ntx || F.ntx != (int)((const ctpk_header_t *)F.pak)->texture_count || !mot) return 0;
    const ct_motion *m = ct_motion_find(&set, P[p].idle), *g = ct_motion_find(&set, P[p].chosen);
    if(!m || !g) return 0;
    int n, rig;
    float now = turn * P[p].speed * (float)m->frames + 2;                   /* 0x95ED0 */
    if(gesture < 6) {
        const ct_motion *z = fresh < 6 ? ct_motion_find(&set, 0) : NULL;
        n = ct_motion_eval(&set, m, z ? 0 : now, CT_MAX_CH, ch); rig = m->rig;
        if(z) {                                                             /* 0x7EAC0: cleared, that is motion 0; the song sets its time, the dance waits at 0 */
            int k = ct_motion_eval(&set, z, turn * P[p].speed * (float)z->frames + 2, CT_MAX_CH, b);
            ct_motion_blend(ch, b, fresh > 1 ? 1 - .2f * (float)(fresh - 1) : 1, n < k ? n : k, rig);
        }
        if(gesture > 1) {                                                   /* 0x960F0: five steps from one to the other */
            int k = ct_motion_eval(&set, g, 0, CT_MAX_CH, b);
            ct_motion_blend(ch, b, .2f * (float)(gesture - 1), n < k ? n : k, rig);
        }
    } else {
        float t = (float)(gesture - 6), last = (float)g->frames - 1;        /* once, then it stays */
        n = ct_motion_eval(&set, g, t < last ? t : last, CT_MAX_CH, ch); rig = g->rig;
    }
    ct_pose(ch, n, rig, NULL, node); ct_hands(ch, n, sel);
    int k = ct_char_parts(&F.c, (const ct_mtx *)node, sel, 0xffff, part), sent;
    float co = cosf(3.0f + P[p].yaw), si = sinf(3.0f + P[p].yaw);
    root[0][0] = co; root[0][1] = 0; root[0][2] = -si; root[1][0] = 0; root[1][1] = 1; root[1][2] = 0; root[2][0] = si; root[2][1] = 0; root[2][2] = co;
    root[3][0] = slide; root[3][1] = P[p].y; root[3][2] = P[p].z;
    sent = parts(part, k, (const float (*)[3])root, zq, head, 0, dr);
    memcpy(root, FLAT, sizeof(FLAT));
    return sent + parts(part, k, (const float (*)[3])root, zq, head, 1, dr);
}
int fig_has(int person) { return F.pak && F.person == person; }
void fig_end(int person) {
    drop_tx(); drop_figure(person >= 0 && person == F.person); drop_tx();
    free(mot); mot = NULL; seen = step_cursor = -1; gesture = 0;
}
void *fig_take(int person, size_t *size) {
    uint8_t *p = F.person == person ? F.pak : NULL;
    if(!p) free(F.pak); else *size = F.size;
    F.pak = NULL; F.person = -1;
    return p;
}
