/* drivin.h - part of viewer.c: CRAZY DRIVIN', the drive that is only recorded (docs/REPLAY2.md 9). The settings screen is in ui.c, the bar and the cassette in tape.c */
/* 0x1FB00: the five starting points of each city (0x12DD38, 0x12DDB0, 0x1BE868), the first is that of the ordinary game. */
typedef struct { float at[3]; uint16_t yaw; int16_t tilt[2]; } drivin_t;      /* tilt = pitch, roll */
static const drivin_t DRIVIN[3][5] = {
    { { { 705, 1504, 1837 }, 0x5220, { 0, 0 } }, { { 14550, -1162, 7916 }, 0x9e9a, { -143, 544 } }, { { 8106, -515, -7135 }, 0xd24e, { 1, 21 } }, { { -1963, -645, -7887 }, 0xbc3d, { 7, 10 } }, { { -15303, -677, -642 }, 0x0c47, { -90, -106 } } },
    { { { 257, 4.6f, -2136 }, 0x8bba, { 2, 23 } }, { { 1154, 152, -12487 }, 0x2bb5, { 4, -266 } }, { { 14889, 2, 455 }, 0x1b09, { 0, -58 } }, { { -2511, -917, 13992 }, 0xa118, { -138, -37 } }, { { -11433, -36, -7148 }, 0xefc2, { 49, 19 } } },
    { { { 1390, 3.5f, -4190 }, 0x0000, { 0, -1280 } }, { { -4164, 29, -6082 }, 0x0cca, { -9, -30 } }, { { -598, 4, -10531 }, 0x44ff, { 0, -29 } }, { { 3500, 4, 3240 }, 0x7f65, { 0, 11 } }, { { -1620, 62, 6644 }, 0xa7c2, { 2, 0 } } } };
static const drivin_t *drivin_start(int city, int n) { return &DRIVIN[city % 3][(n - 1) % 5]; }
