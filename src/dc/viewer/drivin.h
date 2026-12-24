/* drivin.h - part of viewer.c: CRAZY DRIVIN', the drive that is only recorded (docs/REPLAY2.md 9). The settings screen is in ui.c, the bar and the cassette in tape.c */
/* 0x1FB00: the five starting points of each city (0x12DD38, 0x12DDB0, 0x1BE868).  The first is also that of the ordinary rules and of WORK 3, 5, 10 (0x12DE28, 0x12DE58, 0x12DE88,
 * [0x2BA398] = 0; the replays on the disc have the car there too), the sixth is that of ANOTHER DAY ([0x2BA398] = 1, 0x6C61A).  Driver and RETRY change nothing. */
typedef struct { float at[3]; uint16_t yaw; int16_t tilt[2]; } drivin_t;      /* tilt = pitch, roll */
static const drivin_t DRIVIN[3][6] = {
    { { { 705, 1504, 1837 }, 0x5220, { 0, 0 } }, { { 14550, -1162, 7916 }, 0x9e9a, { -143, 544 } }, { { 8106, -515, -7135 }, 0xd24e, { 1, 21 } }, { { -1963, -645, -7887 }, 0xbc3d, { 7, 10 } }, { { -15303, -677, -642 }, 0x0c47, { -90, -106 } }, { { 598, 1504.5f, 1548 }, 0xc8f7, { 13, 7 } } },
    { { { 257, 4.6f, -2136 }, 0x8bba, { 2, 23 } }, { { 1154, 152, -12487 }, 0x2bb5, { 4, -266 } }, { { 14889, 2, 455 }, 0x1b09, { 0, -58 } }, { { -2511, -917, 13992 }, 0xa118, { -138, -37 } }, { { -11433, -36, -7148 }, 0xefc2, { 49, 19 } }, { { 327.8f, 2.6f, -12833 }, 0x31fe, { 2, -2 } } },
    { { { 1390, 3.5f, -4190 }, 0x0000, { 0, -1280 } }, { { -4164, 29, -6082 }, 0x0cca, { -9, -30 } }, { { -598, 4, -10531 }, 0x44ff, { 0, -29 } }, { { 3500, 4, 3240 }, 0x7f65, { 0, 11 } }, { { -1620, 62, 6644 }, 0xa7c2, { 2, 0 } }, { { -3308, 14.65f, -4048 }, 0x88ae, { 0, 34 } } } };
static const drivin_t *drivin_start(int city, int n) { return &DRIVIN[city % 3][(n - 1) % 6]; }
static int by_menu;                                     /* 0 = start.txt or the benchmark: along the route of xx.cam, from its first point */
static int city_start(int drivin, int another) { return drivin ? drivin : !by_menu ? 0 : another ? 6 : 1; }     /* number of the starting point, 0 = the route */
