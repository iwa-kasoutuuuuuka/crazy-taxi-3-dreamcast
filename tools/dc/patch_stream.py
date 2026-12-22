"""Joined disc reads for the viewer, as a change to src/dc/viewer/viewer.c: usage patch_stream.py viewer.c OUT.c     (explained in docs/HARDWARE.md)
The next chunk is chosen as before; wanted chunks lying next to it in the file come along in the same read (up to JOIN_BYTES, gaps up to JOIN_GAP are read over).
Whole sectors into one buffer: fs_iso9660 otherwise issues a second drive command for every odd end. Costs JOIN_BYTES of RAM."""
import sys
src = open(sys.argv[1], encoding="utf-8").read()
def rep(a, b):
    global src
    assert src.count(a) == 1, ("viewer.c has changed near", a[:70], src.count(a)); src = src.replace(a, b)
rep("static volatile int io_chunk = -1;\n", """static volatile int io_chunk = -1;
#define JOIN_BYTES (128 * 1024)
#define JOIN_GAP   (64 * 1024)
#define JOIN_MAX   64
#define SECTORS(n) (((n) + 2047) & ~2047u)
static uint8_t *join_buf;                               /* whole sectors, at least the largest chunk */
static uint16_t *by_pos, *pos_of;                       /* chunks in file order, and back */
static uint16_t join_list[JOIN_MAX];
static int join_n;
static uint32_t join_from, join_to;
""")
rep("""        int ok = read_at(dir[c].offset, slot[c].data, dir[c].size) &&
                 ((ctpk_chunk_t *)slot[c].data)->magic == CTPK_CHUNK_MAGIC;
        slot[c].state = ok ? 2 : 3;
""", """        int ok = read_at(join_from, join_buf, join_to - join_from);
        for(int k = 0; k < join_n; k++) {
            int i = join_list[k];
            if(ok) memcpy(slot[i].data, join_buf + (dir[i].offset - join_from), dir[i].size);
            slot[i].state = ok && ((ctpk_chunk_t *)slot[i].data)->magic == CHUNK_MAGIC_HERE ? 2 : 3;
        }
""".replace("CHUNK_MAGIC_HERE", "CTPK_CHUNK_MAGIC"))
rep("""    free(slot); free(txaddr); free(dir); free(tex); free(path);
""", """    free(slot); free(txaddr); free(dir); free(tex); free(path);
    free(join_buf); free(by_pos); free(pos_of); join_buf = NULL; by_pos = pos_of = NULL;
""")
rep("    if(!load_textures(&hd, tex, txaddr)) return 0;\n", """    if(!load_textures(&hd, tex, txaddr)) return 0;
    join_buf = memalign(32, SECTORS(hd.max_chunk_size) > JOIN_BYTES ? SECTORS(hd.max_chunk_size) : JOIN_BYTES);
    by_pos = malloc(hd.chunk_count * 2); pos_of = malloc(hd.chunk_count * 2);
    if(!join_buf || !by_pos || !pos_of) return 0;
    for(uint32_t i = 0; i < hd.chunk_count; i++) by_pos[i] = i;
    qsort(by_pos, hd.chunk_count, 2, cmp_pos);
    for(uint32_t i = 0; i < hd.chunk_count; i++) pos_of[by_pos[i]] = i;
""")
rep("static int load_city(const char *name) {\n", """static int cmp_pos(const void *a, const void *b) {
    uint32_t x = dir[*(const uint16_t *)a].offset, y = dir[*(const uint16_t *)b].offset;
    return x < y ? -1 : x > y;
}

static int load_city(const char *name) {
""")
rep("static int stream(void) {\n", """/* chunks next to "best" in the file that are wanted too; nothing is thrown out for them */
static void join_reads(int best) {
    join_n = 1; join_list[0] = best;
    join_from = dir[best].offset; join_to = join_from + SECTORS(dir[best].size);
    for(int step = 1; step >= -1; step -= 2)
        for(int k = pos_of[best] + step; k >= 0 && k < (int)hd.chunk_count && join_n < JOIN_MAX; k += step) {
            int c = by_pos[k];
            uint32_t a = dir[c].offset, b = a + SECTORS(dir[c].size);
            if(step > 0 ? a > join_to + JOIN_GAP || b - join_from > JOIN_BYTES : b + JOIN_GAP < join_from || join_to - a > JOIN_BYTES) break;
            if(slot[c].state != 0 || chunk_dist(c) >= far_dist) continue;
            if(resident + dir[c].size > RAM_BUDGET || !(slot[c].data = memalign(32, dir[c].size))) break;
            resident += dir[c].size; slot[c].state = 1; join_list[join_n++] = c;
            if(step > 0) join_to = b; else join_from = a;
        }
}

static int stream(void) {
""")
rep("    slot[best].state = 1;\n    io_chunk = best;\n", "    slot[best].state = 1;\n    join_reads(best);\n    io_chunk = best;\n")
open(sys.argv[2], "w", encoding="utf-8", newline="\n").write(src); print("ok")
