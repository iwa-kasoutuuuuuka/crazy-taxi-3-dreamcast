/* zones.h - the original game's lists of objects that can be seen from each part of a city.  File: tools/dc/convert_zones.py; description: docs/SPEED.md */
#ifndef ZONES_H
#define ZONES_H
#include <stdint.h>
#include <stddef.h>
int  zones_set(void *file, size_t size, uint32_t objects);     /* checks and keeps the file (memory of malloc, freed by zones_free); 0 = not usable, everything is drawn */
void zones_free(void);
int  zones_at(const float eye[3]);                              /* once per frame, before the city is drawn; returns the zone, -1 = none: everything is drawn */
extern const uint32_t *zone_bits;                               /* one bit per object, NULL = everything */
extern uint32_t *zone_asked;                                    /* objects that were in the picture in this frame */
extern const uint32_t *zone_own;                                /* the list of the zone itself, without what an earlier one has shown; only while zone_bits is there */
extern float zone_y, zone_dy;                                   /* AC also leaves out what lies too far above or below */
static inline int zone_kept(int object) { return zone_bits && !(zone_own[object >> 5] & 1u << (object & 31)); }     /* only there because an earlier zone has shown it */
static inline int zone_shows(int object, float y) {             /* object: number of the chunk, y: height of its centre */
    if(!zone_bits) return 1;
    y -= zone_y;
    uint32_t b = zone_bits[object >> 5] & 1u << (object & 31);
    zone_asked[object >> 5] |= b;
    return b && y < zone_dy && -y < zone_dy;
}
#endif
