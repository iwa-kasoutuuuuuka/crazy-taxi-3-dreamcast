/* leafzone.c - tools/dc/leafvis.c with places: from which part of the course does a leaf card show?  gcc -O3 -shared; used by leaf_zones.py */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define W 320
#define H 240
#define F 207.846f                      /* half of the game's 415.692 at 640 x 480 */
typedef struct { float p[3][3], uv[3][2]; int card, tex; } tri_t;       /* card -1 = solid thing; tex -1 = drawn from one side only */
/* most[card * nz + z]: largest number of pixels of the card over all views from zone z.
 * With draw (card * nz + z, 1 = drawn): only these cards; hole[view * 3] = pixels that show leaves with all cards / something else behind them now / another leaf card;
 * most then = largest number of such holes that the missing card leaves */
void views(const tri_t *t, int nt, const unsigned char *alpha, int ts, const float (*eye)[5], int nv, int ncard, const int *zone, int nz, int *most, const unsigned char *draw, int *hole) {
    int *cnt = malloc(ncard * 4 + 4), *id = malloc(W * H * 4), *old = malloc(W * H * 4); float *zb = malloc(W * H * 4);
    for(int v = 0; v < nv; v++) {
        float cy = cosf(eye[v][3]), sy = sinf(eye[v][3]), cp = cosf(eye[v][4]), sp = sinf(eye[v][4]);
        float f[3] = { sy * cp, sp, cy * cp }, r[3] = { cy, 0, -sy }, u[3] = { -sy * sp, cp, -cy * sp };
        for(int pass = 0; pass < (draw ? 2 : 1); pass++) {
        for(int i = 0; i < W * H; i++) { id[i] = -2; zb[i] = 0; }
        for(int k = 0; k < nt; k++) {
            if(pass && t[k].card >= 0 && !draw[t[k].card * nz + zone[v]]) continue;
            float q[4][5], c[3][5]; int n = 0;
            for(int i = 0; i < 3; i++) { float d[3]; for(int j = 0; j < 3; j++) d[j] = t[k].p[i][j] - eye[v][j];
                c[i][0] = d[0]*r[0]+d[1]*r[1]+d[2]*r[2]; c[i][1] = d[0]*u[0]+d[1]*u[1]+d[2]*u[2]; c[i][2] = d[0]*f[0]+d[1]*f[1]+d[2]*f[2]; c[i][3] = t[k].uv[i][0]; c[i][4] = t[k].uv[i][1]; }
            for(int i = 0; i < 3; i++) { float *a = c[i], *b = c[(i + 1) % 3]; if(a[2] > 4) memcpy(q[n++], a, 20); if((a[2] > 4) != (b[2] > 4)) { float s = (4 - a[2]) / (b[2] - a[2]); for(int j = 0; j < 5; j++) q[n][j] = a[j] + (b[j] - a[j]) * s; n++; } }
            for(int m = 2; m < n; m++) {
                float *a = q[0], *b = q[m - 1], *g = q[m]; float X[3], Y[3], Z[3], *s[3] = { a, b, g };
                for(int i = 0; i < 3; i++) { Z[i] = 1 / s[i][2]; X[i] = W / 2 + F * s[i][0] * Z[i]; Y[i] = H / 2 - F * s[i][1] * Z[i]; }
                float ar = (X[1]-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(Y[1]-Y[0]); if(fabsf(ar) < 1e-6f) continue;
                if(t[k].tex < 0 && ar < 0) continue;     /* seen from behind: the console leaves it out, so it hides nothing */
                int x0 = fmaxf(0, floorf(fminf(X[0], fminf(X[1], X[2])))), x1 = fminf(W - 1, ceilf(fmaxf(X[0], fmaxf(X[1], X[2])))), y0 = fmaxf(0, floorf(fminf(Y[0], fminf(Y[1], Y[2])))), y1 = fminf(H - 1, ceilf(fmaxf(Y[0], fmaxf(Y[1], Y[2]))));
                for(int y = y0; y <= y1; y++) for(int x = x0; x <= x1; x++) {
                    float px = x + .5f, py = y + .5f, w1 = ((px-X[0])*(Y[2]-Y[0])-(X[2]-X[0])*(py-Y[0])) / ar, w2 = ((X[1]-X[0])*(py-Y[0])-(px-X[0])*(Y[1]-Y[0])) / ar, w0 = 1 - w1 - w2;
                    if(w0 < 0 || w1 < 0 || w2 < 0) continue;
                    float z = w0 * Z[0] + w1 * Z[1] + w2 * Z[2]; int o = y * W + x; if(z <= zb[o]) continue;
                    if(t[k].card >= 0) { float U = (w0*a[3]*Z[0]+w1*b[3]*Z[1]+w2*g[3]*Z[2])/z, V = (w0*a[4]*Z[0]+w1*b[4]*Z[1]+w2*g[4]*Z[2])/z; int iu = U * ts, iv = V * ts; iu = iu < 0 ? 0 : iu >= ts ? ts - 1 : iu; iv = iv < 0 ? 0 : iv >= ts ? ts - 1 : iv; if(!alpha[iv * ts + iu]) continue; }
                    zb[o] = z; id[o] = t[k].card;
                }
            }
        }
        if(draw && !pass) memcpy(old, id, W * H * 4);
        }
        memset(cnt, 0, ncard * 4);
        if(draw) { for(int i = 0; i < W * H; i++) if(old[i] >= 0) { hole[v * 3]++; if(id[i] < 0) { hole[v * 3 + 1]++; cnt[old[i]]++; } else if(id[i] != old[i]) hole[v * 3 + 2]++; } }
        else for(int i = 0; i < W * H; i++) if(id[i] >= 0) cnt[id[i]]++;
        for(int i = 0; i < ncard; i++) if(cnt[i] > most[i * nz + zone[v]]) most[i * nz + zone[v]] = cnt[i];
    }
    free(cnt); free(id); free(zb); free(old);
}
