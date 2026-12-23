/* drive_rail.h - part of drive.c: trams, trains, boats and the river of LV (docs/RAIL.md) */
#include "rail_ref.h"
#include "boat_ref.h"
#include "river_ref.h"
#define RAIL_CLASH (RAIL_LIVE * RAIL_CARS)
static Boats boats; static int haveBoats;
static RptAt railAt[RPT_CH]; static int railOn;            /* this replay says where the trains are */
static Rail rail; static int railLayer; static int32_t railPass[RAIL_CLASH], railSerial[RAIL_CLASH];
void drive_rail(const void *lines, size_t len) {
    memset(railPass, 0, sizeof railPass); railLayer = 0; river = 0; railOn = 0;
    haveRail = lines && (haveTraf == 1 || haveTraf == 4) && railInit(&rail, lines, len, &traf, trafGround, &W); if (haveRail) river = rail.city == 1;
    haveBoats = lines != NULL; if (haveBoats) boatInit(&boats, ((const RailHead *)lines)->city);
}
void drive_rail_layer(int l) { railLayer = l; traf.under = l == 2; }
const void *drive_rails(void) { return haveRail ? &rail : NULL; }
const void *drive_boats(void) { return haveBoats ? &boats : NULL; }
static void boatWalls(void *u, float p[3], float r) { props.walls(u, (PrpVec *)(void *)p, r); }
void drive_blow(float p[3], float ahead[3]) { Mtx m = rotm(C.rot[0], C.rot[1], C.rot[2]); Vec3 v = rot(&m, V(0, 0, 1)); memcpy(p, &C.pos, 12); memcpy(ahead, &v, 12); }
int drive_rail_get(RptAt o[RPT_CH]) { if (!haveRail) return 0; railGet(&rail, o); return 1; }
void drive_replay_rail(RptPlay *p, float tick) {
    railOn = p && haveRail && p->len[0] == rail.line[0].n && p->len[1] == (rail.h->lines > 1 ? rail.line[1].n : 0); if (railOn) rptAt(p, tick, railAt);
}
static void riverMove(Car *c) {                             /* 0x23C09 */
    float p[3], d[2]; int a[4], i; if (!river || c->state == 0) return;
    for (i = 0; i < 4; i++) a[i] = c->w[i].attr;
    memcpy(p, &c->pos, 12); riverPush(p, a, d); c->pos.x += d[0]; c->pos.z += d[1];
}
/* SMALL APPLE: from the streets the tunnels cannot be seen, except in three places where the line is in the open (0x2E60E, 0x1C3F30) */
static int railHidden(void) {
    static const int16_t open[3][4][2] = {{{-545,-10130},{4680,-10130},{4680,-9150},{-545,-9150}}, {{-7444,2236},{-3982,2236},{-3982,8366},{-7444,8366}}, {{-3982,4778},{756,4778},{4350,8366},{-3982,8366}}};
    int i, k; if (rail.city != 2 || railLayer) return 0;
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 4; k++) { const int16_t *a = open[i][k], *b = open[i][(k + 1) & 3]; if (((float)b[0] - a[0])*(C.pos.z - a[1]) - ((float)b[1] - a[1])*(C.pos.x - a[0]) < 0) break; }
        if (k == 4) return 0;
    }
    return 1;
}
static int railList(HitObj **list) {
    int q, k, n = 0; float p[3]; memcpy(p, &C.pos, 12);
    if (haveBoats) { TfHit *h[BOAT_HITS]; boatStep(&boats, p); n = boatHits(&boats, p, h); for (k = 0; k < n; k++) list[k] = (HitObj *)h[k]; }
    if (!haveRail) return n;
    if (railOn) railPlay(&rail, railAt); else railSpawn(&rail, p, railHidden());
    for (q = 0; q < RAIL_LIVE; q++) if (rail.live[q].line >= 0) for (k = 0; k < rail.live[q].n; k++) list[n++] = (HitObj *)&rail.live[q].car[k].hit;
    return n;
}
static void railHits(int watch) {                       /* watch: a replay. If its file knows no trams, they run live: no hits */
    int q, k; if (haveBoats && boats.hits) boatMoved(&boats, trafGround, &W, havePeople && props.walls ? boatWalls : NULL, props.wallUser);
    if (!haveRail) return;
    for (q = 0; q < RAIL_LIVE; q++) if ((!watch || railOn) && rail.live[q].line >= 0) for (k = 0; k < rail.live[q].n; k++) { int s = q*RAIL_CARS + k; struckBy(&rail.live[q].car[k], &railPass[s], &railSerial[s]); }
    if (!railOn) railMove(&rail);
}
