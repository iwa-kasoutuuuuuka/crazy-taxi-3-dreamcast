/* drivin.h - part of viewer.c: CRAZY DRIVIN', the drive that is only recorded (docs/REPLAY2.md 9). The settings screen is in ui.c, the bar and the cassette in tape.c */
/* 0x1FB00: the five starting points of each city (0x12DD38, 0x12DDB0, 0x1BE868), the first is that of the ordinary game. Pitch and roll of the table are left out: the car stands on the ground */
typedef struct { float at[3]; uint16_t yaw; } drivin_t;
static const drivin_t DRIVIN[3][5] = {
    { { { 705, 1504, 1837 }, 0x5220 }, { { 14550, -1162, 7916 }, 0x9e9a }, { { 8106, -515, -7135 }, 0xd24e }, { { -1963, -645, -7887 }, 0xbc3d }, { { -15303, -677, -642 }, 0x0c47 } },
    { { { 257, 4.6f, -2136 }, 0x8bba }, { { 1154, 152, -12487 }, 0x2bb5 }, { { 14889, 2, 455 }, 0x1b09 }, { { -2511, -917, 13992 }, 0xa118 }, { { -11433, -36, -7148 }, 0xefc2 } },
    { { { 1390, 3.5f, -4190 }, 0x0000 }, { { -4164, 29, -6082 }, 0x0cca }, { { -598, 4, -10531 }, 0x44ff }, { { 3500, 4, 3240 }, 0x7f65 }, { { -1620, 62, 6644 }, 0xa7c2 } } };
static const drivin_t *drivin_start(int city, int n) { return &DRIVIN[city % 3][(n - 1) % 5]; }
