/* build/work_small の convert_ja.py が作る。手で直さない。ja.c 用 */
#define JA_DATA_ID 0x4b17565eu
#define JA_TEX 4
typedef struct { uint8_t set, tex; uint16_t x, y, w, h; int16_t dx, dy; } ja_pic_t;
enum { J_RPFAIL, J_HOW0_0, J_HOW0_1, J_ADV11, J_HOW8_0, J_HOW2_1, J_RULE20, J_HOW20_0, J_HELP1, J_HELP0, J_HELP3, J_HELP2, J_HELP8, J_SAVING, J_DELSAVE, J_RPFULL, J_FULL, J_DELETE, J_RULE2, J_H_ADVICE, J_H_RULE, J_DAMAGED, J_WATCH, J_CANSAVE, J_RULE7, J_DELETEQ, J_RULE0, J_NOSAVE, J_TOMENUQ, J_SAVEFAIL, J_WATCHRUN, J_TOMENU, J_Y_JA, J_NO, J_YES, J_LOADFAIL, J_SAVERUN, J_HOW21_0, J_ADV20, J_HOW3_0, J_HOW15_0, J_HOW16_0, J_ADV17, J_ADV7, J_ADV6, J_HOW2_0, J_ADV4, J_ADV12, J_ADV5, J_ADV8, J_HOW12_0, J_HOW11_0, J_HOW17_0, J_HOW10_0, J_HOW14_0, J_ADV19, J_ADV9, J_ADV10, J_ADV13, J_HOW7_0, J_RULE6, J_RULE8, J_HOW5_0, J_ADV0, J_ADV2, J_HOW4_0, J_HOW6_0, J_HOW1_0, J_HOW1_1, J_HOW23_0, J_ADV14, J_ADV1, J_RULE9, J_RULE5, J_RULE12, J_RULE1, J_ADV3, J_ADV15, J_HOW9_0, J_HOW13_0, J_ADV16, J_RULE4, J_RULE24, J_RULE22, J_RULE17, J_ADV24, J_ADV23, J_HOW24_0, J_ADV18, J_ADV21, J_RULE3, J_ADV22, J_HOW22_0, J_W_PICKUP, J_W_WRONG, J_W_EXIT, J_W_BRAKE, J_COUNT };
static const ja_pic_t JPIC[J_COUNT] = {
    {0,0,0,0,363,60,0,0}, {0,0,364,0,377,36,157,366}, {0,0,0,60,373,35,157,366}, {0,0,374,60,371,36,157,320}, {0,0,0,96,336,36,157,366}, {0,0,336,96,284,36,157,366},
    {0,0,742,0,266,36,163,320}, {0,0,746,60,250,36,157,366}, {0,0,0,132,414,23,40,410}, {0,0,620,96,286,23,160,410}, {0,0,414,132,286,23,160,410}, {0,0,700,132,284,23,160,410},
    {0,0,0,156,160,23,286,410}, {0,0,160,156,367,18,0,0}, {0,0,528,156,338,18,0,0}, {0,0,0,180,333,18,0,0}, {0,0,334,180,324,18,0,0}, {0,0,658,180,324,18,0,0},
    {0,0,0,198,315,17,163,319}, {0,0,316,198,296,17,165,298}, {0,0,612,198,296,17,165,298}, {0,0,0,216,295,18,0,0}, {0,0,296,216,295,18,0,0}, {0,0,592,216,253,18,0,0},
    {0,0,0,234,236,17,163,319}, {0,0,236,234,200,18,0,0}, {0,0,436,234,199,17,163,319}, {0,0,636,234,195,18,0,0}, {0,0,846,216,177,18,0,0}, {0,0,832,234,168,18,0,0},
    {0,0,906,96,118,18,0,0}, {0,0,866,156,102,17,0,0}, {0,0,908,198,62,17,467,299}, {0,0,968,156,49,18,0,0}, {0,0,984,132,33,18,0,0}, {0,1,0,0,168,18,0,0},
    {0,1,168,0,60,18,0,0}, {0,1,228,0,381,16,157,366}, {0,1,610,0,380,16,157,320}, {0,1,0,18,379,16,157,366}, {0,1,380,18,379,16,157,366}, {0,1,0,34,379,16,157,366},
    {0,1,380,34,379,16,157,320}, {0,1,0,50,379,16,157,320}, {0,1,380,50,378,16,157,320}, {0,1,0,66,377,16,157,366}, {0,1,378,66,375,16,157,320}, {0,1,0,82,374,16,157,320},
    {0,1,374,82,371,16,157,320}, {0,1,0,98,371,16,157,320}, {0,1,372,98,370,16,157,366}, {0,1,742,98,280,16,157,366}, {0,1,754,66,268,16,157,366}, {0,1,746,82,268,16,157,366},
    {0,1,758,50,266,16,157,366}, {0,1,760,18,264,16,157,320}, {0,1,760,34,262,16,157,320}, {0,2,0,0,370,16,157,320}, {0,2,370,0,366,16,157,320}, {0,2,0,16,366,16,157,366},
    {0,2,366,16,356,16,163,320}, {0,2,0,32,356,16,163,320}, {0,2,356,32,344,16,157,366}, {0,2,0,48,342,16,157,320}, {0,2,342,48,342,16,157,320}, {0,2,0,64,342,16,157,366},
    {0,2,684,48,338,16,157,366}, {0,2,342,64,335,16,157,366}, {0,2,678,64,335,16,157,366}, {0,2,0,80,325,16,157,366}, {0,2,700,32,312,16,157,320}, {0,2,326,80,310,16,157,320},
    {0,2,636,80,310,16,163,320}, {0,2,0,96,309,16,163,320}, {0,2,310,96,309,16,163,320}, {0,2,722,16,296,16,163,320}, {0,2,620,96,296,16,157,320}, {0,2,736,0,266,16,157,320},
    {0,2,0,112,266,16,157,366}, {0,2,266,112,255,16,157,366}, {0,2,522,112,251,16,157,320}, {0,2,774,112,221,16,163,320}, {0,3,0,0,251,16,163,320}, {0,3,252,0,221,16,163,320},
    {0,3,474,0,221,16,163,320}, {0,3,696,0,205,16,157,320}, {0,3,0,16,205,16,157,320}, {0,3,206,16,194,16,157,366}, {0,3,400,16,184,16,157,320}, {0,3,584,16,184,16,157,320},
    {0,3,768,16,176,16,163,320}, {0,3,0,32,162,16,157,320}, {0,3,162,32,161,16,157,366}, {1,0,0,0,289,32,1,0}, {1,0,290,0,205,32,0,1}, {1,0,0,32,204,32,1,0},
    {1,0,204,32,142,32,0,1},
};
static const struct { uint8_t kind, tiles; uint16_t pic; } JHELP[5] = { { 0, 5, J_HELP0 }, { 1, 1, J_HELP1 }, { 2, 5, J_HELP2 }, { 3, 5, J_HELP3 }, { 8, 10, J_HELP8 } };
/* クレイジーX 25 ステージ (1-A..1-L, 2-A..2-J, 3-A, 3-B, S-S)。日本語の絵と英文 (0x1BF188, 0x1BF3A0, 0x1BF5A8, 0x1BF7AC) */
static const struct { uint16_t rule, advice, how[2]; const char *e_rule, *e_advice, *e_how; } JSTAGE[25] = {
    { J_RULE0, J_ADV0, { J_HOW0_0, J_HOW0_1 }, "Jump over 400 meters!", "To speed up in a flash, do a CRAZY DASH!", "To do a CRAZY DASH,\nquickly do (release R trigger + press B > pull R trigger)." },
    { J_RULE1, J_ADV1, { J_HOW1_0, J_HOW1_1 }, "Hit the ball and knock it into the stands!", "To give that ball a pop, do a CRAZY HOP!", "Press the Y button to do a CRAZY HOP!" },
    { J_RULE2, J_ADV2, { J_HOW2_0, J_HOW2_1 }, "Hit the ball 10 times and split it open within the time limit!", "To do quick sharp turns, give CRAZY DRIFT a spin!", "To do a CRAZY DRIFT,\nquickly do (press A > hold down B)." },
    { J_RULE3, J_ADV3, { J_HOW3_0, J_HOW3_0 }, "Get your fare to the destination within the time limit!", "You have to steer just right, so you don't hit the\nmeteorites!", "Throw caution to the wind and charge full speed ahead:\nGo CRAZY!" },
    { J_RULE4, J_ADV4, { J_HOW4_0, J_HOW4_0 }, "Pop all the balloons within the time limit!", "Hit the balloons by steering and using the CRAZY HOP!", "To make quick sharp turns, give CRAZY DRIFT a spin!" },
    { J_RULE5, J_ADV5, { J_HOW5_0, J_HOW5_0 }, "Get your fare to the destination within the time limit!\nDon't leave the court!", "You've got to steer so you don't hit the barriers!", "Be cool and use CRAZY HOP to avoid the defenses!" },
    { J_RULE6, J_ADV6, { J_HOW6_0, J_HOW6_0 }, "Attack and destroy all the UFOs within the time limit!", "Gun for the UFOs by steering and using CRAZY HOP!", "You don't have time to go back after UFOs you've missed!" },
    { J_RULE7, J_ADV7, { J_HOW7_0, J_HOW7_0 }, "Go through the Ring of Fire 8 times within the time limit!", "Press and hold down the Y button to jump even higher\nwith CRAZY HOP!", "Use CRAZY DRIFT when you land to make a quick sharp\nturn and zoom!" },
    { J_RULE8, J_ADV8, { J_HOW8_0, J_HOW8_0 }, "Get the group fares to their destination within the time limit!", "You can stop on a dime by braking and ramming a pole!", "Just cut a CRAZY DRIFT as you brake to stop the car\nwith a DRIFT STOP!" },
    { J_RULE9, J_ADV9, { J_HOW9_0, J_HOW9_0 }, "Land on the platforms and get your fare to the destination\nwithin the time limit!", "Timing is everything with CRAZY HOP!", "Good steering is what separates victory from defeat!" },
    { J_RULE12, J_ADV10, { J_HOW10_0, J_HOW10_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "Your CRAZY HOP timing is what separates victory from\ndefeat!", "You don't want to forget to CRAZY DASH!" },
    { J_RULE12, J_ADV11, { J_HOW11_0, J_HOW11_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "Take a CRAZY HOP while cutting a CRAZY DRIFT to nail it\nwith a DRIFT HOP!", "The key to winning is in how short you can make the trip!" },
    { J_RULE12, J_ADV12, { J_HOW12_0, J_HOW12_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "You've got to get the right combination of steering and\nCRAZY HOP!", "Your CRAZY HOP timing is what separates victory from\ndefeat!" },
    { J_RULE12, J_ADV13, { J_HOW13_0, J_HOW13_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "Use CRAZY DRIFT when you land to make a quick turn\nand zoom!", "Be cool and nail it with a DRIFT HOP!" },
    { J_RULE12, J_ADV14, { J_HOW14_0, J_HOW14_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "You need to learn to react instantly whenever the floor\nshifts!", "Good steering is what separates victory from defeat!" },
    { J_RULE12, J_ADV15, { J_HOW15_0, J_HOW15_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "Good steering is what separates victory from defeat!", "Be cool and use CRAZY HOP to take a short cut!" },
    { J_RULE12, J_ADV16, { J_HOW16_0, J_HOW16_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "Timing is everything with DRIFT HOP!", "You'll recover faster if you do a CRAZY DASH when you\nland!" },
    { J_RULE17, J_ADV17, { J_HOW17_0, J_HOW17_0 }, "Knock all the pins down within the time limit!", "You can get to the next pin quicker if you use CRAZY\nDRIFT!", "Don't forget to CRAZY DASH!" },
    { J_RULE12, J_ADV18, { J_HOW16_0, J_HOW16_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "You better know how to do a DRIFT HOP!", "You'll recover faster if you CRAZY DASH when you land!" },
    { J_RULE12, J_ADV19, { J_HOW17_0, J_HOW17_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "Be cool and nail it with a CRAZY DRIFT!", "Don't forget to CRAZY DASH!" },
    { J_RULE20, J_ADV20, { J_HOW20_0, J_HOW20_0 }, "Get your fares to their destination within the time limit!\nDon't fall off!", "Try using DRIFT STOP to make your car face your next\ndestination!", "Nail your DRIFT STOP by turning the wheel after you've\nbraked!" },
    { J_RULE12, J_ADV21, { J_HOW21_0, J_HOW21_0 }, "Get your fare to the destination within the time limit!\nDon't fall off!", "You better know how to do a DRIFT HOP!", "Don't get so caught up in jumping that you forget to\nCRAZY DASH!" },
    { J_RULE22, J_ADV22, { J_HOW22_0, J_HOW22_0 }, "Complete 1 lap around the course within the time limit!", "Speed is everything!", "There's nothing more to say!" },
    { J_RULE24, J_ADV23, { J_HOW23_0, J_HOW23_0 }, "Visit all destinations within the time limit!", "All you have to do is make it around as fast as possible.", "If you can clear this, you'll have nothing left to learn!" },
    { J_RULE24, J_ADV24, { J_HOW24_0, J_HOW24_0 }, "Visit all destinations within the time limit!", "I have nothing left to teach you!", "Just go CRAZY!" },
};
static const char *const JHOW_B[3] = { "To do a CRAZY DASH,\nquickly do (release A + pull R trigger > press A ).", "Press the Y button to do a CRAZY HOP!", "To do a CRAZY DRIFT,\nquickly do (pull L trigger > pull and hold R trigger)." };       /* 操作の型 B */
