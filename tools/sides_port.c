/* The port's side of tools/sides_check.py: its own functions, called with a car taken from the original. Built by that tool into a DLL */
#include <stdint.h>
#include <string.h>
#include "drive.c"
#include "carsound.h"
#include <stdio.h>
#include <stdlib.h>
/* what the sound asks for */
static int lastPan, handle;
int aud_effects = 255, aud_voices = 255;
int aud_play(aud_bank *b, uint32_t id, int vol, int pan, int pitch, int flags) { lastPan = pan; return ++handle; }
void aud_stop(int h) {} int aud_playing(int h) { return 1; } void aud_volume(int h, int v) {} void aud_pan(int h, int p) { lastPan = p; } void aud_pitch(int h, int p) {} void aud_rate(int h, uint32_t q) {}
int aud_vox_load(aud_bank *b, uint32_t id) { return 0; } int aud_vox_there(const aud_bank *b, uint32_t id) { return 1; } int aud_vox_kept(const aud_bank *b, uint32_t id) { return 0; }
#include "voice.c"
static float F[64]; static int nF;
static void tell(const float *v, int n) { for (int i = 0; i < n; i++) printf("%.9g ", v[i]); printf("\n"); fflush(stdout); }
int s_sky(const char *file); void s_place(int i, int now, float o[14]);
void s_goal(const float *d, float roll, float o[9]);
void s_drift(int heading, int yaw, float o[4]);
/* one command per line: a word, then numbers */
int main(void) {
    static char line[8192]; float o[16];
    while (fgets(line, sizeof line, stdin)) {
        char w[16], *s = line; int n; if (sscanf(s, "%15s%n", w, &n) < 1) continue; s += n;
        if (!strcmp(w, "set")) {                                    /* car number, spin front, rear, the 0x450 bytes of the car in hex */
            int id = (int)strtol(s, &s, 10); float a = strtof(s, &s), b = strtof(s, &s); Car k; carInit(&k, &T, id); while (*s == ' ') s++;
            for (unsigned i = 0; i < sizeof C; i++) { unsigned v; sscanf(s + 2 * i, "%2x", &v); ((uint8_t *)&C)[i] = (uint8_t)v; }
            spin[0] = a; spin[1] = b; o[0] = (float)sizeof C; tell(o, 1); continue;
        }
        if (!strcmp(w, "sky")) { s[strcspn(s, "\n")] = 0; o[0] = (float)s_sky(s + 1); tell(o, 1); continue; }              /* a .sky file */
        for (nF = 0; nF < 64; nF++) { char *e; F[nF] = strtof(s, &e); if (e == s) break; s = e; }
        if (!strcmp(w, "seat")) { static Voice v; VoItem q; memset(&v, 0, sizeof v); item(&q, PG_EV_PASS, (int)F[0], 0x1000001, NULL); start(&v, (aud_bank *)&v, &q, VO_WHO_PASS); o[0] = (float)lastPan; tell(o, 1); }
        else if (!strcmp(w, "3d")) { int vol, pan; float r[3][3]; memcpy(r, F + 6, 36); carsound_3d(F, F + 3, r, &vol, &pan); o[0] = (float)vol; o[1] = (float)pan; tell(o, 2); }     /* place, car, its matrix */
        else if (!strcmp(w, "wheel")) { wheelAt((int)F[0], o, (float(*)[3])(o + 3)); tell(o, 12); }
        else if (!strcmp(w, "pose")) { drive_pose(o, (float(*)[3])(o + 3)); tell(o, 12); }
        else if (!strcmp(w, "drift")) { s_drift((int)F[0], (int)F[1], o); tell(o, 4); }                      /* heading, yaw */
        else if (!strcmp(w, "goal")) { s_goal(F, F[3], o); tell(o, 9); }                                          /* direction, roll */
        else if (!strcmp(w, "place")) { s_place((int)F[0], (int)F[1], o); tell(o, 14); }                               /* number in the file, time */
        else { printf("?\n"); fflush(stdout); }
    }
    return 0;
}
