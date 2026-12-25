/* part of tools/sides_port.c: the things that the code of the original places (scenery.c).  The table of a .sky file, then the matrix of one entry at a time in 1/60 s */
#include "scenery.c"
#include <stdio.h>
int s_sky(const char *file) {
    static ctpk_dir_t d[256]; static scn_item_t t[256]; ctpk_header_t h; FILE *f = fopen(file, "rb"); if (!f) return 0;
    if (fread(&h, sizeof h, 1, f) != 1 || h.reserved[1] > 256 || h.chunk_count > 256) { fclose(f); return 0; }
    fseek(f, h.chunk_dir_offset, 0); fread(d, sizeof d[0], h.chunk_count, f); fseek(f, h.reserved[0], 0); fread(t, sizeof t[0], h.reserved[1], f); fclose(f);
    dir = d; item = t; nitem = h.reserved[1]; nchunk = h.chunk_count; return nitem;
}
void s_place(int i, int now, float o[14]) { place_t m; frame = now; memset(eye, 0, sizeof eye); place(&item[i], m); memcpy(o, m, 48); o[12] = (float)(item[i].flags); o[13] = (float)dir[item[i].chunk].id; }
