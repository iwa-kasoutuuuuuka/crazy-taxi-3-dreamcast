#ifndef FM
#define FM
#include <stdint.h>
#define MAPLE_FUNC_MEMCARD 2
typedef struct { struct { uint32_t functions; } info; } maple_device_t;
maple_device_t *maple_enum_dev(int p, int u);
#endif
