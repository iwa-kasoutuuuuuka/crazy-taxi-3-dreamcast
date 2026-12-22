#include <dc/maple.h>
typedef struct { char desc_short[20], desc_long[36], app_id[20]; int icon_cnt, icon_anim_speed, eyecatch_type, data_len; uint16_t icon_pal[16]; uint8_t *icon_data, *eyecatch_data; const uint8_t *data; } vmu_pkg_t;
#define VMUPKG_EC_NONE 0
int vmu_pkg_build(vmu_pkg_t *s, uint8_t **d, int *n);
