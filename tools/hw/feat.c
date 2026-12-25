/* feat.c - what the tiles of dumped pictures give the model of the graphics chip, to fit its constants to the console (tools/hw/fit_gpu.py)
 * feat OUT.bin LINES CODES BYPASS a.ta b.ta ...     OUT.bin: PM_TILES records pm_tile per picture; the .vram lies beside the .ta */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pvrmodel.h"
static uint8_t *file(const char *n, size_t *len) { FILE *f = fopen(n, "rb"); if(!f) { perror(n); exit(1); } fseek(f, 0, 2); *len = ftell(f); rewind(f); uint8_t *p = malloc(*len + 32); if(fread(p, 1, *len, f) != *len) exit(1); fclose(f); return p; }
int main(int c, char **v) {
    if(c < 6) return 2;
    FILE *o = fopen(v[1], "wb"); pm_c.lines = atoi(v[2]); pm_c.codes = atoi(v[3]); pm_bypass = atoi(v[4]); pm_tl = malloc(PM_TILES * sizeof(pm_tile));
    for(int i = 5; i < c; i++) {
        char b[700]; size_t n, m; snprintf(b, sizeof(b), "%.*s.vram", (int)strlen(v[i]) - 3, v[i]); static pm_result r;
        uint8_t *t = file(v[i], &n), *vr = file(b, &m); pm_run(t, n, vr, &r, NULL); fwrite(pm_tl, sizeof(pm_tile), PM_TILES, o); free(t); free(vr);
        printf("%s %.4f\n", v[i], r.ms[PM_MID]);
    }
    fclose(o); return 0;
}
