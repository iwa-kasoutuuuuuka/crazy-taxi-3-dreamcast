#include <dc/maple.h>
typedef struct { char desc_short[20], desc_long[36], app_id[20]; int icon_cnt, icon_anim_speed, eyecatch_type, data_len; uint16_t icon_pal[16]; uint8_t *icon_data, *eyecatch_data; const uint8_t *data; } vmu_pkg_t;
#define VMUPKG_EC_NONE 0
typedef struct { char desc_short[16], desc_long[32], app_id[16]; uint16_t icon_cnt, icon_anim_speed, eyecatch_type, crc; uint32_t data_len, reserved[5]; uint16_t icon_pal[16]; } vmu_hdr_t;
int vmu_pkg_build(vmu_pkg_t *s, uint8_t **d, int *n);
