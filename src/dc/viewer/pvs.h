/* pvs.h - what can be seen from each place of a city, worked out beforehand (tools/dc/convert_pvs.py): meshes that buildings hide are not drawn.  Description: docs/SPEED.md */
#ifndef PVS_H
#define PVS_H
#include <stdint.h>
#include <stddef.h>
int  pvs_set(void *file, size_t size, uint32_t objects);       /* checks and keeps the file (memory of malloc or for PVS_FREE, freed by pvs_free); 0 = not usable, everything is drawn */
void pvs_free(void);
int  pvs_at(const float eye[3]);                                /* once per picture, before the city is drawn; NULL or a place that was not worked out: -1, everything is drawn */
int  pvs_chunk(int object, void *chunk, int whole);             /* marks the hidden meshes of a chunk; 0 = all of it is hidden.  whole: nothing of it is hidden (chunks of another zone: the lists do not know them) */
int  pvs_shown(int object);                                      /* 0 = the list of pvs_at() hides all of it */
int  pvs_drawn(int object, const void *chunk, int mesh);        /* 1 = the pattern that the chunk carries shows this mesh */
#endif
