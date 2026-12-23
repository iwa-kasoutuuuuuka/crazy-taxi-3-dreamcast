#include <string.h>
#include <math.h>
#include "carsound.h"
/* Car sounds: decoded in docs/AUDIO.md. Addresses are those of default.xbe. */

typedef struct { uint8_t hi, base; int16_t slope; } vpt;
typedef struct { uint8_t hi; uint16_t base; int16_t slope; } ppt;
typedef struct { uint8_t wave, lo, hi; vpt v[3]; ppt p[2]; } layer;
typedef struct { uint8_t first, n, vol; } prog;
/* GEN BEGIN: python tools/dc/convert_audio.py mix */
static const uint8_t VT[128] = {
    0, 15, 29, 44, 59, 74, 88, 103, 107, 111, 115, 120, 124, 130, 133, 136, 139, 142, 145, 149, 151, 153, 155, 157, 159, 161, 163, 166, 168, 170, 172, 174,
    176, 178, 179, 180, 181, 182, 183, 184, 185, 186, 188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 206, 207, 208, 209, 210,
    211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 223, 224, 224, 225, 226, 226, 227, 227, 228, 229, 229, 230, 231, 231, 232, 232, 233, 234, 234, 235, 236,
    236, 237, 237, 238, 239, 239, 240, 241, 241, 242, 242, 243, 244, 244, 245, 246, 246, 247, 247, 248, 249, 249, 250, 251, 251, 252, 252, 253, 254, 254, 254, 254 };
static const layer LAYER[111] = {
    {0,0,74,{{31,127,-112},{74,113,-688}},{{74,2449,1328}}}, {1,0,74,{{37,98,-128},{74,79,-561}},{{74,2562,938}}},
    {2,16,127,{{59,0,517},{127,89,-34}},{{127,2513,664}}}, {3,12,127,{{65,0,512},{127,108,-37}},{{127,2513,570}}},
    {2,0,64,{{18,80,-40},{64,77,-438}},{{64,2801,640}}}, {3,0,64,{{18,99,-26},{64,97,-551}},{{64,2769,512}}},
    {4,0,127,{{48,0,433},{127,83,45}},{{127,2289,710}}}, {5,0,127,{{58,0,420},{127,97,41}},{{127,2385,1024}}},
    {0,0,74,{{31,90,-80},{74,80,-487}},{{74,2602,356}}}, {1,0,74,{{33,114,-82},{74,103,-659}},{{74,2449,886}}},
    {2,0,127,{{69,0,336},{127,92,-62}},{{127,2001,710}}}, {5,12,127,{{65,0,464},{127,98,-54}},{{127,2513,427}}},
    {2,0,63,{{18,78,-53},{63,74,-430}},{{63,2353,650}}}, {5,0,63,{{18,85,-53},{63,81,-471}},{{63,2705,390}}},
    {3,0,127,{{30,0,412},{78,50,160},{127,80,74}},{{127,2545,645}}}, {4,0,127,{{46,0,370},{82,68,92},{127,81,29}},{{127,3057,651}}},
    {0,0,92,{{61,88,-119},{92,59,-503}},{{92,2538,465}}}, {1,0,92,{{61,127,-123},{92,97,-827}},{{92,2513,534}}},
    {2,0,127,{{71,0,433},{127,122,-55}},{{127,2385,645}}}, {3,0,127,{{77,60,98},{127,90,-47}},{{127,2321,581}}},
    {4,0,127,{{69,0,241},{127,66,-94}},{{127,2321,581}}}, {2,0,67,{{24,110,-51},{67,105,-640}},{{67,2705,611}}},
    {3,0,71,{{26,81,-47},{71,76,-442}},{{71,2609,577}}}, {4,0,73,{{12,45,-78},{73,41,-174}},{{73,2609,561}}},
    {5,0,127,{{46,0,375},{88,69,146},{127,93,40}},{{127,2161,1097}}}, {6,0,127,{{30,0,363},{78,44,181},{127,78,58}},{{127,2225,1209}}},
    {4,0,100,{{49,127,-71},{100,113,-578}},{{100,2417,737}}}, {5,0,100,{{51,99,-73},{100,84,-448}},{{100,2466,694}}},
    {0,0,127,{{59,20,294},{127,89,-34}},{{127,2513,581}}}, {1,12,127,{{65,0,512},{127,108,-37}},{{127,2513,570}}},
    {0,0,64,{{18,80,-40},{64,77,-438}},{{64,2801,640}}}, {1,0,64,{{18,99,-26},{64,97,-551}},{{64,2769,512}}},
    {2,0,127,{{48,0,433},{127,83,45}},{{127,2289,710}}}, {3,0,127,{{58,0,420},{127,97,41}},{{127,2385,1024}}},
    {0,0,74,{{45,109,-94},{74,92,-841}},{{33,2545,1205},{74,2705,410}}}, {1,0,74,{{47,121,-106},{74,101,-994}},{{74,2609,664}}},
    {2,16,127,{{59,0,570},{127,98,-49}},{{127,2513,590}}}, {3,12,127,{{65,0,464},{127,98,-54}},{{127,2513,499}}},
    {2,0,64,{{18,85,-40},{64,82,-466}},{{64,2769,640}}}, {3,0,64,{{18,85,-53},{64,81,-460}},{{64,2737,512}}},
    {4,0,127,{{40,0,468},{82,75,79},{127,88,11}},{{127,2897,909}}}, {5,0,127,{{58,0,451},{127,104,30}},{{127,2449,1068}}},
    {0,0,74,{{45,112,-89},{74,96,-877}},{{74,2545,554}}}, {1,0,74,{{43,92,-93},{74,76,-648}},{{74,2545,775}}},
    {2,16,127,{{59,0,570},{127,98,-49}},{{127,2513,590}}}, {3,12,127,{{65,0,464},{127,98,-54}},{{127,2513,499}}},
    {2,0,64,{{18,85,-40},{64,82,-466}},{{64,2769,640}}}, {3,0,64,{{18,85,-53},{64,81,-460}},{{64,2737,512}}},
    {4,0,127,{{40,0,468},{82,75,79},{127,88,11}},{{127,2897,909}}}, {5,0,127,{{58,0,451},{127,104,30}},{{127,2449,1068}}},
    {0,0,106,{{55,100,-91},{106,80,-409}},{{106,2513,464}}}, {1,0,106,{{55,122,-86},{106,103,-527}},{{106,2449,618}}},
    {2,0,127,{{69,0,336},{127,92,-62}},{{127,2001,710}}}, {5,12,127,{{65,0,464},{127,98,-54}},{{127,2513,427}}},
    {2,0,63,{{18,78,-53},{63,74,-430}},{{63,2353,650}}}, {5,0,63,{{18,85,-53},{63,81,-471}},{{63,2705,390}}},
    {3,0,127,{{30,0,412},{78,50,160},{127,80,74}},{{127,2545,645}}}, {4,0,127,{{46,0,370},{82,68,92},{127,81,29}},{{127,3057,651}}},
    {0,0,74,{{39,78,-108},{74,61,-459}},{{74,2513,664}}}, {1,0,74,{{35,127,-184},{74,101,-680}},{{74,2513,996}}},
    {2,0,127,{{71,0,433},{127,122,-55}},{{127,2385,645}}}, {3,0,127,{{77,0,295},{127,90,-47}},{{127,2321,581}}},
    {4,0,127,{{69,0,241},{127,66,-94}},{{127,2321,581}}}, {2,0,67,{{24,110,-51},{67,105,-640}},{{67,2705,611}}},
    {3,0,71,{{26,81,-47},{71,76,-442}},{{71,2609,577}}}, {4,0,73,{{12,45,-78},{73,41,-174}},{{73,2609,561}}},
    {5,0,127,{{46,0,375},{88,69,146},{127,93,40}},{{127,2161,1097}}}, {6,0,127,{{30,0,363},{78,44,181},{127,78,58}},{{127,2225,1209}}},
    {0,0,74,{{31,95,-64},{74,87,-530}},{{33,2545,1205},{74,2705,1024}}}, {1,0,74,{{39,80,-140},{74,58,-436}},{{33,2609,1446},{74,2801,819}}},
    {2,16,127,{{59,0,570},{127,98,-49}},{{127,2513,590}}}, {3,12,127,{{65,0,464},{127,98,-54}},{{127,2513,499}}},
    {2,0,64,{{18,85,-40},{64,82,-466}},{{64,2769,640}}}, {3,0,64,{{18,85,-53},{64,81,-460}},{{64,2737,512}}},
    {4,0,127,{{40,0,468},{82,75,79},{127,88,11}},{{127,2897,909}}}, {5,0,127,{{58,0,451},{127,104,30}},{{127,2449,1068}}},
    {0,0,74,{{33,76,-52},{74,69,-441}},{{74,2321,775}}}, {1,0,74,{{39,106,-76},{74,94,-707}},{{74,2321,664}}},
    {2,0,127,{{59,50,166},{127,89,-34}},{{127,2513,581}}}, {3,12,127,{{65,0,512},{127,108,-37}},{{127,2513,570}}},
    {2,0,64,{{18,80,-40},{64,77,-438}},{{64,2801,640}}}, {3,0,64,{{18,99,-26},{64,97,-551}},{{64,2769,512}}},
    {4,0,127,{{48,0,433},{127,83,45}},{{127,2289,710}}}, {5,0,127,{{58,0,420},{127,97,41}},{{127,2385,1024}}},
    {0,0,106,{{55,115,-68},{106,100,-512}},{{106,2513,464}}}, {1,0,106,{{55,122,-82},{106,104,-532}},{{106,2449,618}}},
    {2,0,127,{{69,0,336},{127,92,-62}},{{127,2001,710}}}, {5,12,127,{{65,0,464},{127,98,-54}},{{127,2513,427}}},
    {2,0,63,{{18,78,-53},{63,74,-430}},{{63,2353,650}}}, {5,0,63,{{18,85,-53},{63,81,-471}},{{63,2705,390}}},
    {3,0,127,{{30,0,412},{78,50,160},{127,80,74}},{{127,2545,645}}}, {4,0,127,{{46,0,370},{82,68,92},{127,81,29}},{{127,3057,651}}},
    {0,0,95,{{55,110,-91},{95,90,-590}},{{95,2538,450}}}, {1,0,95,{{55,127,-86},{95,108,-708}},{{95,2385,862}}},
    {2,0,127,{{71,0,433},{127,122,-55}},{{127,2385,645}}}, {3,0,127,{{77,0,295},{127,90,-47}},{{127,2321,581}}},
    {4,0,127,{{69,0,241},{127,66,-94}},{{127,2321,581}}}, {2,0,67,{{24,110,-51},{67,105,-640}},{{67,2705,611}}},
    {3,0,71,{{26,81,-47},{71,76,-442}},{{71,2609,577}}}, {4,0,73,{{12,45,-78},{73,41,-174}},{{73,2609,561}}},
    {5,0,127,{{46,0,375},{88,69,146},{127,93,40}},{{127,2161,1097}}}, {6,0,127,{{30,0,363},{78,44,181},{127,78,58}},{{127,2225,1209}}},
    {0,0,127,{{127,127,0}},{{73,2556,443},{127,2684,2628}}}, {1,0,127,{{127,85,84}},{{127,2641,968}}},
    {0,0,127,{{127,100,54}},{{62,2545,410},{127,2646,836}}}, {1,0,127,{{127,90,60}},{{62,2449,419},{127,2552,968}}},
    {2,0,127,{{127,127,0}},{{127,2520,566}}}, {0,0,127,{{127,110,34}},{{127,2545,452}}},
    {1,0,127,{{127,127,0}},{{127,2545,323}}}, {2,0,127,{{127,127,0}},{{127,2577,258}}},
    {3,0,127,{{127,127,0}},{{127,2513,839}}} };
static const prog PROG[15][2] = {
    {{0,4,100},{4,4,100}}, {{8,4,100},{12,4,100}}, {{16,5,100},{21,5,100}}, {{26,4,100},{30,4,100}},
    {{34,4,100},{38,4,100}}, {{42,4,100},{46,4,100}}, {{50,4,100},{54,4,100}}, {{58,5,100},{63,5,100}},
    {{68,4,100},{72,4,100}}, {{76,4,100},{80,4,100}}, {{84,4,100},{88,4,100}}, {{92,5,100},{97,5,100}},
    {{102,1,127},{103,1,127}}, {{104,2,120},{106,1,127}}, {{107,4,127}} };
/* GEN END */
#define CARS 15
#define ML 10                   /* layers of both programs together */
#define FADE 8                  /* release of a layer, about 128 ms */
#define QUIET (-10000)

static const char *const NAME[CARS] = { "eng_angel.snd", "eng_bixbite.snd", "eng_venus.snd", "eng_zax.snd", "eng_slash.snd", "eng_iceman.snd", "eng_cinnamon.snd",
    "eng_hotd.snd", "eng_axel.snd", "eng_bdjoe.snd", "eng_gena.snd", "eng_gus.snd", "eng_bicycle.snd", "eng_babycar.snd", "eng_horse.snd" };

typedef struct { int h, wave, vol, left, layer; } voice;        /* layer < 0: fading out */
static struct {
    aud_bank *drive, *eng; int car, frame, first, stepped;
    voice e[ML + 5];
    int gear, hop, dash, brake;                                 /* previous values; brake: 1 = the pedal sound was played */
    int bump, bumpon; float bumpc;                              /* attribute 0x17 */
    int skid, sea, road, roadid, roadf, drift, driftt, wet, wetn, weton, hit, tap;
    uint32_t rnd;
} S;

static float fin(float v) {     /* also right with -ffast-math */
    union { float f; uint32_t u; } a; a.f = v;
    if((a.u >> 23 & 255) == 255) return 0;
    return v > 1e6f ? 1e6f : v < -1e6f ? -1e6f : v;
}
static float ab(float v) { return v < 0 ? -v : v; }

/* ---- engine */
int carsound_value(int car, const carsound_in *in, int frame) {
    static const int8_t wob[64] = { 0,0,0,1,1,1,2,2,2,3,3,3,3,3,3,3,4,3,3,3,3,3,3,3,2,2,2,1,1,1,0,0,0,0,0,-1,-1,-1,-2,-2,-2,-3,-3,-3,-3,-3,-3,-3,-4,-3,-3,-3,-3,-3,-3,-3,-2,-2,-2,-1,-1,-1,0,0 };
    float a = ab(fin(in->rpm));
    int v;
    if(in->paused || (car >= 12 && (in->state == 0 || in->state == 3 || ab(fin(in->speed)) < 0.05f))) return 0;
    v = a < 4000.f ? (int)((double)a * 0.008f) : 32 - (int)((double)(a - 4000.f) * -0.038f);    /* double: 125 rpm steps fall on whole numbers */
    if(v < 5) v = 5;
    if(in->dash == 2) v = v * 120 / 100;
    else if(v > 127) v += (127 - v) * 4 / 10;
    if(v > 250) v = 250;
    v += wob[frame & 63];
    return v > 254 ? 254 : v;
}

int carsound_track = 127;
int carsound_layer(int car, int pr, int li, int x, int *wave, int *cb, int *pitch) {
    const prog *p; const layer *l; const vpt *v; const ppt *q;
    int s, a, t;
    if(car < 0 || car >= CARS || pr < 0 || pr > 1) return -1;
    p = &PROG[car][pr];
    if(li < 0 || li >= p->n) return -1;
    l = &LAYER[p->first + li]; *wave = l->wave; *cb = QUIET; *pitch = 0;
    if(x <= 0 || x < l->lo || x > l->hi) return 0;
    for(v = l->v, s = l->lo; x > v->hi; v++) s = v->hi + 1;     /* 0xAF7B0: volume */
    a = (((x - s) * v->slope) >> 8) + v->base;
    t = (carsound_track * 2 * VT[a & 127]) >> 8; if(t) t++;     /* track volume, message 0xA5100000: a step of it is 0.4 dB, so half is not -6 but about -15 dB */
    t = (p->vol * 2 * t) >> 8; if(t) t++;
    t = (t ^ 255) & 255; if(t != 255) t >>= 1;
    *cb = -((t >> 7) * 4800 + (t >> 6 & 1) * 2400 + (t >> 5 & 1) * 1200 + (t >> 4 & 1) * 600 + (t >> 3 & 1) * 300 + (t >> 2 & 1) * 150 + (t >> 1 & 1) * 80 + (t & 1) * 40);
    for(q = l->p, s = l->lo; x > q->hi; q++) s = q->hi + 1;     /* 0xAF6D0: pitch, 0xC00 = as recorded, 32 per semitone */
    *pitch = (int)(((float)((x - s) * q->slope) / 256.f + (float)(q->base - 0xC00)) * (3.125f * 4096.f * 0.00083333f));
    return 1;
}

static void engine(int v, int steps) {
    int x[2] = { 0, 0 }, k, i, j, pr, want[ML], wave[ML], vol[ML], pit[ML];
    if(!S.eng) return;
    if(S.car < 12) { if(v <= 127) x[0] = v; else x[1] = v - 127; }      /* 0x1BE7AC: two programs one after the other */
    else { x[0] = (v + 1) >> 1; if(S.car < 14) x[1] = x[0]; }           /* both together; the horse has one */
    for(k = pr = 0; pr < 2; pr++) for(i = 0; i < 5; i++, k++) {
        int cb;
        want[k] = carsound_layer(S.car, pr, i, x[pr], &wave[k], &cb, &pit[k]) == 1;
        vol[k] = want[k] ? (int)(powf(10.f, (float)cb / 2000.f) * CARSOUND_2D + .5f) : 0;
    }
    for(j = 0; j < ML + 5; j++) {
        voice *e = &S.e[j];
        if(!e->h) continue;
        if(!aud_playing(e->h)) { e->h = 0; continue; }          /* a wave without a loop has ended: it starts again below, as in the original */
        if(e->layer >= 0 && !want[e->layer]) { e->layer = -1; e->left = FADE; }
    }
    for(k = 0; k < ML; k++) if(want[k]) {
        voice *e = NULL, *f = NULL, *same = NULL;
        for(j = 0; j < ML + 5; j++) {
            voice *q = &S.e[j];
            if(!q->h) { if(!f) f = q; } else if(q->layer == k) e = q; else if(q->layer < 0 && q->wave == wave[k]) same = q;
        }
        if(!e && same) { e = same; e->layer = k; }              /* same wave in the other program: go on instead of a second voice */
        if(!e && f) {
            float r = exp2f((float)pit[k] / 4096.f);
            int h = aud_play(S.eng, (uint32_t)wave[k], vol[k], 128, (int)(r * 256.f + .5f), AUD_OWN);
            if(h) { e = f; e->h = h; e->wave = wave[k]; e->layer = k; }
        }
        if(e) { aud_volume(e->h, vol[k]); aud_rate(e->h, (uint32_t)(exp2f((float)pit[k] / 4096.f) * 65536.f)); e->vol = vol[k]; }
    }
    for(j = 0; j < ML + 5; j++) {
        voice *e = &S.e[j];
        if(!e->h || e->layer >= 0) continue;
        if((e->left -= steps) <= 0) { aud_stop(e->h); e->h = 0; } else aud_volume(e->h, e->vol * e->left / FADE);
    }
}

/* ---- the rest */
static int play(uint32_t id, int flags) { int g = id >> 16; return S.drive ? aud_play(S.drive, id, g == 2 || g >= 9 ? 255 : CARSOUND_2D, 128, 256, flags) : 0; }
static void loop(int *h, uint32_t id, int on) {
    if(!on) { if(*h) aud_stop(*h); *h = 0; }
    else if(!*h || !aud_playing(*h)) *h = play(id, 0);
}
static int rnd4(void) { S.rnd = S.rnd * 1103515245u + 12345u; return S.rnd >> 16 & 3; }
static int count(const carsound_in *in, uint32_t set) { int i, n = 0; for(i = 0; i < 4; i++) if(in->attr[i] >= 0 && in->attr[i] < 32 && set >> in->attr[i] & 1) n++; return n; }
#define A(n) (1u << (n))

static void surface(const carsound_in *in, float sp, int st) {
    int i, id = 0, soft = count(in, A(3) | A(8) | A(9));
    float br = fin(in->brake);
    if(count(in, A(23))) {                                      /* 0x1C5xx: strips of bumps, two sounds in turn */
        if(!S.bumpon || S.bumpc < 0) { play(0xA001E + S.bump, 0); S.bump ^= 1; S.bumpon = 1; S.bumpc = 60; }
        if(sp > .2f) S.bumpc -= (sp < 2.f ? sp : 2.f) * (float)st;
    } else S.bumpon = 0;
    loop(&S.sea, 0x10007, in->water);
    if(br > .1f) {
        if(!S.brake) { if(soft) { if(sp > 1) play(8, 0); } else if(sp > 5) play(7, 0); else if(sp > 1) play(9, 0); }
        S.brake = 1;
    } else S.brake = 0;
    loop(&S.skid, 0x10001, !soft && (fin(in->slipF) > .45f || fin(in->slipR) > .4f));

    if(sp > 1) {                                                /* 0x1CB60: one road loop, the last wheel decides */
        for(i = 0; i < 4; i++) { int a = in->attr[i]; if(a == 3) id = 0x10002; else if(a == 11) id = 0x10003; else if(a == 9) id = 0x10004; else if(a == 26) id = 0x10006; }
        if(in->roof) id = 0x10005;
    }
    if(id) {
        if(id != S.roadid) loop(&S.road, 0, 0);
        loop(&S.road, id, 1); S.roadid = id; S.roadf = 12;
    } else if(S.road && (S.roadf -= st) <= 0) loop(&S.road, 0, 0);
    if(S.road) { float f = sp > 5 ? 1.f : sp * .2f; aud_volume(S.road, (int)(255.f * (float)S.roadf / 12.f * f) * CARSOUND_2D / 255); }

    if(in->dash != 2 || S.dash == 2) {                          /* 0x48C40: the car slides at an angle to where it points */
        int d = (int)(((uint32_t)in->yaw - (uint32_t)in->heading) & 0xFFFF), r = in->roll & 0xFFFF;
        if(sp * sp > 2.f && (r < 0x800 || r > 0xF800) && d > 0x1000 && d < 0xF000) { loop(&S.drift, 0x10000, 1); aud_volume(S.drift, aud_effects > 127 ? CARSOUND_2D * 255 / aud_effects : 2 * CARSOUND_2D); S.driftt = 25; }      /* 0x48D76: twice the setting, at most full; it falls back to the setting itself while it fades (0x48E25) */
        else if(S.drift) { if((S.driftt -= st) <= 0) loop(&S.drift, 0, 0); else if(S.driftt < 12) aud_volume(S.drift, CARSOUND_2D * S.driftt / 12); }
    }
}
static void water(const carsound_in *in) {                      /* 0x47BF4: attributes 5 and 7 */
    int n = count(in, A(5) | A(7)); float v = fin(in->vel);
    if(n && !S.wetn) { play(0xA0000, 0); S.weton = 1; }
    else if(!n && S.wetn) { play(0xA0001, 0); S.weton = 0; }
    else if(n && S.weton && v < .16f) { play(0xA0002, 0); S.weton = 0; }
    else if(n && !S.weton && v > .16f) S.weton = 1;
    loop(&S.wet, 0x90001, S.weton); S.wetn = n;
}
static void hits(const carsound_in *in, float sp, int st) {     /* 0x207C0 chooses, 0x47CF7 plays; bits 30, 31 as in 0x28CD7 */
    int big = 0, small = 0;
    if(sp > .1f) { if(in->hit & (0x854 | 0x3403)) big = 1; else if(in->hit & 0x8003A8) small = 1; }
    if(in->hit & 0xC0000000u) big = 1;
    if(S.hit > 0) { if(!big) S.hit -= st; }
    else if(big) { play(0x20006 + rnd4(), 0); S.hit = 6; }
    if(S.tap > 0) { if(!small) S.tap -= st; }
    else if(small && S.hit <= 0) { play(0x2000C + rnd4(), 0); S.tap = 6; }
}

static void silence(void) {
    int i;
    for(i = 0; i < ML + 5; i++) if(S.e[i].h) { aud_stop(S.e[i].h); S.e[i].h = 0; }
    loop(&S.skid, 0, 0); loop(&S.sea, 0, 0); loop(&S.road, 0, 0); loop(&S.drift, 0, 0); loop(&S.wet, 0, 0);
}
const char *carsound_bank(int car) { return car >= 0 && car < CARS ? NAME[car] : NULL; }
void carsound_init(aud_bank *drive, aud_bank *engine_bank, int car) {
    silence(); memset(&S, 0, sizeof S);
    S.drive = drive; S.eng = car >= 0 && car < CARS ? engine_bank : NULL; S.car = car; S.first = 1; S.rnd = 1;
}
void carsound_stop(void) { silence(); S.drive = S.eng = NULL; }

static void events(const carsound_in *in, float sp, int st) {
    if(S.first) { S.gear = in->gear; S.hop = in->hop; S.dash = in->dash; S.brake = 1; S.first = 0; }
    if(!in->gear != !S.gear) play(in->gear ? 3 : 2, 0);         /* 0x1CF90: into and out of reverse only */
    if(in->hop != S.hop) {                                      /* 0x1EAE0 */
        if(in->hop == 2) play(4, AUD_STEAL);
        else if(in->hop == 4) play(0, AUD_STEAL);
        else if(S.hop == 4) play(1, AUD_STEAL);
    }
    if(in->dash == 2 && S.dash != 2) play(0xB, AUD_STEAL);      /* 0x44145: the first step of a Crazy Dash */
    if(in->dash == 4 && S.dash != 4) play(7, 0);
    surface(in, sp, st); water(in); hits(in, sp, st);
    S.gear = in->gear; S.hop = in->hop; S.dash = in->dash;
}
void carsound_step(const carsound_in *in) {
    if(!in || in->paused) return;
    S.stepped = 1; S.rnd++;
    events(in, ab(fin(in->speed)), 1);
}
void carsound_frame(const carsound_in *in) {
    int st, done = S.stepped;
    if(!in || in->steps <= 0) return;
    S.stepped = 0;
    if(in->paused) { silence(); return; }
    st = in->steps > 30 ? 30 : in->steps; S.frame += st; if(!done) S.rnd += (uint32_t)st;
    engine(carsound_value(S.car, in, S.frame), st);
    if(!done) events(in, ab(fin(in->speed)), st);
}
void carsound_3d(const float pos[3], const float car[3], float rot[3][3], int *vol, int *pan) {
    float d[3], l[3], r; int i;
    for(i = 0; i < 3; i++) d[i] = fin(pos[i]) - fin(car[i]);
    for(i = 0; i < 3; i++) l[i] = d[0] * rot[i][0] + d[1] * rot[i][1] + d[2] * rot[i][2];
    l[2] *= .1f;                                                /* 0x16AF3: for stereo the original shortens the distance along the car to a tenth */
    r = fin(sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]));
    *vol = 255; *pan = 128;
    if(r > 1.f) *vol = (int)(255.f / (1.f + .01f * (r - 1.f)) + .5f);           /* rolloff 0.1 (sound) * 0.1 (listener), from 1 unit */
    i = (int)(40.f * fin(l[0]) / (r > 1.f ? r : 1.f));                          /* far ear at most 15 dB lower: estimated */
    *pan = i > 40 ? 88 : i < -40 ? 168 : 128 - i;
}
