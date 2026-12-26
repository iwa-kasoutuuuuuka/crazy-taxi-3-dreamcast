#include <dc/maple.h>
#define VMUFS_OVERWRITE 1
int vmufs_read(maple_device_t *, const char *, void **, int *); int vmufs_write(maple_device_t *, const char *, void *, int, int); int vmufs_free_blocks(maple_device_t *);
/* layout of the card, for replay_card.c */
typedef struct { uint8_t cent, year, month, day, hour, min, sec, dow; } vmu_timestamp_t;
typedef struct { uint8_t magic[16], use_custom, custom_color[4], pad1[27]; vmu_timestamp_t timestamp; uint8_t pad2[8], unk1[6]; uint16_t fat_loc, fat_size, dir_loc, dir_size, icon_shape, blk_cnt; uint8_t unk2[430]; } vmu_root_t;
typedef struct { uint8_t filetype, copyprotect; uint16_t firstblk; char filename[12]; vmu_timestamp_t timestamp; uint16_t filesize, hdroff; uint8_t dirty, pad1[3]; } vmu_dir_t;
void vmufs_dir_fill_time(vmu_dir_t *); int vmufs_mutex_lock(void); int vmufs_mutex_unlock(void);
int vmufs_root_read(maple_device_t *, vmu_root_t *); int vmufs_dir_blocks(vmu_root_t *); int vmufs_dir_read(maple_device_t *, vmu_root_t *, vmu_dir_t *); int vmufs_dir_write(maple_device_t *, vmu_root_t *, vmu_dir_t *); int vmufs_fat_read(maple_device_t *, vmu_root_t *, uint16_t *); int vmufs_dir_find(vmu_root_t *, vmu_dir_t *, const char *); int vmufs_file_read(maple_device_t *, uint16_t *, vmu_dir_t *, void *);
