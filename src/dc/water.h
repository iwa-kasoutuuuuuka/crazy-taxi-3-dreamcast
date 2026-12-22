/* water.h - deep water of the cities: where it is and how high it stands (default.xbe 2E7F0: 2DDE0 ac, 2DF80 lv, 2E4F0 sa, 2D880 Crazy X; docs/SMALL.md D) */
#ifndef WATER_H
#define WATER_H
/* 1 = the point (centre of the car) is below the surface, whose height goes to *y.  city 0 ac, 1 lv, 2 sa; stage 0..24 = Crazy X (3-A, 3-B, S-S too), else -1.
 * ground_y: ground under the car; ground_attr: its attribute, the last known one while there is none, -1 = none yet */
int water_at(int city, int stage, const float p[3], float ground_y, int ground_attr, float *y);
#endif
