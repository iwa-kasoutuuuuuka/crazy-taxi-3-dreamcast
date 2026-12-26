/* sh4sim.c - runs a KallistiOS program (viewer.elf) on a modelled SH-4 and counts time: two instructions per cycle at most, latencies,
 * 8 KB instruction cache, 16 KB direct-mapped operand cache (copy back), store queues, one memory bus. KallistiOS calls that touch
 * hardware or threads are replaced here ("hooks") and get an assumed cost. Description and sources: docs/HWMODEL.md.
 *
 * sh4sim ELF DATA_DIR OUT_PREFIX [frames=1200] [hz=60] [start=ac] [gpu=20] [dump=0] [case=mid|fast|slow|ideal] [seek=0.15] [rate=1e6] [from=0] [irq=1] [call=NAME ...]
 *   real=1 the clock runs as on a console that waits for the screen: a picture whose processor (with 1.5 ms for what is not modelled) or graphics time is over 1/hz takes two or more
 *          turns of the screen (column us), and the game sees that.  Together with gpu=1
 *   real=2 the screen and the graphics chip as KallistiOS runs them (pvr_irq.c): a picture is drawn when it is complete and the one before is on the screen, pvr_wait_ready() returns when the
 *          drawing begins, a drawn picture is shown at the next turn of the screen. The clock runs through; extra=MS (0.25) is added to every picture for what is not modelled. Columns:
 *          pre = processor time before pvr_wait_ready(), wait = waited there, gap = from the end of the picture before to the end of this one (what a clock in the program sees), miss = turns of the
 *          screen without a new picture. Together with gpu=1
 *   perf=1 PREFIX.fx (float32, one row for each picture, one column for each function: its own ms) and PREFIX.fx.txt (the names)
 *   wild=1 the driver of the demo drives like a player in a hurry: for 5 s of every 10 he does not brake for his limit of speed, and he hops now and then
 *   places=FILE  with legs=0, 1 or 2 (the cities): other places instead of those of the leg, up to 24, one a line: x y z dx dz. Every place is driven for 110 pictures at full throttle
 *   legs   the measuring run (start=--!mx-): only its leg N (0..8), the run ends when the places of that leg are done;  hash=1: PREFIX.hash, picture, place and a sum over all that it sent to the TA
 *   trace  FILE: FILE.LEG.i and .d, what the caches were asked for in the 26th and 71st picture of every place, for place/ (needs legs=)
 *   hz     pictures a second of the screen (50 = PAL; hz=30: two physics steps per frame). A picture lasts 1/hz s; one whose work or whose loading took longer lasts to the next full 1/hz
 *   irq    0 = without the interrupts and the turns of the disc thread that fall into the computing part of a picture
 *   gpu    every n-th frame goes through the PVR model;  dump: every n-th frame is written as .ta + .vram
 *   dumps  a list of frames to write (dumps=380,1237);  conf=1: PREFIX.conf.csv, lines that throw each other out of the operand cache
 *   spots=N  the measuring run: every N-th picture that counts is written as PREFIX_{place}_{way}_{picture}.ta + .vram (way 0..7 = T_VAR of diag.c, 8..11 = the swapped memory), and column spot, way of .frames.csv
 *   tiles=1  PREFIX.tiles.txt: how full the fullest tile is, a line per picture (../regress/host/tileload.h), at the end of the line the place of the measuring run, -1 = does not count
 *   gpus=FILE  one number (ms) a line, picture 0 first: what the game is told about the graphics chip instead of the model's value (0 = the model's)
 *   ticks=1  as KallistiOS does it: at the clock's tick every 10 ms another thread that can go on takes the processor from the game in the middle of a picture, until it waits again. That time
 *          counts as time of the picture (column pre); without it the longest pictures come out too short
 *   writes PREFIX.frames.csv, .func.csv, .edge.csv (time by caller), .disc.csv, .log */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <fcntl.h>
#include <elf.h>
#include <xmmintrin.h>
#include <setjmp.h>
#include "pvrmodel.h"
#include "../regress/host/tileload.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int8_t s8; typedef int16_t s16;

/* ---- timing constants, CPU cycles (200 MHz) */
static int LAT = 20;            /* miss: until the wanted word is there */
static int OCC = 20;            /* bus busy for one 32-byte read */
static int WB = 16;             /* bus busy for one 32-byte write back */
static int SQB = 24;            /* bus busy for one store queue burst to the TA */
static int UNC = 24;            /* uncached access */
static double HK = 1.0;         /* factor for the assumed costs of replaced calls */
static int perfect;             /* 1 = no cache misses */

static u8 *ram; static u8 vram[8 << 20]; static u32 mmr[1 << 14];
static u32 sq[16]; static u32 ta_now;
static u32 text0, text1;
static FILE *lg; static const char *prefix, *data; static char start_txt[17] = "ac";

typedef struct { u32 r[16], pr, macl, mach, gbr, vbr, fpul, sr, fpscr, pc, ssr, spc; union { float fr[32]; u32 fi[32]; }; int bank; /* fr = 0..15, xf = 16..31 */
    int state; double wake; u32 wait; int id; u32 stklo, stkhi, minsp;
    struct { u16 f; u32 ret; u64 at; } cs[256]; int nc; } thr;
enum { RUN, SLEEP, WSEM, WMUT, DEAD, WJOIN };
static thr TH[8]; static int nth; static thr *C;

/* ---- instruction table */
enum { MT, EX, BR, LS, FE, CO };
enum { O_ILL, O_NOP, O_MOVI, O_MOVWPC, O_MOVLPC, O_MOVRR, O_MOVBS, O_MOVWS, O_MOVLS, O_MOVBL, O_MOVWL, O_MOVLL, O_MOVBSD, O_MOVWSD, O_MOVLSD, O_MOVBLP, O_MOVWLP, O_MOVLLP,
    O_MOVBS4, O_MOVWS4, O_MOVLS4, O_MOVBL4, O_MOVWL4, O_MOVLL4, O_MOVBS0, O_MOVWS0, O_MOVLS0, O_MOVBL0, O_MOVWL0, O_MOVLL0, O_GBS, O_GWS, O_GLS, O_GBL, O_GWL, O_GLL, O_MOVA, O_MOVT, O_SWAPB, O_SWAPW, O_XTRCT,
    O_ADD, O_ADDI, O_ADDC, O_ADDV, O_CMPIM, O_CMPEQ, O_CMPHS, O_CMPGE, O_CMPHI, O_CMPGT, O_CMPPL, O_CMPPZ, O_CMPSTR, O_DIV1, O_DIV0S, O_DIV0U, O_DMULS, O_DMULU, O_DT, O_EXTSB, O_EXTSW, O_EXTUB, O_EXTUW, O_MACL, O_MACW, O_MULL, O_MULSW, O_MULUW,
    O_NEG, O_NEGC, O_SUB, O_SUBC, O_SUBV, O_AND, O_ANDI, O_ANDB, O_NOT, O_OR, O_ORI, O_ORB, O_TAS, O_TST, O_TSTI, O_TSTB, O_XOR, O_XORI, O_XORB, O_ROTL, O_ROTR, O_ROTCL, O_ROTCR, O_SHAD, O_SHAR, O_SHLD, O_SHAL, O_SHLL, O_SHLR, O_SHLL2, O_SHLR2, O_SHLL8, O_SHLR8, O_SHLL16, O_SHLR16,
    O_BF, O_BFS, O_BT, O_BTS, O_BRA, O_BRAF, O_BSR, O_BSRF, O_JMP, O_JSR, O_RTS, O_CLRMAC, O_CLRS, O_CLRT, O_SETS, O_SETT, O_LDC, O_LDCM, O_LDS, O_LDSM, O_STC, O_STCM, O_STS, O_STSM, O_MOVCA, O_OCB, O_PREF, O_TRAPA, O_RTE, O_SLEEP, O_LDTLB,
    O_FLDI0, O_FLDI1, O_FMOV, O_FMOVL, O_FMOVLX, O_FMOVLP, O_FMOVS, O_FMOVSD, O_FMOVSX, O_FLDS, O_FSTS, O_FABS, O_FNEG, O_FADD, O_FSUB, O_FMUL, O_FDIV, O_FMAC, O_FCMPEQ, O_FCMPGT, O_FLOAT, O_FTRC, O_FSQRT, O_FSRRA, O_FSCA, O_FIPR, O_FTRV, O_FCNVDS, O_FCNVSD, O_FRCHG, O_FSCHG };
#define T_ (1ull << 32)
#define MAC_ (1ull << 33)
#define PR_ (1ull << 34)
#define FPUL_ (1ull << 35)
#define FPSCR_ (1ull << 36)
#define XF_ (1ull << 37)
#define R(n) (1ull << (n))
#define F(n) (1ull << (16 + (n)))
#define NB 38
typedef struct { u64 src, dst; u8 op, grp, lat, rate, lock; } ins;      /* rate: cycles until the next instruction; lock: FPU not free for so long */
static ins IT[65536];
static void I(u32 w, int op, int grp, int rate, int lat, u64 src, u64 dst) { ins *i = &IT[w]; i->op = op; i->grp = grp; i->rate = rate; i->lat = lat; i->src = src; i->dst = dst; i->lock = 1; }
static void mktab(void) {
    for(u32 w = 0; w < 65536; w++) {
        int n = w >> 8 & 15, m = w >> 4 & 15, d = w & 15, b = w & 255; u64 N = R(n), M = R(m), Fn = F(n), Fm = F(m), Z = R(0);
        switch(w >> 12) {
        case 0:
            if(b == 0x02 || b == 0x12 || b == 0x22 || b == 0x32 || b == 0x42 || (w & 0xf08f) == 0x0082) { I(w, O_STC, CO, 2, 2, 0, N); break; }
            if(b == 0x03) { I(w, O_BSRF, CO, 2, 3, N, PR_); break; } if(b == 0x23) { I(w, O_BRAF, CO, 2, 3, N, 0); break; }
            if(b == 0x83) { I(w, O_PREF, LS, 1, 1, N, 0); break; } if(b == 0x93 || b == 0xa3 || b == 0xb3) { I(w, O_OCB, LS, 1, 1, N, 0); break; } if(b == 0xc3) { I(w, O_MOVCA, LS, 1, 1, N | Z, 0); break; }
            switch(d) {
            case 4: I(w, O_MOVBS0, LS, 1, 1, N | M | Z, 0); break; case 5: I(w, O_MOVWS0, LS, 1, 1, N | M | Z, 0); break; case 6: I(w, O_MOVLS0, LS, 1, 1, N | M | Z, 0); break;
            case 7: I(w, O_MULL, CO, 2, 4, N | M, MAC_); break;
            case 12: I(w, O_MOVBL0, LS, 1, 2, M | Z, N); break; case 13: I(w, O_MOVWL0, LS, 1, 2, M | Z, N); break; case 14: I(w, O_MOVLL0, LS, 1, 2, M | Z, N); break; case 15: I(w, O_MACL, CO, 2, 4, N | M | MAC_, N | M | MAC_); break;
            case 10: I(w, O_STS, m == 5 ? LS : CO, m < 2 ? 1 : m == 5 ? 1 : 2, m < 3 ? (m == 2 ? 2 : 3) : 3, m < 2 ? MAC_ : m == 2 ? PR_ : m == 5 ? FPUL_ : FPSCR_, N); if(m != 0 && m != 1 && m != 2 && m != 5 && m != 6) IT[w].op = O_ILL; break;
            case 9: if(m == 0) I(w, O_NOP, MT, 1, 0, 0, 0); else if(m == 1) I(w, O_DIV0U, EX, 1, 1, 0, T_); else if(m == 2) I(w, O_MOVT, EX, 1, 1, T_, N); break;
            case 8: if(m == 0) I(w, O_CLRT, MT, 1, 1, 0, T_); else if(m == 1) I(w, O_SETT, MT, 1, 1, 0, T_); else if(m == 2) I(w, O_CLRMAC, CO, 1, 3, 0, MAC_); else if(m == 4) I(w, O_CLRS, CO, 1, 1, 0, 0); else if(m == 5) I(w, O_SETS, CO, 1, 1, 0, 0); else if(m == 3) I(w, O_LDTLB, CO, 1, 1, 0, 0); break;
            case 11: if(m == 0) I(w, O_RTS, CO, 2, 3, PR_, 0); else if(m == 1) I(w, O_SLEEP, CO, 4, 4, 0, 0); else if(m == 2) I(w, O_RTE, CO, 5, 5, 0, 0); break; }
            break;
        case 1: I(w, O_MOVLS4, LS, 1, 1, N | M, 0); break;
        case 2: switch(d) {
            case 0: I(w, O_MOVBS, LS, 1, 1, N | M, 0); break; case 1: I(w, O_MOVWS, LS, 1, 1, N | M, 0); break; case 2: I(w, O_MOVLS, LS, 1, 1, N | M, 0); break;
            case 4: I(w, O_MOVBSD, LS, 1, 1, N | M, N); break; case 5: I(w, O_MOVWSD, LS, 1, 1, N | M, N); break; case 6: I(w, O_MOVLSD, LS, 1, 1, N | M, N); break;
            case 7: I(w, O_DIV0S, EX, 1, 1, N | M, T_); break; case 8: I(w, O_TST, MT, 1, 1, N | M, T_); break; case 9: I(w, O_AND, EX, 1, 1, N | M, N); break; case 10: I(w, O_XOR, EX, 1, 1, N | M, N); break; case 11: I(w, O_OR, EX, 1, 1, N | M, N); break;
            case 12: I(w, O_CMPSTR, MT, 1, 1, N | M, T_); break; case 13: I(w, O_XTRCT, EX, 1, 1, N | M, N); break; case 14: I(w, O_MULUW, CO, 2, 4, N | M, MAC_); break; case 15: I(w, O_MULSW, CO, 2, 4, N | M, MAC_); break; } break;
        case 3: switch(d) {
            case 0: I(w, O_CMPEQ, MT, 1, 1, N | M, T_); break; case 2: I(w, O_CMPHS, MT, 1, 1, N | M, T_); break; case 3: I(w, O_CMPGE, MT, 1, 1, N | M, T_); break; case 6: I(w, O_CMPHI, MT, 1, 1, N | M, T_); break; case 7: I(w, O_CMPGT, MT, 1, 1, N | M, T_); break;
            case 4: I(w, O_DIV1, EX, 1, 1, N | M | T_, N | T_); break; case 5: I(w, O_DMULU, CO, 2, 4, N | M, MAC_); break; case 13: I(w, O_DMULS, CO, 2, 4, N | M, MAC_); break;
            case 8: I(w, O_SUB, EX, 1, 1, N | M, N); break; case 10: I(w, O_SUBC, EX, 1, 1, N | M | T_, N | T_); break; case 11: I(w, O_SUBV, EX, 1, 1, N | M, N | T_); break;
            case 12: I(w, O_ADD, EX, 1, 1, N | M, N); break; case 14: I(w, O_ADDC, EX, 1, 1, N | M | T_, N | T_); break; case 15: I(w, O_ADDV, EX, 1, 1, N | M, N | T_); break; } break;
        case 4:
            if(d == 12) { I(w, O_SHAD, EX, 1, 1, N | M, N); break; } if(d == 13) { I(w, O_SHLD, EX, 1, 1, N | M, N); break; } if(d == 15) { I(w, O_MACW, CO, 2, 4, N | M | MAC_, N | M | MAC_); break; }
            switch(b) {
            case 0x00: I(w, O_SHLL, EX, 1, 1, N, N | T_); break; case 0x01: I(w, O_SHLR, EX, 1, 1, N, N | T_); break; case 0x04: I(w, O_ROTL, EX, 1, 1, N, N | T_); break; case 0x05: I(w, O_ROTR, EX, 1, 1, N, N | T_); break;
            case 0x08: I(w, O_SHLL2, EX, 1, 1, N, N); break; case 0x09: I(w, O_SHLR2, EX, 1, 1, N, N); break; case 0x18: I(w, O_SHLL8, EX, 1, 1, N, N); break; case 0x19: I(w, O_SHLR8, EX, 1, 1, N, N); break; case 0x28: I(w, O_SHLL16, EX, 1, 1, N, N); break; case 0x29: I(w, O_SHLR16, EX, 1, 1, N, N); break;
            case 0x10: I(w, O_DT, EX, 1, 1, N, N | T_); break; case 0x11: I(w, O_CMPPZ, MT, 1, 1, N, T_); break; case 0x15: I(w, O_CMPPL, MT, 1, 1, N, T_); break; case 0x1b: I(w, O_TAS, CO, 5, 5, N, T_); break;
            case 0x20: I(w, O_SHAL, EX, 1, 1, N, N | T_); break; case 0x21: I(w, O_SHAR, EX, 1, 1, N, N | T_); break; case 0x24: I(w, O_ROTCL, EX, 1, 1, N | T_, N | T_); break; case 0x25: I(w, O_ROTCR, EX, 1, 1, N | T_, N | T_); break;
            case 0x0b: I(w, O_JSR, CO, 2, 3, N, PR_); break; case 0x2b: I(w, O_JMP, CO, 2, 3, N, 0); break;
            case 0x0a: case 0x1a: I(w, O_LDS, CO, 1, 3, N, MAC_); break; case 0x2a: I(w, O_LDS, CO, 2, 3, N, PR_); break; case 0x5a: I(w, O_LDS, LS, 1, 1, N, FPUL_); break; case 0x6a: I(w, O_LDS, CO, 1, 4, N, FPSCR_); break;
            case 0x06: case 0x16: I(w, O_LDSM, CO, 1, 3, N, N | MAC_); break; case 0x26: I(w, O_LDSM, CO, 2, 3, N, N | PR_); break; case 0x56: I(w, O_LDSM, CO, 1, 2, N, N | FPUL_); break; case 0x66: I(w, O_LDSM, CO, 1, 4, N, N | FPSCR_); break;
            case 0x02: case 0x12: I(w, O_STSM, CO, 1, 1, N | MAC_, N); break; case 0x22: I(w, O_STSM, CO, 2, 2, N | PR_, N); break; case 0x52: I(w, O_STSM, CO, 1, 2, N | FPUL_, N); break; case 0x62: I(w, O_STSM, CO, 2, 3, N | FPSCR_, N); break;
            default: if(d == 14) I(w, O_LDC, CO, m ? 1 : 4, m ? 3 : 4, N, m ? 0 : T_); else if(d == 7) I(w, O_LDCM, CO, 1, 3, N, N); else if(d == 3) I(w, O_STCM, CO, 2, 2, N, N); } break;
        case 5: I(w, O_MOVLL4, LS, 1, 2, M, N); break;
        case 6: { static const u8 o[16] = { O_MOVBL, O_MOVWL, O_MOVLL, O_MOVRR, O_MOVBLP, O_MOVWLP, O_MOVLLP, O_NOT, O_SWAPB, O_SWAPW, O_NEGC, O_NEG, O_EXTUB, O_EXTUW, O_EXTSB, O_EXTSW };
            if(d < 3) I(w, o[d], LS, 1, 2, M, N); else if(d == 3) I(w, o[d], MT, 1, 0, M, N); else if(d < 7) I(w, o[d], LS, 1, 2, M, N | M); else if(d == 10) I(w, o[d], EX, 1, 1, M | T_, N | T_); else I(w, o[d], EX, 1, 1, M, N); } break;
        case 7: I(w, O_ADDI, EX, 1, 1, N, N); break;
        case 8: switch(n) { case 0: I(w, O_MOVBS4, LS, 1, 1, M | Z, 0); break; case 1: I(w, O_MOVWS4, LS, 1, 1, M | Z, 0); break; case 4: I(w, O_MOVBL4, LS, 1, 2, M, Z); break; case 5: I(w, O_MOVWL4, LS, 1, 2, M, Z); break;
            case 8: I(w, O_CMPIM, MT, 1, 1, Z, T_); break; case 9: I(w, O_BT, BR, 1, 1, T_, 0); break; case 11: I(w, O_BF, BR, 1, 1, T_, 0); break; case 13: I(w, O_BTS, BR, 1, 1, T_, 0); break; case 15: I(w, O_BFS, BR, 1, 1, T_, 0); break; } break;
        case 9: I(w, O_MOVWPC, LS, 1, 2, 0, N); break; case 13: I(w, O_MOVLPC, LS, 1, 2, 0, N); break;
        case 10: I(w, O_BRA, BR, 1, 2, 0, 0); break; case 11: I(w, O_BSR, BR, 1, 2, 0, PR_); break;
        case 12: switch(n) { case 0: I(w, O_GBS, LS, 1, 1, Z, 0); break; case 1: I(w, O_GWS, LS, 1, 1, Z, 0); break; case 2: I(w, O_GLS, LS, 1, 1, Z, 0); break; case 3: I(w, O_TRAPA, CO, 7, 7, 0, 0); break; case 4: I(w, O_GBL, LS, 1, 2, 0, Z); break; case 5: I(w, O_GWL, LS, 1, 2, 0, Z); break; case 6: I(w, O_GLL, LS, 1, 2, 0, Z); break;
            case 7: I(w, O_MOVA, EX, 1, 1, 0, Z); break; case 8: I(w, O_TSTI, MT, 1, 1, Z, T_); break; case 9: I(w, O_ANDI, EX, 1, 1, Z, Z); break; case 10: I(w, O_XORI, EX, 1, 1, Z, Z); break; case 11: I(w, O_ORI, EX, 1, 1, Z, Z); break;
            case 12: I(w, O_TSTB, CO, 3, 3, Z, T_); break; case 13: I(w, O_ANDB, CO, 4, 4, Z, 0); break; case 14: I(w, O_XORB, CO, 4, 4, Z, 0); break; case 15: I(w, O_ORB, CO, 4, 4, Z, 0); break; } break;
        case 14: I(w, O_MOVI, EX, 1, 1, 0, N); break;
        case 15: switch(d) {
            case 0: I(w, O_FADD, FE, 1, 3, Fn | Fm, Fn); break; case 1: I(w, O_FSUB, FE, 1, 3, Fn | Fm, Fn); break; case 2: I(w, O_FMUL, FE, 1, 3, Fn | Fm, Fn); break; case 3: I(w, O_FDIV, FE, 1, 12, Fn | Fm, Fn); IT[w].lock = 2; break;
            case 4: I(w, O_FCMPEQ, FE, 1, 2, Fn | Fm, T_); break; case 5: I(w, O_FCMPGT, FE, 1, 2, Fn | Fm, T_); break;
            case 6: I(w, O_FMOVLX, LS, 1, 2, M | Z, Fn); break; case 7: I(w, O_FMOVSX, LS, 1, 1, N | Z | Fm, 0); break; case 8: I(w, O_FMOVL, LS, 1, 2, M, Fn); break; case 9: I(w, O_FMOVLP, LS, 1, 2, M, Fn | M); break; case 10: I(w, O_FMOVS, LS, 1, 1, N | Fm, 0); break; case 11: I(w, O_FMOVSD, LS, 1, 1, N | Fm, N); break;
            case 12: I(w, O_FMOV, LS, 1, 0, Fm, Fn); break; case 14: I(w, O_FMAC, FE, 1, 3, Fn | Fm | F(0), Fn); break;
            case 13: { u64 v = (u64)0xf << (16 + (n & 12)), vm = (u64)0xf << (16 + (n << 2 & 12));
                switch(m) { case 0: I(w, O_FSTS, LS, 1, 0, FPUL_, Fn); break; case 1: I(w, O_FLDS, LS, 1, 0, Fn, FPUL_); break; case 2: I(w, O_FLOAT, FE, 1, 3, FPUL_, Fn); break; case 3: I(w, O_FTRC, FE, 1, 3, Fn, FPUL_); break; case 4: I(w, O_FNEG, LS, 1, 0, Fn, Fn); break; case 5: I(w, O_FABS, LS, 1, 0, Fn, Fn); break;
                case 6: I(w, O_FSQRT, FE, 1, 11, Fn, Fn); IT[w].lock = 2; break; case 7: I(w, O_FSRRA, FE, 1, 4, Fn, Fn); break; case 8: I(w, O_FLDI0, LS, 1, 0, 0, Fn); break; case 9: I(w, O_FLDI1, LS, 1, 0, 0, Fn); break; case 10: I(w, O_FCNVSD, FE, 1, 4, FPUL_, Fn | F(n | 1)); break; case 11: I(w, O_FCNVDS, FE, 1, 4, Fn | F(n | 1), FPUL_); break;
                case 14: I(w, O_FIPR, FE, 1, 4, v | vm, F((n & 12) + 3)); break;
                case 15: if((n & 3) == 1) { I(w, O_FTRV, FE, 1, 6, v | XF_, v); IT[w].lock = 4; } else if(!(n & 1)) { I(w, O_FSCA, FE, 1, 6, FPUL_, Fn | F(n | 1)); IT[w].lock = 3; } else if(n == 3) I(w, O_FSCHG, FE, 1, 1, 0, FPSCR_); else if(n == 11) I(w, O_FRCHG, FE, 1, 1, 0, FPSCR_ | XF_); break; } } break; } break;
        }
    }
}

/* ---- program, symbols, hooks */
typedef struct { u32 at; char name[64]; } sym;
static sym *SY; static int nsy; static u16 *fidx; static u16 *hookat;       /* per halfword of text */
static u32 end_sym;
static u32 addr_of(const char *n) { for(int i = 0; i < nsy; i++) if(!strcmp(SY[i].name, n)) return SY[i].at; return 0; }
static int cmps(const void *a, const void *b) { u32 x = ((const sym *)a)->at, y = ((const sym *)b)->at; return x < y ? -1 : x > y; }
static sym *DS; static int nds;
static u32 data_of(const char *n) { for(int i = 0; i < nds; i++) if(!strcmp(DS[i].name, n)) return DS[i].at; return addr_of(n); }

/* ---- memory and time */
static u64 cur;                 /* cycle of the last issue */
static int slot2;               /* its second place is taken or may not be used */
static int pgrp; static u64 nextmin, fpfree, ready[NB], busfree, sqbusy[2], prefend;
static u32 itag[256], dtag[512]; static u8 ddirty[512]; static u64 dready[512];
static u64 st_i, st_d, st_dw, st_sq, st_use, n_ins, n_im, n_dm, n_wb, n_hook, n_sqf, n_pref;
static double base_us;          /* time = base_us + cycles / 200 */
static double now(void) { return base_us + cur / 200.0; }
static inline u32 pa(u32 a) { return a & 0xffffff; }
static int bad_io;
static FILE *tr_i, *tr_d; static int tr_on; static u32 tr_li, tr_ld, tr_end;       /* trace=: one entry until the line changes (variables of the program: until the word changes), 0 = start of a picture */
static void tr_data(u32 a) { a &= 0xfffffc; u32 l = a < tr_end ? a >> 2 : a >> 5 | 1u << 28; if(l != tr_ld) { tr_ld = l; fwrite(&a, 4, 1, tr_d); } }
static inline void stall(u64 to, u64 *cnt) { if(to > cur) { *cnt += to - cur; cur = to; slot2 = 1; if(nextmin < cur) nextmin = cur; } }
/* conflicts: which line threw out the line that is missed now (same place in the direct-mapped cache, fetched again within 20000 cycles) -> OUT.conf.csv */
typedef struct { u32 a, b; u32 n; } conf_t; static conf_t *conf; static u32 evby[512][4], evwh[512][4]; static u64 evat[512][4]; static u8 evi[512];
static void conflict(u32 s, u32 t) {                        /* before the new line t is entered; keeps the last 4 victims of every place */
    for(int i = 0; i < 4; i++) if(evwh[s][i] == t && cur - evat[s][i] < 20000 && evat[s][i]) {
        u32 h = (t * 2654435761u ^ evby[s][i] * 40503u) >> 12; while(conf[h].n && (conf[h].a != t || conf[h].b != evby[s][i])) h = (h + 1) & 0xfffff; conf[h].a = t; conf[h].b = evby[s][i]; conf[h].n++; break; }
    if(dtag[s] != ~0u) { int i = evi[s]++ & 3; evwh[s][i] = dtag[s]; evby[s][i] = t; evat[s][i] = cur; }
}
static inline void touch(u32 a, int wr) {
    if(__builtin_expect(tr_on, 0)) tr_data(a);
    if(perfect) return;
    u32 s = a >> 5 & 511, t = a >> 5 & 0xffffff;
    if(dtag[s] == t) { if(dready[s] > cur) stall(dready[s], &st_d); if(wr) ddirty[s] = 1; return; }
    if(conf) conflict(s, t);
    u64 b = cur > busfree ? cur : busfree; n_dm++;
    busfree = b + OCC; if(dtag[s] != ~0u && ddirty[s]) { busfree += WB; n_wb++; }
    dtag[s] = t; ddirty[s] = wr; dready[s] = b + OCC;
    stall(b + LAT, wr ? &st_dw : &st_d);
}
static inline void prefetch(u32 a) {
    if(__builtin_expect(tr_on, 0)) tr_data(a);
    if(perfect) return;
    u32 s = a >> 5 & 511, t = a >> 5 & 0xffffff; n_pref++;
    if(dtag[s] == t) return;
    if(prefend > cur) stall(prefend, &st_d);                /* one prefetch may wait for the bus */
    u64 b = cur > busfree ? cur : busfree; n_dm++;
    prefend = b;                                            /* started */
    busfree = b + OCC; if(dtag[s] != ~0u && ddirty[s]) { busfree += WB; n_wb++; }
    dtag[s] = t; ddirty[s] = 0; dready[s] = b + OCC;
}
static inline void fetch(u32 pc) {
    u32 s = pc >> 5 & 255, t = pc >> 5 & 0xffffff;
    if(__builtin_expect(tr_on, 0) && t != tr_li) { tr_li = t; fwrite(&t, 4, 1, tr_i); }
    if(itag[s] == t) return;
    itag[s] = t; if(perfect) return;
    u64 b = cur > busfree ? cur : busfree; busfree = b + OCC; n_im++; stall(b + LAT, &st_i);
}
#define ISRAM(a) (((a) >> 26 & 7) == 3 && (a) < 0xe0000000u)
static u8 *io(u32 a) {
    static u32 dummy[2];
    if(a >= 0xe0000000u && a < 0xe4000000u) return (u8 *)sq + (a & 63);
    if((a & 0x1f800000) == 0x04000000 || (a & 0x1f800000) == 0x05000000) return vram + (a & 0x7fffff);
    if((a & 0x1fffffff) == 0x005f8138) { dummy[0] = ta_now; return (u8 *)dummy; }          /* what the chip has stored of the picture: 26 bytes for 32, the usual share (docs/GPU.md 12) */
    if(bad_io++ < 60) fprintf(lg, "IO %08x pc %08x %s\n", a, C->pc, C->pc >= text0 && C->pc < text1 ? SY[fidx[(C->pc - text0) >> 1]].name : "?");
    dummy[0] = dummy[1] = 0; return (u8 *)dummy;
}
static inline u8 *mem(u32 a, int wr) {
    if(__builtin_expect(ISRAM(a), 1)) { if((a >> 29) == 5) stall(cur + UNC, &st_d); else touch(a, wr); return ram + pa(a); }
    if(a >= 0xe0000000u && a < 0xe4000000u) { if(wr) stall(sqbusy[a >> 5 & 1], &st_sq); return (u8 *)sq + (a & 63); }
    stall(cur + UNC, &st_d);
    return io(a);
}
static jmp_buf *died;
static void die(const char *s) { if(died) { printf("  STOP %s pc %08x\n", s, C->pc); longjmp(*died, 1); } printf("STOP %s pc %08x %s pr %08x thread %d frame time %.1f\n", s, C->pc, C->pc >= text0 && C->pc < text1 ? SY[fidx[(C->pc - text0) >> 1]].name : "?", C->pr, C->id, now()); fprintf(lg, "STOP %s\n", s); for(int i = C->nc - 1; i >= 0; i--) printf("  from %s\n", SY[C->cs[i].f].name); fflush(lg); exit(1); }
#ifdef SH4_STRICT                       /* asm_test/sim.c: every access is looked at, functions can be run by themselves, FIPR and the like can be made as inexact as on the chip */
static u32 chk(u32 a, int n, int wr);
static void enter(u32 pc);
static u32 stop_pc; static u64 ins_limit = ~0ull; static u8 *ran; static u32 last_sq;
static double rough(double v, double size);
#else
#define chk(a, n, wr) (a)
#define rough(v, size) (v)
#endif
#define L8(a) (*(s8 *)mem(chk(a, 1, 0), 0))
#define L16(a) (*(s16 *)mem(chk(a, 2, 0), 0))
#define L32(a) (*(u32 *)mem(chk(a, 4, 0), 0))
#define S8(a, v) (*(u8 *)mem(chk(a, 1, 1), 1) = (u8)(v))
#define S16(a, v) (*(u16 *)mem(chk(a, 2, 1), 1) = (u16)(v))
#define S32(a, v) (*(u32 *)mem(chk(a, 4, 1), 1) = (u32)(v))
static u8 *H(u32 a) { return ram + pa(a); }                 /* for the hooks: no time */
#define H32(a) (*(u32 *)H(a))

/* TA stream */
static u8 ta[4 << 20]; static size_t tn; static int in_scene;
static void sqflush(u32 a) {
    int q = a >> 5 & 1; u64 b = cur > busfree ? cur : busfree;
    if(sqbusy[q ^ 1] > cur) { u64 w = sqbusy[q ^ 1]; if(w > b) b = w; }
    busfree = b + SQB; sqbusy[q] = b + SQB; n_sqf++;
#ifdef SH4_STRICT
    last_sq = a;
#endif
    if(in_scene && tn + 32 <= sizeof(ta)) { memcpy(ta + tn, sq + q * 8, 32); tn += 32; ta_now = (u32)(tn / 32 * 26); }
}

/* ---- statistics */
static u64 *fx_ex, *fx_in, *fx_calls, *fx_i, *fx_d, *fx_n;             /* per function, since the first counted frame */
typedef struct { u32 k; u64 n, cyc; } edge; static edge ED[1 << 16];          /* caller, called: calls and time */
static edge *edge_of(int a, int b) { u32 k = (u32)a << 16 | b, h = (k * 2654435761u) >> 16; if(!k) k = ~0u; while(ED[h].k && ED[h].k != k) h = (h + 1) & 65535; ED[h].k = k; return &ED[h]; }
static u32 dumps[64]; static int ndumps;
static int real, perf_on, wild; static double extra_ms = 0.25;
static u32 nflip; static double rd_start, rd_done, rd_done0, rd_flip, rd_flip0, fin_last, waited_us_; static u64 pre_at; static int vb_miss;      /* real=2: when the last picture began to be drawn, and came to the screen */
static int counting, frame_no, nframes = 1200, hz = 60, gpu_every = 20, dump_every, from_frame, warm = 60;
static FILE *fcsv, *dcsv; static double frame_us, frame_t; static u64 f_cyc0, f_ins0, f_i0, f_d0, f_dw0, f_sq0, f_io, io_cyc, f_im0, f_dm0, f_draw0, wait_cyc; static double steps_seen;
static u32 a_drive_step, a_main; static long nsteps; static u64 step_cyc, draw_at, draw_cyc, game_cyc;
static size_t brk_max; static u32 sbrk_now; static size_t vtop, vlimit, vbytes, vtop_max, stop_, stop_max;

/* ---- threads */
static thr *mainthr;
static thr *newthr(u32 pc, u32 sp, u32 size) { thr *t = &TH[nth]; memset(t, 0, sizeof(*t)); t->id = nth++; t->pc = pc; t->r[15] = sp; t->stkhi = sp; t->stklo = sp - size; t->minsp = sp; t->fpscr = 0x40000; t->sr = 0x40000000; t->pr = 0xdead0000; return t; }
static struct { u32 at; int v; thr *own; } KO[256]; static int nko;
static int ko(u32 at) { for(int i = 0; i < nko; i++) if(KO[i].at == at) return i; KO[nko].at = at; KO[nko].v = 0; KO[nko].own = NULL; return nko++; }
static int can_run(thr *t, double upto) {
    if(t->state == RUN) return 1;
    if(t->state == SLEEP) { if(t->wake <= upto) { if(now() < t->wake) base_us += t->wake - now(); t->state = RUN; return 1; } return 0; }
    if(t->state == WSEM) { int k = ko(t->wait); if(KO[k].v > 0) { KO[k].v--; t->state = RUN; return 1; } return 0; }
    if(t->state == WMUT) { int k = ko(t->wait); if(!KO[k].own) { KO[k].own = t; t->state = RUN; return 1; } return 0; }
    return 0;
}
static u64 sw_at, pre_cyc, tick_at; static int ticks_on, taken_off;                /* taken_off: the game did not wait, it was interrupted */
static void set_tick(void) { tick_at = cur + (u64)((10000.0 - fmod(now(), 10000.0)) * 200.0) + 1; }
static void sw(thr *t) { u32 cu = 0; if(C != mainthr) { io_cyc += cur - sw_at; if(taken_off) pre_cyc += cur - sw_at + 400; } if(t == mainthr) taken_off = 0; C = t; sw_at = cur; (void)cu; cur += (u64)(400 * HK); if(t == mainthr) set_tick(); fpfree = nextmin = cur; memset(ready, 0, sizeof(ready)); }
static int main_wait;                                       /* the game thread waits for the picture: others may run until frame end */
static void schedule(void) {                                /* C cannot go on */
    for(;;) {
        thr *best = NULL;
        for(int i = 0; i < nth; i++) if(&TH[i] != C && &TH[i] != mainthr && can_run(&TH[i], now())) { best = &TH[i]; break; }
        if(!best && can_run(mainthr, now())) best = mainthr;
        if(!best) for(int i = 0; i < nth; i++) if(can_run(&TH[i], now())) { best = &TH[i]; break; }
        if(best) { sw(best); return; }
        double w = 1e300; for(int i = 0; i < nth; i++) if(TH[i].state == SLEEP && TH[i].wake < w) w = TH[i].wake;
        if(w > 1e299) { for(int i = 0; i < nth; i++) printf("thread %d state %d wait %08x pc %08x\n", i, TH[i].state, TH[i].wait, TH[i].pc); die("deadlock"); }
        if(w > now()) base_us += w - now();
    }
}

/* ---- VRAM and sound RAM heap (first fit) */
typedef struct { struct { u32 at, n; int used; } b[8192]; int n; } heap;
static heap VH, SH;
static u32 hget(heap *h, u32 n) { for(int i = 0; i < h->n; i++) if(!h->b[i].used && h->b[i].n >= n) { if(h->b[i].n > n) { memmove(h->b + i + 2, h->b + i + 1, (h->n - i - 1) * sizeof(h->b[0])); h->b[i + 1].at = h->b[i].at + n; h->b[i + 1].n = h->b[i].n - n; h->b[i + 1].used = 0; h->b[i].n = n; h->n++; } h->b[i].used = 1; return h->b[i].at; } return ~0u; }
static u32 hput(heap *h, u32 at) { for(int i = 0; i < h->n; i++) if(h->b[i].at == at && h->b[i].used) { u32 n = h->b[i].n; h->b[i].used = 0; if(i + 1 < h->n && !h->b[i + 1].used) { h->b[i].n += h->b[i + 1].n; memmove(h->b + i + 1, h->b + i + 2, (h->n - i - 2) * sizeof(h->b[0])); h->n--; } if(i && !h->b[i - 1].used) { h->b[i - 1].n += h->b[i].n; memmove(h->b + i, h->b + i + 1, (h->n - i - 1) * sizeof(h->b[0])); h->n--; } return n; } return 0; }

static struct { int on; double t0; u32 freq, end, loop; } CH[64];
static double seek_s = 0.15, rate_bs = 1e6;
static char fnames[32][24];
static int files_open;

static void write_dump(void) {
    char b[600]; snprintf(b, 600, "%s_%05d.ta", prefix, frame_no); FILE *f = fopen(b, "wb"); fwrite(ta, 1, tn, f); fclose(f);
    snprintf(b, 600, "%s_%05d.vram", prefix, frame_no); f = fopen(b, "wb"); fwrite(vram, 1, sizeof(vram), f); fclose(f);
}
static int spots_every; static float *gpus; static int ngpus;
static void write_spot(int spot, int way) {
    char b[600]; snprintf(b, 600, "%s_%02d_%02d_%05d.ta", prefix, spot, way, frame_no); FILE *f = fopen(b, "wb"); fwrite(ta, 1, tn, f); fclose(f);
    snprintf(b, 600, "%s_%02d_%02d_%05d.vram", prefix, spot, way, frame_no); f = fopen(b, "wb"); fwrite(vram, 1, sizeof(vram), f); fclose(f);
}
static double hotms; static u64 *hx, *hp, *pcf; static int nhot;
static void finish(const char *why) {
    if(hotms > 0 && nhot) { char q[600]; snprintf(q, 600, "%s.hot.csv", prefix); FILE *o = fopen(q, "w"); fprintf(o, "function,ms_per_hot_frame %d\n", nhot); for(int i = 0; i < nsy; i++) if(hx[i]) fprintf(o, "%s,%.5f\n", SY[i].name + 1, hx[i] / 2e5 / nhot); fclose(o); snprintf(q, 600, "%s.pc.csv", prefix); o = fopen(q, "w"); for(u32 i = 0; i < (text1 - text0) >> 1; i++) if(hx[nsy + i]) fprintf(o, "%08x,%.6f\n", text0 + i * 2, hx[nsy + i] / 2e5 / nhot); fclose(o); }
    char b[600]; snprintf(b, 600, "%s.func.csv", prefix); FILE *f = fopen(b, "w"); int n = frame_no - from_frame - warm; if(n < 1) n = 1;
    fprintf(f, "function,ms_self,ms_total,calls,ins,ifetch_ms,data_ms\n");
    for(int i = 0; i < nsy; i++) if(fx_ex[i] || fx_in[i]) fprintf(f, "%s,%.5f,%.5f,%.2f,%.0f,%.5f,%.5f\n", SY[i].name + (SY[i].name[0] == '_'), fx_ex[i] / 2e5 / n, fx_in[i] / 2e5 / n, (double)fx_calls[i] / n, (double)fx_n[i] / n, fx_i[i] / 2e5 / n, fx_d[i] / 2e5 / n);
    fclose(f);
    snprintf(b, 600, "%s.edge.csv", prefix); f = fopen(b, "w"); fprintf(f, "caller,called,calls,ms\n");
    for(int i = 0; i < 65536; i++) if(ED[i].k && ED[i].k != ~0u) fprintf(f, "%s,%s,%.2f,%.5f\n", SY[ED[i].k >> 16].name + 1, SY[ED[i].k & 65535].name + 1, (double)ED[i].n / n, ED[i].cyc / 2e5 / n);
    fclose(f);
    if(conf) {
        snprintf(b, 600, "%s.conf.csv", prefix); f = fopen(b, "w"); fprintf(f, "missed,thrown_out_by,per_frame\n");
        for(int i = 0; i < 1 << 20; i++) if(conf[i].n > (u32)n / 2) fprintf(f, "%08x,%08x,%.1f\n", 0x80000000u | conf[i].a << 5, 0x80000000u | conf[i].b << 5, (double)conf[i].n / n);
        fclose(f);
    }
    u32 bss_end = data_of("_end"); if(!bss_end) bss_end = end_sym;
    printf("END %s: frames %d, heap top %zu, static end %08x (%u bytes from 8c000000), VRAM used max %zu of %zu, sound RAM max %zu", why, frame_no, brk_max, bss_end, bss_end - 0x8c000000u, vtop_max, vlimit, stop_max);
    for(int i = 0; i < nth; i++) printf(", stack %d: %u of %u", i, TH[i].stkhi - TH[i].minsp, TH[i].stkhi - TH[i].stklo);
    printf("\n"); fclose(fcsv); fclose(dcsv); fclose(lg); exit(0);
}

/* ---- hooks */
#define A0 C->r[4]
#define A1 C->r[5]
#define A2 C->r[6]
#define RET(v) C->r[0] = (u32)(v)
static void cost(double cyc) { u64 c = (u64)(cyc * HK); cur += c; n_hook += c; slot2 = 1; if(nextmin < cur) nextmin = cur; }
static char *str(u32 a) { return (char *)H(a); }
typedef void (*hookf)(void);
static void ret64(u64 v) { C->r[0] = (u32)v; C->r[1] = v >> 32; }

static void h_zero(void) { RET(0); cost(20); }
static void h_minus(void) { RET((u32)-1); }
static void h_one(void) { RET(1); cost(20); }
static void h_m1(void) { RET(-1); cost(20); }
static void h_abort(void) { die("abort/assert/exit"); }
static void h_us(void) { ret64((u64)now()); cost(120); }
static void h_ms(void) { ret64((u64)(now() / 1000)); cost(120); }
static void h_ns(void) { ret64((u64)(now() * 1000)); cost(120); }
static void h_sleep(void) { C->state = SLEEP; C->wake = now() + 1000.0 * (A0 < 10 ? 10 : A0); cost(800); schedule(); }     /* KallistiOS wakes on a 100 Hz tick */
static void h_pass(void) { C->state = SLEEP; C->wake = now() + 1; schedule(); }
static void h_seminit(void) { KO[ko(A0)].v = A1; RET(0); }
static void h_semwait(void) { int k = ko(A0); cost(100); RET(0); if(KO[k].v > 0) { KO[k].v--; return; } C->state = WSEM; C->wait = A0; schedule(); }
static void h_semsig(void) { KO[ko(A0)].v++; RET(0); cost(150); }
static void h_mlock(void) { int k = ko(A0); cost(60); RET(0); if(!KO[k].own || KO[k].own == C) { KO[k].own = C; return; } C->state = WMUT; C->wait = A0; schedule(); }
static void h_mtry(void) { int k = ko(A0); cost(60); if(!KO[k].own || KO[k].own == C) { KO[k].own = C; RET(0); } else RET(-1); }
static void h_munlock(void) { KO[ko(A0)].own = NULL; RET(0); cost(60); }
static u32 a_memalign;
static u32 stk_low = 0x8cfe8000u;                       /* the stacks of the threads lie above the heap (KallistiOS takes 32 KB each from it): it must end below them */
static void h_thd(void) { u32 sp = stk_low; stk_low -= 0x8000u; if(sbrk_now > stk_low) die("no room for the stack of a thread"); thr *t = newthr(A1, sp, 32768); t->r[4] = A2; t->state = RUN; RET(sp + 64); cost(3000); }
static void h_sbrk(void) { u32 o = sbrk_now; sbrk_now += (A0 + 3) & ~3u; if(sbrk_now > stk_low) { fprintf(lg, "HEAP FULL %08x\n", sbrk_now); printf("HEAP FULL\n"); sbrk_now = o; RET(-1); return; } if(sbrk_now - 0x8c000000u > brk_max) brk_max = sbrk_now - 0x8c000000u; RET(o); }
static void h_open(void) {
    char b[600], *s = strrchr(str(A0), '/'); s = s ? s + 1 : str(A0); cost(20000);
    if(strncmp(str(A0), "/cd/", 4)) { RET(-1); return; }
    if(!strcmp(s, "start.txt")) { int p[2]; if(pipe(p)) die("pipe"); close(p[1]); int f = p[0]; snprintf(fnames[f & 31], 24, "%s", s); RET(f); return; }
    snprintf(b, 600, "%s/%s", data, s); int f = open(b, O_RDONLY); if(f < 0) fprintf(lg, "no file %s\n", s); else snprintf(fnames[f & 31], 24, "%s", s); if(f >= 32) die("files"); RET(f);
    if(f >= 0) fprintf(dcsv, "%.0f,%d,open,%s,0,0\n", now(), C->id, s);
}
static void h_close(void) { close(A0); RET(0); cost(500); }
static void h_seek(void) { RET(lseek(A0, (s32)A1, A2)); cost(200); }
static void h_total(void) { off_t c = lseek(A0, 0, 1), e = lseek(A0, 0, 2); lseek(A0, c, 0); RET(e); cost(100); }
static void h_read(void) {
    if(!strcmp(fnames[A0 & 31], "start.txt")) { u32 n = strlen(start_txt); if(n > A2) n = A2; memcpy(H(A1), start_txt, n); RET(n); return; }
    off_t o = lseek(A0, 0, 1); ssize_t n = read(A0, H(A1), A2); RET(n);
    fprintf(dcsv, "%.0f,%d,read,%s,%ld,%zd\n", now(), C->id, fnames[A0 & 31], (long)o, n);
    for(u32 a = A1 & ~31u; a < A1 + A2; a += 32) if(dtag[a >> 5 & 511] == (a >> 5 & 0xffffff)) dtag[a >> 5 & 511] = ~0u;
    cost(4000 + A2 / 32 * 2);                               /* command, interrupts, cache invalidation; the data comes by DMA */
    C->state = SLEEP; C->wake = now() + (seek_s + (double)A2 / rate_bs) * 1e6; schedule();
}
static void h_write(void) { static char l[4096]; static int n; for(u32 i = 0; i < A2; i++) { char c = str(A1)[i]; if(n < 4090) l[n++] = c; if(c == '\n') { l[n] = 0; fprintf(lg, "[%d %.2fs] %s", frame_no, now() / 1e6, l); n = 0; } } RET(A2); cost(200); }
static void h_pvrinit(void) {
    u32 p = A0; size_t opb = 0; for(int i = 0; i < 5; i++) opb += H32(p + i * 4) * 4 * 300; vbytes = H32(p + 20);
    vlimit = (8 << 20) - 2 * 640 * 480 * 2 - 2 * vbytes - 2 * opb * (1 + H32(p + 36)) - 2 * 4 * (18 + 1800); vlimit &= ~31ul; VH.n = 1; VH.b[0].at = 0; VH.b[0].n = vlimit; RET(0);
    fprintf(lg, "PVR vertex buffer %zu, bins %zu, spare bins %d, textures %zu\n", vbytes, opb, H32(p + 36), vlimit);
}
static void h_vget(void) { u32 n = (A0 + 31) & ~31u, a = hget(&VH, n); cost(800); if(a == ~0u) { fprintf(lg, "VRAM FULL %u\n", n); RET(0); return; } vtop += n; if(vtop > vtop_max) vtop_max = vtop; RET(0xa4000000u + (8 << 20) - vlimit + a); }
static void h_vput(void) { vtop -= hput(&VH, A0 - 0xa4000000u - ((8 << 20) - vlimit)); cost(800); }
static void h_vfree(void) { RET(vlimit - vtop); cost(2000); }
static void h_txr(void) { u32 d = A1 & 0x7fffff; if(d + A2 <= sizeof(vram)) memcpy(vram + d, H(A0), A2); cost(300 + A2 / 32 * 30.0); }  /* store queues: read 20 + write 9..10 per 32 bytes */
static void h_scene(void) { in_scene = 1; tn = 0; cost(200 + (real == 1 ? 300000 : real ? extra_ms * 2e5 : 0)); draw_at = cur; }
static void h_list(void) { cost(300); RET(0); }
static void h_listend(void) { cost(400); RET(0); }
static void h_drinit(void) { H32(A0) = 0; cost(60); }
static pm_result gr;
static void h_stats(void) { memset(H(A0), 0, 56); double ms_ = gpus && frame_no > 0 && frame_no <= ngpus && gpus[frame_no - 1] > 0 ? gpus[frame_no - 1] : gr.ms[1]; u64 t = (u64)(ms_ * 1e6); memcpy(H(A0 + 16), &t, 8); if(real == 2) { const double t = now(); H32(A0 + 32) = nflip - (rd_flip > t) - (rd_flip0 > t); H32(A0 + 36) = (u32)(t * hz / 1e6); } RET(0); cost(200); }   /* the time of the last picture that was calculated (gpu=N) */
/* (see above) hot=MS: functions and instructions of the frames longer than that -> .hot.csv, .pc.csv */
static int leg = -1, want_hash; static u32 m_spot;
static const char *places_fn;
static void places(void) {                          /* over the tables of measure_data.h: M_LEG 10 bytes a leg, the number of places in the ninth; M_SPOT 28 bytes, x y z dx dz first; M_HOLD begins with the number of a place */
    u32 l = data_of("_M_LEG"), s = data_of("_M_SPOT"), h = data_of("_M_HOLD"); int first = 0, n = 0; FILE *f = fopen(places_fn, "r"); float v[5]; if(!l || !s || !h || !f || leg < 0) die("places=");
    for(int i = 0; i < leg; i++) first += *(u8 *)H(l + 10 * i + 8);
    while(first + n < 30 && fscanf(f, "%f %f %f %f %f", v, v + 1, v + 2, v + 3, v + 4) == 5) { memcpy(H(s + 28 * (first + n)), v, 20); n++; }
    fclose(f); *(u8 *)H(l + 10 * leg + 8) = n; for(int i = 0; i < 4; i++) H32(h + 80 * i) = ~0u;
}
#ifndef LEG_FROM
#define LEG_FROM 100                                /* pictures before the first place at the earliest. Programs up to the 15th set: 300 (248 pictures of isp_test()) */
#endif
static void leg_print(void) {                       /* m_got of diag.c, 28 bytes a place: n, late, cpumax, gpumax, err, cpu, gpu. The program itself prints it only after its last leg */
    u32 g = data_of("_m_got"), l = data_of("_M_LEG"); int first = 0; if(!g || !l) return;
    for(int i = 0; i < leg; i++) first += *(u8 *)H(l + 10 * i + 8);
    for(int i = first, e = first + *(u8 *)H(l + 10 * leg + 8); i < e; i++) { u32 *q = (u32 *)H(g + 28 * i); if(q[0]) printf("MEAS spot %d cpu %u max %u gpu %u max %u late %u of %u\n", i, q[5] / q[0], q[2], q[6] / q[0], q[3], q[1], q[0]); }
}
static void leg_frame(void) {                       /* legs=, trace=, hash=: at the end of a picture */
    int k = m_spot && frame_no > LEG_FROM ? (int)H32(m_spot) : -1; static int seen[64];
    if(want_hash) { static FILE *f; if(!f) { char b[600]; snprintf(b, 600, "%s.hash", prefix); f = fopen(b, "w"); } u64 h = 1469598103934665603ull; for(size_t i = 0; i < tn; i += 4) h = (h ^ *(u32 *)(ta + i)) * 1099511628211ull; fprintf(f, "%d %d %016llx %zu\n", frame_no, k, (unsigned long long)h, tn); }
    if(tr_i) { u32 z = 0; tr_on = k >= 0 && k < 64 && (seen[k]++ == 25 || seen[k] == 71); if(tr_on) { fwrite(&z, 4, 1, tr_i); fwrite(&z, 4, 1, tr_d); tr_li = tr_ld = 0; tr_end = end_sym & 0xffffff; } }
    if(leg >= 0 && frame_no > LEG_FROM && ((s32)H32(data_of("_t_now")) >= 0 || H32(data_of("_m_now")) != (u32)leg)) { leg_print(); finish("leg"); }
}
static void h_finish(void) {
    in_scene = 0; cost(1200); RET(0);
    if(tiles) { static u32 a; if(!a) a = data_of("_m_spot"); tile_load(ta, tn, frame_no, now() / 1e6); fprintf(tiles, "  %d\n", a ? (int)H32(a) : -1); }
    static double game0 = -1;
    u64 total = cur - f_cyc0 - io_cyc + pre_cyc;                      /* io_cyc: other threads */
    draw_cyc = cur - draw_at;
    int g = gpu_every && frame_no >= from_frame && frame_no % gpu_every == 0;
    if(g) pm_run(ta, tn, vram, &gr, NULL);
    if(dump_every && frame_no >= from_frame && frame_no % dump_every == 0) write_dump(); for(int i = 0; i < ndumps; i++) if(dumps[i] == (u32)frame_no) write_dump();
    static u32 a_spot, a_now, a_leg, a_at, a_bat; if(spots_every && !a_spot) { a_spot = data_of("_m_spot"); a_now = data_of("_t_now"); a_leg = data_of("_t_leg"); a_at = data_of("_t_at"); a_bat = data_of("_b_at"); if(!a_spot || !a_now || !a_leg || !a_at) die("no measuring run in this program"); }
    int sp = -1, wy = -1; if(spots_every) { sp = (int)H32(a_spot); wy = (int)H32(a_now); if(sp < 0 && wy >= 0) sp = 100 + (int)H32(a_leg); if(frame_no < 300) sp = wy = -1; if(sp >= 0 && g && frame_no % spots_every == 0) write_spot(sp, wy < 0 ? 0 : wy); }
    u32 e = data_of("_eye"), car = data_of("_car_now");
    if(g || 1) {
        fprintf(fcsv, "%d,%.0f,%.4f,%.4f,%.4f,%.4f,%ld,%llu,%.4f,%.4f,%.4f,%.4f,%llu,%llu,%zu,%.0f,%.0f,%.0f", frame_no, now(), total / 2e5, draw_cyc / 2e5, step_cyc / 2e5, io_cyc / 2e5, nsteps, (unsigned long long)(n_ins - f_ins0), (st_i - f_i0) / 2e5, (st_d - f_d0) / 2e5, (st_dw - f_dw0) / 2e5, (st_sq - f_sq0) / 2e5, (unsigned long long)(n_im - f_im0), (unsigned long long)(n_dm - f_dm0), tn, e ? *(float *)H(e) : 0, e ? *(float *)H(e + 4) : 0, e ? *(float *)H(e + 8) : 0);
        if(g) { fprintf(fcsv, ",%.3f,%.3f,%.3f", gr.ms[0], gr.ms[1], gr.ms[2]); for(int i = 0; i < 8; i++) fprintf(fcsv, ",%.3f", gr.part[1][i]); fprintf(fcsv, ",%zu,%d,%d,%d,%d,%ld,%ld,%ld,%d,%d,%d,%d,%d,%d", gr.param_bytes, gr.opb_max[0], gr.opb_max[1], gr.opb_max[2], gr.opb_extra, gr.px_op_layers, gr.px_pt, gr.px_tr, gr.tris, gr.tris_cull, gr.nhead, gr.max_pt, gr.max_tr, gr.tr_tile_max); }
        if(spots_every) fprintf(fcsv, ",%d,%d", sp, wy);
        if(ticks_on) fprintf(fcsv, ",%.3f", pre_cyc / 2e5);
        if(real == 2) {
            const double P = 1e6 / hz, t = now(); double b = t > rd_flip ? t : rd_flip, f = ceil((b + gr.ms[1] * 1e3) / P) * P;
            vb_miss = rd_flip > 0 ? (int)((f - rd_flip) / P + 0.5) - 1 : 0;
            fprintf(fcsv, ",%.3f,%.3f,%.3f,%d", (pre_at - f_cyc0) / 2e5, waited_us_ * 1e-3, (t - fin_last) * 1e-3, vb_miss);
            rd_done0 = rd_done; rd_start = b; rd_done = b + gr.ms[1] * 1e3; rd_flip0 = rd_flip; rd_flip = f; nflip++; fin_last = t; waited_us_ = 0;
        }
        fprintf(fcsv, "\n");
        if(hotms > 0) { if(frame_no > from_frame + warm) { int h = total / 2e5 > hotms; nhot += h; for(int i = 0; i < nsy; i++) { if(h) hx[i] += fx_ex[i] - hp[i]; } for(u32 i = 0; h && i < (text1 - text0) >> 1; i++) hx[nsy + i] += pcf[i]; } memcpy(hp, fx_ex, nsy * 8); memset(pcf, 0, ((text1 - text0) >> 1) * 8); }
    }
    if(perf_on) { static u64 *was; static FILE *f; static float *row; if(!f) { char q[600]; snprintf(q, 600, "%s.fx.txt", prefix); f = fopen(q, "w"); for(int i = 0; i < nsy; i++) fprintf(f, "%s\n", SY[i].name + (SY[i].name[0] == '_')); fclose(f); snprintf(q, 600, "%s.fx", prefix); f = fopen(q, "wb"); was = calloc(nsy, 8); row = calloc(nsy, 4); }
        for(int i = 0; i < nsy; i++) { row[i] = fx_ex[i] < was[i] ? 0 : (fx_ex[i] - was[i]) / 2e5; was[i] = fx_ex[i]; } fwrite(row, 4, nsy, f); }
    leg_frame();
    if(++frame_no >= nframes) finish("done");
    if(frame_no == from_frame + warm) { if(hp) memset(hp, 0, nsy * 8); memset(fx_ex, 0, nsy * 8); memset(fx_in, 0, nsy * 8); memset(fx_calls, 0, nsy * 8); memset(fx_i, 0, nsy * 8); memset(fx_d, 0, nsy * 8); memset(fx_n, 0, nsy * 8); memset(ED, 0, sizeof(ED)); }
    double per = 1e6 / hz;
    if(real == 1) { double w = total / 2e5 > gr.ms[1] ? total / 2e5 : gr.ms[1]; per = 1e6 / hz * (w > 1e3 / hz ? ceil(w * hz / 1000) : 1); }
    if(real == 2) goto next;
    frame_t += per; if(now() > frame_t + 2.5e5 || now() < frame_t - 2.5e5) frame_t = now(); while(frame_t < now()) frame_t += 1e6 / hz; base_us += frame_t - now();      /* a late picture waits for the next one of the screen: the clock never goes back (it did after every loading, and the game then owed six steps) */
next:
    f_cyc0 = cur; f_ins0 = n_ins; f_i0 = st_i; f_d0 = st_d; f_dw0 = st_dw; f_sq0 = st_sq; io_cyc = 0; pre_cyc = 0; f_im0 = n_im; f_dm0 = n_dm; nsteps = 0; step_cyc = 0; set_tick();
    (void)game0;
}
static void h_waitready(void) {                             /* the disc thread works while the game waits for the PVR */
    RET(0); cost(200); pre_at = cur - io_cyc + pre_cyc;
    if(real == 2) { const double t = now(); if(t < rd_start) { waited_us_ += rd_start - t; C->state = SLEEP; C->wake = rd_start; schedule(); } return; }
    for(int i = 1; i < nth; i++) if(can_run(&TH[i], now())) { C->state = SLEEP; C->wake = 0; sw(&TH[i]); return; }       /* only what is ready: the drive works beside the game, its time is not the time of the picture */
}
static int drawing(void) { const double t = now(); return real == 2 && (t < rd_done0 || (t >= rd_start && t < rd_done)); }
static void h_rdone(void) {                                 /* pvr_wait_render_done(): the interrupt at the end of the drawing starts no thread, the game goes on with the next tick, every 10 ms */
    RET(0); cost(200); const double t = now(); const double e = ceil((t < rd_done0 ? rd_done0 : rd_done) / 1e4) * 1e4; if(!drawing()) return;
    waited_us_ += e - t; C->state = SLEEP; C->wake = e; schedule();
}
static void h_check(void) { RET(real == 2 && now() < rd_start ? -1 : 0); cost(20); }
static void h_drawing(void) { RET(drawing()); cost(20); }
static void h_sget(void) { u32 n = (A0 + 31) & ~31u, a = hget(&SH, n); cost(500); if(a == ~0u) { fprintf(lg, "SOUND RAM FULL %u\n", n); RET(0); return; } stop_ += n; if(stop_ > stop_max) stop_max = stop_; RET(0x31000 + a); }
static void h_sput(void) { stop_ -= hput(&SH, A0 - 0x31000); cost(500); }
static void h_sfree(void) { RET((2 << 20) - 0x31000 - stop_); }
static void h_challoc(void) { static int n; RET(n++); }
static void h_spu(void) { cost(1000 + A2 / 32 * 304.0); RET(0); }                               /* 102.3 us for 2 KB, measured (docs/CONSOLE13.md); 200 before */
static long ncmd;
static void h_aica(void) {
    u32 *w = (u32 *)H(A0), id = w[3], *c = w + 8, op = c[0] & 15; RET(0); cost(2000); ncmd++;    /* about 25 words written and 5 read over G2: 10 us, assumption */
    if(op == 1 && c[0] & 0x200000) { for(int i = 0; i < 32; i++) if(id >> i & 1) CH[i].on = 1, CH[i].t0 = now(); return; }
    if(id >= 64) return;
    if(op == 1) { CH[id].freq = c[7]; CH[id].end = c[6] ? c[6] : c[3]; CH[id].loop = c[4]; CH[id].t0 = now(); CH[id].on = !(c[0] & 0x100000); }
    if(op == 2) CH[id].on = 0;
}
static void h_pos(void) { u32 c = A0 & 63; cost(300); if(!CH[c].on || !CH[c].end) { RET(0); return; } double p = (now() - CH[c].t0) * 1e-6 * CH[c].freq; RET((u32)fmod(p, CH[c].end)); }
static void h_note(void) { cost(100); }
static void h_dog(void) { cost(100); if(leg > 0 && H32(data_of("_m_state")) == 1 && H32(data_of("_m_now")) == ~0u) H32(data_of("_m_now")) = leg - 1; }      /* legs=: the run begins with the leg before */
static u32 fake_reent[8];
static struct { const char *n; hookf f; } HOOK[] = {
    { "_ra_init", h_note }, { "_cond_broadcast", h_zero }, { "_exit", h_abort }, { "_abort", h_abort }, { "_arch_exit", h_abort }, { "_arch_panic", h_abort }, { "___assert", h_abort }, { "_arch_abort", h_abort },
    { "_timer_us_gettime64", h_us }, { "_timer_ms_gettime64", h_ms }, { "_timer_ns_gettime64", h_ns }, { "___wrap_timer_us_gettime64", h_us }, { "___wrap_timer_ms_gettime64", h_ms }, { "___wrap_timer_ns_gettime64", h_ns },
    { "_thd_sleep", h_sleep }, { "_thd_pass", h_pass }, { "_thd_create", h_thd }, { "_sem_init", h_seminit }, { "_sem_wait", h_semwait }, { "_sem_signal", h_semsig },
    { "_mutex_lock", h_mlock }, { "_mutex_trylock", h_mtry }, { "_mutex_unlock", h_munlock }, { "_mutex_lock_irqsafe", h_mlock }, { "_mm_sbrk", h_sbrk }, { "__sbrk_r", NULL },
    { "_fs_open", h_open }, { "_fs_close", h_close }, { "_fs_seek", h_seek }, { "_fs_total", h_total }, { "_fs_read", h_read }, { "_fs_write", h_write }, { "__write_r", NULL },
    { "_pvr_init", h_pvrinit }, { "_pvr_mem_malloc", h_vget }, { "_pvr_mem_free", h_vput }, { "_pvr_mem_available", h_vfree }, { "_pvr_txr_load", h_txr }, { "_pvr_set_bg_color", h_note }, { "_pvr_set_zclip", h_note },
    { "_pvr_scene_begin", h_scene }, { "_pvr_list_begin", h_list }, { "_pvr_list_finish", h_listend }, { "_pvr_dr_init", h_drinit }, { "_pvr_dr_finish", h_note }, { "_pvr_scene_finish", h_finish }, { "_pvr_wait_ready", h_waitready }, { "_pvr_wait_render_done", h_rdone }, { "_pvr_check_ready", h_check }, { "_gpu_drawing", h_drawing }, { "_pvr_get_stats", h_stats },
    { "_snd_init", h_zero }, { "_snd_sfx_chn_alloc", h_challoc }, { "_snd_sfx_chn_free", h_note }, { "_snd_mem_malloc", h_sget }, { "_snd_mem_free", h_sput }, { "_snd_mem_available", h_sfree }, { "_spu_memload_sq", h_spu }, { "_spu_memload", h_spu },
    { "_snd_sh4_to_aica", h_aica }, { "_snd_sh4_to_aica_start", h_note }, { "_snd_sh4_to_aica_stop", h_note }, { "_snd_get_pos", h_pos },
    { "_bfont_draw_str_ex", h_zero }, { "_maple_enum_type", h_zero }, { "_maple_enum_dev", h_zero }, { "_maple_dev_status", h_zero }, { "_disc_init", h_note }, { "_flashrom_get_syscfg", h_minus }, { "_flashrom_get_block", h_minus }, { "_flashrom_get_region", h_minus }, { "_flashrom_info", h_minus }, { "_flashrom_read", h_minus }, { "___wrap_maple_dev_status", h_zero }, { "_crash_init", h_note }, { "_crash_watchdog", h_dog }, { "_crash_stage", h_note },
    { "_asic_evt_set_handler", h_zero }, { "_asic_evt_enable", h_note }, { "_vid_waitvbl", h_note }, { "_movie_play", h_zero }, { "___newlib_lock_acquire_recursive", h_zero }, { "___newlib_lock_release_recursive", h_zero }, { "___newlib_lock_acquire", h_zero }, { "___newlib_lock_release", h_zero } };
#define NHOOK (int)(sizeof(HOOK) / sizeof(HOOK[0]))

static inline float ff(u32 x) { union { u32 i; float f; } u; u.i = x; return u.f; }
static inline double getd(int n) { union { u64 i; double d; } u; u.i = (u64)C->fi[(n & 15)] << 32 | C->fi[(n & 15) + 1]; return u.d; }
static inline void setd(int n, double v) { union { u64 i; double d; } u; u.d = v; C->fi[n & 15] = u.i >> 32; C->fi[(n & 15) + 1] = (u32)u.i; }

static int stop_ret; static u64 hist_pairs;
/* issues one instruction: returns after `cur` = its cycle */
static inline void issue(const ins *i) {
    u64 t = cur; int second = 0;
    if(!slot2 && i->grp != CO && pgrp != CO && (i->grp != pgrp || i->grp == MT) && nextmin <= cur) second = 1; else t = cur + 1;
    if(t < nextmin) t = nextmin;
    u64 s = i->src, w = t;
    while(s) { int b = __builtin_ctzll(s); s &= s - 1; if(ready[b] > w) w = ready[b]; }
    if(i->grp == FE && fpfree > w) w = fpfree;
    if(w > t) st_use += w - t;
    if(w > cur) second = 0;
    cur = w; slot2 = second; pgrp = i->grp; if(second) hist_pairs++;
    if(i->grp == CO) { nextmin = cur + i->rate; slot2 = 1; }
    if(i->grp == FE) fpfree = cur + i->lock;
}
static inline void done(const ins *i) { u64 s = i->dst; while(s) { int b = __builtin_ctzll(s); s &= s - 1; ready[b] = cur + i->lat; } }

static void exec(const ins *i, u32 w, u32 pc, u32 *npc);
#define SZ (C->fpscr >> 20 & 1)
#define PRD (C->fpscr >> 19 & 1)
static void fswap(void) { u32 t[16]; memcpy(t, C->fi, 64); memcpy(C->fi, C->fi + 16, 64); memcpy(C->fi + 16, t, 64); }
static void set_fpscr(u32 v) { if((v ^ C->fpscr) >> 21 & 1) fswap(); C->fpscr = v & 0x3fffff; }
/* ---- interrupts. In every picture, all while the game computes: two ticks of the timer, vertical blank, answer of the controllers, end of a disc command, four list and picture
 * events of the graphics chip, two turns of the disc thread that asks whether its command is done. What they run is fetched from its real addresses, 1.5 cycles an instruction; 24 lines
 * of data, 16 slow registers (100 cycles each) and the BIOS calls (4000 each) are assumptions. 0.25 to 0.5 ms a picture */
static int irq_on; static u32 q_a[6][40], q_e[6][40]; static int q_n[6], q_i; static u64 q_f0 = ~0ull;
#define Q_IN "_irq_save_regs _irq_handle_exception _irq_force_return "
static const char *Q[6] = {
    Q_IN "_timer_ms_handler _thd_timer_hnd _thd_schedule _thd_schedule_next _genwait_check_timeouts _timer_primary_wakeup _timer_ms_gettime64 ___wrap_timer_ms_gettime64 _irq_set_context",
    Q_IN "_handler_irq9 _pvr_int_handler _pvr_sync_stats _pvr_sync_reg_buffer ___wrap_pvr_sync_reg_buffer _genwait_wake_all _genwait_wake_cnt _genwait_wake_thd _timer_ns_gettime64 ___wrap_timer_ns_gettime64",
    Q_IN "_handler_irq9 _vblank_handler _pvr_vblank_handler _pvr_sync_stats _pvr_sync_view _genwait_wake_all _genwait_wake_cnt _maple_vbl_irq_hnd _maple_frame_lock _maple_frame_init _maple_queue_frame _maple_driver_foreach _cont_periodic _cont_poll _maple_queue_flush _maple_dma_start _cdrom_vblank _cdrom_get_status ___wrap_cdrom_get_status _mutex_lock_irqsafe _mutex_unlock _on_vblank",
    Q_IN "_handler_irq9 ___wrap_maple_dma_irq_hnd _maple_dma_irq_hnd _maple_queue_remove _cont_reply _maple_frame_unlock _vbl_autodet_callback _maple_enum_dev _pads_taps _maple_frame_lock _maple_frame_init _maple_queue_frame",
    Q_IN "_handler_irq9 _g1_dma_irq_hnd _g1_dma_done _sem_signal _genwait_wake_cnt _genwait_wake_thd _thd_schedule _thd_schedule_next _irq_set_context",
    Q_IN "_thd_pass _thd_schedule _thd_schedule_next _genwait_check_timeouts _irq_set_context _cdrom_poll _cdrom_check_cmd_done _timer_ms_gettime64 ___wrap_timer_ms_gettime64 _cdrom_exec_cmd_timed" };
static const struct { int at, q, bios; } QF[] = { { 100, 2, 3 }, { 350, 3, 0 }, { 600, 0, 0 }, { 700, 5, 2 }, { 1000, 1, 0 }, { 1300, 4, 1 }, { 1500, 1, 0 }, { 1700, 1, 0 }, { 1900, 1, 0 }, { 2100, 0, 0 }, { 2200, 5, 2 } };      /* 1000 cycles after the start of the picture */
static void q_run(int k, int bios) {
    u64 i0 = st_i, d0 = st_d, w0 = st_dw; int l = 0;
    if(!q_n[k]) { char b[1200], *t; snprintf(b, sizeof(b), "%s", Q[k]); for(t = strtok(b, " "); t; t = strtok(NULL, " ")) for(int i = 0; i < nsy; i++) if(!strcmp(SY[i].name, t)) { u32 a = SY[i].at, e = i + 1 < nsy ? SY[i + 1].at : a + 64; q_a[k][q_n[k]] = a; q_e[k][q_n[k]++] = e - a > 900 ? a + 900 : e; } }
    for(int j = 0; j < q_n[k]; j++) for(u32 a = q_a[k][j], e = q_e[k][j]; a < e; a += 32) { fetch(a); cost((e - a < 32 ? e - a : 32) / 2 * 1.5 / HK); if(l < 24) { touch(0x8c0f0000u + k * 0x1240u + l * 32, l & 1); l++; } }
    cost(16 * 100 + bios * 4000); st_i = i0; st_d = d0; st_dw = w0;
}
static void q_check(void) {
    if(q_f0 != f_cyc0) { q_f0 = f_cyc0; q_i = 0; }
    while(q_i < (int)(sizeof(QF) / sizeof(*QF)) && cur - f_cyc0 > QF[q_i].at * 1000ull) { q_run(QF[q_i].q, QF[q_i].bios); q_i++; }
}
static void push(u32 target, u32 ret) { if(irq_on && C == mainthr) q_check(); if(C->nc < 256) { int f = target >= text0 && target < text1 ? fidx[(target - text0) >> 1] : 0; C->cs[C->nc].f = f; C->cs[C->nc].ret = ret; C->cs[C->nc++].at = cur - (C == mainthr ? io_cyc : 0); fx_calls[f]++; } }
static void pop(u32 to) { while(C->nc > 0) { int k = --C->nc; int f = C->cs[k].f; u64 d = cur - (C == mainthr ? io_cyc : 0) - C->cs[k].at; fx_in[f] += d; { edge *e = edge_of(k ? C->cs[k - 1].f : 0, f); e->n++; e->cyc += d; } if(SY[f].at == a_drive_step) { nsteps++; step_cyc += d; } if(C->cs[k].ret == to) return; } }

static void run(void) {
    for(;;) {
        if(__builtin_expect(ticks_on && C == mainthr && cur >= tick_at, 0)) {       /* the tick: whoever waits for the processor gets it */
            double n = now(); set_tick();
            for(int i = 1; i < nth; i++) if(can_run(&TH[i], n)) { C->state = RUN; taken_off = 1; sw(&TH[i]); break; }
        }
        u32 pc = C->pc;
        if(pc < text0 || pc >= text1) { if((pc & 0xfffffff0u) == 0xdead0000u) { if(stop_ret) return; C->state = DEAD; if(C == mainthr) finish("main returned"); schedule(); continue; } die("pc outside the program"); }
        if(wild && pc == a_drive_step) { static int n; n++; if(n % 600 < 300 && C->r[4 + 2] < 255) { C->r[5] = 255; C->r[6] = 0; } if(n % 420 == 0) H32(C->r[15] + 4) = 1; }
        u32 k = (pc - text0) >> 1; u64 c0 = cur, si = st_i, sd = st_d + st_dw + st_sq; int f = fidx[k];
        if(__builtin_expect(hookat[k], 0)) {
            thr *me = C; u32 pr = C->pr; hookf h = HOOK[hookat[k] - 1].f; me->pc = pr;   /* the hook may change C */
            u64 b0 = cur; h(); if(C == me) { fx_ex[f] += cur - b0; pop(pr); } else { thr *q = C; C = me; pop(pr); C = q; } continue;
        }
        fetch(pc);
#ifdef SH4_STRICT
        if(pc == stop_pc) return;
        if(n_ins > ins_limit) die("does not end");
        ran[k] = 1; enter(pc);
#endif
        u32 w = *(u16 *)(ram + pa(pc)); const ins *i = &IT[w]; u32 npc = pc + 2;
        n_ins++; fx_n[f]++; issue(i);
        if(C->r[15] < C->minsp) C->minsp = C->r[15];
        exec(i, w, pc, &npc);
        if(pcf) pcf[k] += cur - c0;
        fx_ex[f] += cur - c0; fx_i[f] += st_i - si; fx_d[f] += st_d + st_dw + st_sq - sd;
        C->pc = npc;
    }
}
/* the instruction behind a delayed branch */
static void delay(u32 pc) {
#ifdef SH4_STRICT
    ran[(pc - text0) >> 1] = 1;
#endif
    fetch(pc); u32 w = *(u16 *)(ram + pa(pc)); const ins *i = &IT[w]; u32 n = 0; n_ins++; fx_n[fidx[(pc - text0) >> 1]]++; issue(i); exec(i, w, pc, &n);
}
static void taken(u64 at, int lat) { if(nextmin < at + lat) nextmin = at + lat; slot2 = 1; }

static void exec(const ins *i, u32 w, u32 pc, u32 *npc) {
    u32 *r = C->r; int n = w >> 8 & 15, m = w >> 4 & 15; u32 a, b, d4 = w & 15, d8 = w & 255; u64 at = cur; float *fr = C->fr; u32 *fi = C->fi;
#define T (C->sr & 1)
#define SETT(x) (C->sr = (C->sr & ~1u) | ((x) ? 1 : 0))
    switch(i->op) {
    case O_NOP: break;
    case O_MOVI: r[n] = (s8)d8; break;
    case O_MOVWPC: r[n] = (s32)L16(pc + 4 + d8 * 2); break; case O_MOVLPC: r[n] = L32((pc & ~3u) + 4 + d8 * 4); break;
    case O_MOVRR: r[n] = r[m]; break;
    case O_MOVBS: S8(r[n], r[m]); break; case O_MOVWS: S16(r[n], r[m]); break; case O_MOVLS: S32(r[n], r[m]); break;
    case O_MOVBL: r[n] = (s32)L8(r[m]); break; case O_MOVWL: r[n] = (s32)L16(r[m]); break; case O_MOVLL: r[n] = L32(r[m]); break;
    case O_MOVBSD: a = r[m]; r[n] -= 1; S8(r[n], a); break; case O_MOVWSD: a = r[m]; r[n] -= 2; S16(r[n], a); break; case O_MOVLSD: a = r[m]; r[n] -= 4; S32(r[n], a); break;
    case O_MOVBLP: a = (s32)L8(r[m]); r[m] += 1; r[n] = a; break; case O_MOVWLP: a = (s32)L16(r[m]); r[m] += 2; r[n] = a; break; case O_MOVLLP: a = L32(r[m]); r[m] += 4; r[n] = a; break;
    case O_MOVBS4: S8(r[m] + d4, r[0]); break; case O_MOVWS4: S16(r[m] + d4 * 2, r[0]); break; case O_MOVLS4: S32(r[n] + d4 * 4, r[m]); break;
    case O_MOVBL4: r[0] = (s32)L8(r[m] + d4); break; case O_MOVWL4: r[0] = (s32)L16(r[m] + d4 * 2); break; case O_MOVLL4: r[n] = L32(r[m] + d4 * 4); break;
    case O_MOVBS0: S8(r[n] + r[0], r[m]); break; case O_MOVWS0: S16(r[n] + r[0], r[m]); break; case O_MOVLS0: S32(r[n] + r[0], r[m]); break;
    case O_MOVBL0: r[n] = (s32)L8(r[m] + r[0]); break; case O_MOVWL0: r[n] = (s32)L16(r[m] + r[0]); break; case O_MOVLL0: r[n] = L32(r[m] + r[0]); break;
    case O_GBS: S8(C->gbr + d8, r[0]); break; case O_GWS: S16(C->gbr + d8 * 2, r[0]); break; case O_GLS: S32(C->gbr + d8 * 4, r[0]); break;
    case O_GBL: r[0] = (s32)L8(C->gbr + d8); break; case O_GWL: r[0] = (s32)L16(C->gbr + d8 * 2); break; case O_GLL: r[0] = L32(C->gbr + d8 * 4); break;
    case O_MOVA: r[0] = (pc & ~3u) + 4 + d8 * 4; break; case O_MOVT: r[n] = T; break;
    case O_SWAPB: r[n] = (r[m] & 0xffff0000u) | (r[m] >> 8 & 255) | (r[m] & 255) << 8; break; case O_SWAPW: r[n] = r[m] >> 16 | r[m] << 16; break; case O_XTRCT: r[n] = r[n] >> 16 | r[m] << 16; break;
    case O_ADD: r[n] += r[m]; break; case O_ADDI: r[n] += (s8)d8; break;
    case O_ADDC: { u64 q = (u64)r[n] + r[m] + T; r[n] = (u32)q; SETT(q >> 32); } break;
    case O_ADDV: { s32 q; int o = __builtin_add_overflow((s32)r[n], (s32)r[m], &q); r[n] = q; SETT(o); } break;
    case O_CMPIM: SETT(r[0] == (u32)(s8)d8); break; case O_CMPEQ: SETT(r[n] == r[m]); break; case O_CMPHS: SETT(r[n] >= r[m]); break; case O_CMPGE: SETT((s32)r[n] >= (s32)r[m]); break; case O_CMPHI: SETT(r[n] > r[m]); break; case O_CMPGT: SETT((s32)r[n] > (s32)r[m]); break;
    case O_CMPPL: SETT((s32)r[n] > 0); break; case O_CMPPZ: SETT((s32)r[n] >= 0); break; case O_CMPSTR: a = r[n] ^ r[m]; SETT(!(a & 0xff) || !(a & 0xff00) || !(a & 0xff0000) || !(a & 0xff000000u)); break;
    case O_DIV0U: C->sr &= ~0x301u; break;
    case O_DIV0S: { u32 q = r[n] >> 31, M = r[m] >> 31; C->sr = (C->sr & ~0x301u) | q << 8 | M << 9 | (q ^ M); } break;
    case O_DIV1: { u32 Q = C->sr >> 8 & 1, M = C->sr >> 9 & 1, oq = Q, t0, t1; Q = r[n] >> 31; r[n] = r[n] << 1 | T; t0 = r[n];
        if(!oq) { if(!M) { r[n] -= r[m]; t1 = r[n] > t0; Q = Q ? !t1 : t1; } else { r[n] += r[m]; t1 = r[n] < t0; Q = Q ? t1 : !t1; } }
        else { if(!M) { r[n] += r[m]; t1 = r[n] < t0; Q = Q ? !t1 : t1; } else { r[n] -= r[m]; t1 = r[n] > t0; Q = Q ? t1 : !t1; } }
        C->sr = (C->sr & ~0x101u) | Q << 8 | (Q == M); } break;
    case O_DMULS: { s64_t: ; int64_t q = (int64_t)(s32)r[n] * (s32)r[m]; C->macl = (u32)q; C->mach = q >> 32; } break; case O_DMULU: { u64 q = (u64)r[n] * r[m]; C->macl = (u32)q; C->mach = q >> 32; } break;
    case O_DT: SETT(--r[n] == 0); break; case O_EXTSB: r[n] = (s8)r[m]; break; case O_EXTSW: r[n] = (s16)r[m]; break; case O_EXTUB: r[n] = (u8)r[m]; break; case O_EXTUW: r[n] = (u16)r[m]; break;
    case O_MACL: { s32 x = L32(r[n]); r[n] += 4; s32 y = L32(r[m]); r[m] += 4; int64_t q = ((u64)C->mach << 32 | C->macl) + (int64_t)x * y; C->macl = (u32)q; C->mach = q >> 32; } break;
    case O_MACW: { s32 x = L16(r[n]); r[n] += 2; s32 y = L16(r[m]); r[m] += 2; int64_t q = ((u64)C->mach << 32 | C->macl) + (int64_t)x * y; C->macl = (u32)q; C->mach = q >> 32; } break;
    case O_MULL: C->macl = r[n] * r[m]; break; case O_MULSW: C->macl = (s32)(s16)r[n] * (s16)r[m]; break; case O_MULUW: C->macl = (u32)(u16)r[n] * (u16)r[m]; break;
    case O_NEG: r[n] = -r[m]; break; case O_NEGC: { u64 q = 0ull - r[m] - T; r[n] = (u32)q; SETT(q >> 32); } break; case O_SUB: r[n] -= r[m]; break; case O_SUBC: { u64 q = (u64)r[n] - r[m] - T; r[n] = (u32)q; SETT(q >> 32 & 1); } break;
    case O_SUBV: { s32 q; int o = __builtin_sub_overflow((s32)r[n], (s32)r[m], &q); r[n] = q; SETT(o); } break;
    case O_AND: r[n] &= r[m]; break; case O_ANDI: r[0] &= d8; break; case O_NOT: r[n] = ~r[m]; break; case O_OR: r[n] |= r[m]; break; case O_ORI: r[0] |= d8; break; case O_XOR: r[n] ^= r[m]; break; case O_XORI: r[0] ^= d8; break;
    case O_ANDB: a = C->gbr + r[0]; b = (u8)L8(a); S8(a, b & d8); break; case O_ORB: a = C->gbr + r[0]; b = (u8)L8(a); S8(a, b | d8); break; case O_XORB: a = C->gbr + r[0]; b = (u8)L8(a); S8(a, b ^ d8); break; case O_TSTB: SETT(!((u8)L8(C->gbr + r[0]) & d8)); break;
    case O_TAS: b = (u8)L8(r[n]); SETT(!b); S8(r[n], b | 0x80); break;
    case O_TST: SETT(!(r[n] & r[m])); break; case O_TSTI: SETT(!(r[0] & d8)); break;
    case O_ROTL: SETT(r[n] >> 31); r[n] = r[n] << 1 | r[n] >> 31; break; case O_ROTR: SETT(r[n] & 1); r[n] = r[n] >> 1 | r[n] << 31; break;
    case O_ROTCL: a = r[n] >> 31; r[n] = r[n] << 1 | T; SETT(a); break; case O_ROTCR: a = r[n] & 1; r[n] = r[n] >> 1 | T << 31; SETT(a); break;
    case O_SHAD: { s32 s = r[m]; if(s >= 0) r[n] <<= s & 31; else if(!(s & 31)) r[n] = (s32)r[n] < 0 ? ~0u : 0; else r[n] = (s32)r[n] >> (32 - (s & 31)); } break;
    case O_SHLD: { s32 s = r[m]; if(s >= 0) r[n] <<= s & 31; else if(!(s & 31)) r[n] = 0; else r[n] >>= 32 - (s & 31); } break;
    case O_SHAR: SETT(r[n] & 1); r[n] = (s32)r[n] >> 1; break; case O_SHAL: case O_SHLL: SETT(r[n] >> 31); r[n] <<= 1; break; case O_SHLR: SETT(r[n] & 1); r[n] >>= 1; break;
    case O_SHLL2: r[n] <<= 2; break; case O_SHLR2: r[n] >>= 2; break; case O_SHLL8: r[n] <<= 8; break; case O_SHLR8: r[n] >>= 8; break; case O_SHLL16: r[n] <<= 16; break; case O_SHLR16: r[n] >>= 16; break;
    case O_BF: if(!T) { *npc = pc + 4 + (s8)d8 * 2; taken(at, 2); } return; case O_BT: if(T) { *npc = pc + 4 + (s8)d8 * 2; taken(at, 2); } return;
    case O_BFS: a = !T; delay(pc + 2); *npc = a ? pc + 4 + (s8)d8 * 2 : pc + 4; if(a) taken(at, 2); return; case O_BTS: a = T; delay(pc + 2); *npc = a ? pc + 4 + (s8)d8 * 2 : pc + 4; if(a) taken(at, 2); return;
    case O_BRA: a = pc + 4 + ((s32)(w << 20) >> 19); delay(pc + 2); *npc = a; taken(at, 2); return;
    case O_BSR: a = pc + 4 + ((s32)(w << 20) >> 19); C->pr = pc + 4; done(i); delay(pc + 2); *npc = a; taken(at, 2); push(a, pc + 4); return;
    case O_BRAF: a = pc + 4 + r[n]; delay(pc + 2); *npc = a; taken(at, 3); return;
    case O_BSRF: a = pc + 4 + r[n]; C->pr = pc + 4; done(i); delay(pc + 2); *npc = a; taken(at, 3); push(a, pc + 4); return;
    case O_JMP: a = r[n]; delay(pc + 2); *npc = a; taken(at, 3); return;
    case O_JSR: a = r[n]; C->pr = pc + 4; done(i); delay(pc + 2); *npc = a; taken(at, 3); push(a, pc + 4); return;
    case O_RTS: a = C->pr; delay(pc + 2); *npc = a; taken(at, 3); pop(a); return;
    case O_CLRMAC: C->macl = C->mach = 0; break; case O_CLRS: C->sr &= ~2u; break; case O_SETS: C->sr |= 2; break; case O_CLRT: SETT(0); break; case O_SETT: SETT(1); break;
    case O_LDC: if(m == 0) C->sr = r[n]; else if(m == 1) C->gbr = r[n]; else if(m == 2) C->vbr = r[n]; break; case O_LDCM: a = L32(r[n]); r[n] += 4; if(m == 0) C->sr = a; else if(m == 1) C->gbr = a; break;
    case O_STC: r[n] = m == 0 ? C->sr : m == 1 ? C->gbr : m == 2 ? C->vbr : 0; break; case O_STCM: a = m == 0 ? C->sr : m == 1 ? C->gbr : 0; r[n] -= 4; S32(r[n], a); break;
    case O_LDS: a = r[n]; goto lds; case O_LDSM: a = L32(r[n]); r[n] += 4;
    lds: if(m == 0) C->mach = a; else if(m == 1) C->macl = a; else if(m == 2) C->pr = a; else if(m == 5) C->fpul = a; else set_fpscr(a); break;
    case O_STS: case O_STSM: a = m == 0 ? C->mach : m == 1 ? C->macl : m == 2 ? C->pr : m == 5 ? C->fpul : C->fpscr; if(i->op == O_STS) r[n] = a; else { r[n] -= 4; S32(r[n], a); } break;
    case O_MOVCA: a = r[n]; if(ISRAM(a) && !perfect) { u32 s = a >> 5 & 511; if(dtag[s] != (a >> 5 & 0xffffff)) { if(ddirty[s]) busfree = (cur > busfree ? cur : busfree) + WB; dtag[s] = a >> 5 & 0xffffff; dready[s] = 0; } ddirty[s] = 1; } *(u32 *)H(a) = r[0]; break;
    case O_OCB: break;
    case O_PREF: a = r[n]; if(a >= 0xe0000000u && a < 0xe4000000u) sqflush(a); else if(ISRAM(a)) prefetch(a); break;
    case O_TRAPA: die("trapa"); break; case O_SLEEP: die("sleep"); break;
    /* FPU */
    case O_FLDI0: fr[n] = 0; break; case O_FLDI1: fr[n] = 1; break;
    case O_FMOV: if(!SZ) fi[n] = fi[m]; else { int x = (n & 14) + (n & 1) * 16, y = (m & 14) + (m & 1) * 16; fi[x] = fi[y]; fi[x + 1] = fi[y + 1]; } break;
#define FX(q) (((q) & 14) + ((q) & 1) * 16)
#define FLD(ad) if(!SZ) fi[n] = L32(ad); else { u32 q_ = chk(ad, 8, 0); u32 *p_ = (u32 *)mem(q_, 0); fi[FX(n)] = p_[0]; fi[FX(n) + 1] = p_[1]; ready[16 + (n ^ 1)] = cur + 2; }
#define FST(ad) if(!SZ) S32(ad, fi[m]); else { u32 q_ = chk(ad, 8, 1); u32 *p_ = (u32 *)mem(q_, 1); p_[0] = fi[FX(m)]; p_[1] = fi[FX(m) + 1]; }
    case O_FMOVL: FLD(r[m]) break; case O_FMOVLX: FLD(r[m] + r[0]) break; case O_FMOVLP: FLD(r[m]) r[m] += SZ ? 8 : 4; break;
    case O_FMOVS: FST(r[n]) break; case O_FMOVSX: FST(r[n] + r[0]) break; case O_FMOVSD: r[n] -= SZ ? 8 : 4; FST(r[n]) break;
    case O_FLDS: C->fpul = fi[n]; break; case O_FSTS: fi[n] = C->fpul; break; case O_FABS: fi[n] &= 0x7fffffff; break; case O_FNEG: fi[n] ^= 0x80000000u; break;
#define DBL (PRD)
    case O_FADD: if(DBL) { setd(n, getd(n) + getd(m)); cur += 5; } else fr[n] += fr[m]; break; case O_FSUB: if(DBL) { setd(n, getd(n) - getd(m)); cur += 5; } else fr[n] -= fr[m]; break;
    case O_FMUL: if(DBL) { setd(n, getd(n) * getd(m)); cur += 5; } else fr[n] *= fr[m]; break; case O_FDIV: if(DBL) { setd(n, getd(n) / getd(m)); cur += 12; } else fr[n] /= fr[m]; break;
    case O_FMAC: fr[n] = fmaf(fr[0], fr[m], fr[n]); break;
    case O_FCMPEQ: SETT(DBL ? getd(n) == getd(m) : fr[n] == fr[m]); break; case O_FCMPGT: SETT(DBL ? getd(n) > getd(m) : fr[n] > fr[m]); break;
    case O_FLOAT: if(DBL) setd(n, (s32)C->fpul); else fr[n] = (float)(s32)C->fpul; break;
    case O_FTRC: { double q = DBL ? getd(n) : fr[n]; C->fpul = q != q ? 0x80000000u : q >= 2147483648.0 ? 0x7fffffffu : q < -2147483648.0 ? 0x80000000u : (u32)(s32)q; } break;
    case O_FSQRT: if(DBL) setd(n, sqrt(getd(n))); else fr[n] = sqrtf(fr[n]); break; case O_FSRRA: { float q = 1.0f / sqrtf(fr[n]); fr[n] = rough(q, q * 2); } break;
    case O_FSCA: { double q = (C->fpul & 0xffff) * (2 * M_PI / 65536); fr[n] = (float)rough(sin(q), 2); fr[n + 1] = (float)rough(cos(q), 2); } break;
    
#define BIG(a, b, c, d) fmaxf(fmaxf(fabsf(a), fabsf(b)), fmaxf(fabsf(c), fabsf(d)))
    case O_FIPR: { int x = n & 12, y = n << 2 & 12; fr[x + 3] = rough(fr[x] * fr[y] + fr[x + 1] * fr[y + 1] + fr[x + 2] * fr[y + 2] + fr[x + 3] * fr[y + 3], BIG(fr[x] * fr[y], fr[x + 1] * fr[y + 1], fr[x + 2] * fr[y + 2], fr[x + 3] * fr[y + 3])); } break;
    case O_FTRV: { int x = n & 12; const float *q = fr + 16; float o[4]; for(int k = 0; k < 4; k++) o[k] = rough(q[k] * fr[x] + q[k + 4] * fr[x + 1] + q[k + 8] * fr[x + 2] + q[k + 12] * fr[x + 3], BIG(q[k] * fr[x], q[k + 4] * fr[x + 1], q[k + 8] * fr[x + 2], q[k + 12] * fr[x + 3])); memcpy(fr + x, o, 16); } break;
    case O_FCNVDS: { union { float f; u32 i; } u; u.f = (float)getd(n); C->fpul = u.i; } break; case O_FCNVSD: setd(n, ff(C->fpul)); break;
    case O_FRCHG: fswap(); C->fpscr ^= 1u << 21; break; case O_FSCHG: C->fpscr ^= 1u << 20; break;
    default: C->pc = pc; die("unknown instruction");
    }
    done(i);
}

static void load(const char *fn) {
    nsy = nds = 0;
    int f = open(fn, O_RDONLY); off_t len = lseek(f, 0, 2); u8 *e = malloc(len); if(pread(f, e, len, 0) != len) exit(1); close(f);
    Elf32_Ehdr *h = (Elf32_Ehdr *)e; Elf32_Phdr *p = (Elf32_Phdr *)(e + h->e_phoff); Elf32_Shdr *s = (Elf32_Shdr *)(e + h->e_shoff);
    for(int i = 0; i < h->e_phnum; i++) if(p[i].p_type == PT_LOAD) { memcpy(H(p[i].p_vaddr), e + p[i].p_offset, p[i].p_filesz); if(p[i].p_vaddr + p[i].p_memsz > end_sym) end_sym = p[i].p_vaddr + p[i].p_memsz; }
    const char *sn = (char *)e + s[h->e_shstrndx].sh_offset;
    for(int i = 0; i < h->e_shnum; i++) if(!strcmp(sn + s[i].sh_name, ".text")) text0 = s[i].sh_addr; else if(!strcmp(sn + s[i].sh_name, ".rodata")) text1 = s[i].sh_addr;
    if(!text1) for(int i = 0; i < h->e_shnum; i++) if(!strcmp(sn + s[i].sh_name, ".text")) text1 = s[i].sh_addr + s[i].sh_size;
    for(int i = 0; i < h->e_shnum; i++) if(s[i].sh_type == SHT_SYMTAB) {
        Elf32_Sym *y = (Elf32_Sym *)(e + s[i].sh_offset); int n = s[i].sh_size / sizeof(*y); const char *st = (char *)e + s[s[i].sh_link].sh_offset;
        SY = calloc(n + 1, sizeof(sym)); DS = calloc(n + 1, sizeof(sym)); SY[nsy].at = text0; strcpy(SY[nsy++].name, "?");
        for(int k = 0; k < n; k++) { int t = ELF32_ST_TYPE(y[k].st_info), in = y[k].st_value >= text0 && y[k].st_value < text1; const char *nm = st + y[k].st_name;
            if(!in) { if(t != STT_FILE && *nm) { DS[nds].at = y[k].st_value; snprintf(DS[nds++].name, 64, "%s", nm); } continue; }
            if((t == STT_FUNC || (t == STT_NOTYPE && nm[0] == '_' && ELF32_ST_BIND(y[k].st_info) == STB_GLOBAL)) && *nm) { SY[nsy].at = y[k].st_value; snprintf(SY[nsy++].name, 64, "%s", nm); } }
    }
    qsort(SY, nsy, sizeof(sym), cmps); int nh = (text1 - text0) >> 1; fidx = calloc(nh + 1, 2); hookat = calloc(nh + 1, 2);
    for(int k = 0, j = 0; k < nh; k++) { while(j + 1 < nsy && SY[j + 1].at <= text0 + k * 2) j++; fidx[k] = j; }
    for(int i = 0; i < NHOOK; i++) { if(!HOOK[i].f) continue; u32 a = addr_of(HOOK[i].n); if(a) hookat[(a - text0) >> 1] = i + 1; else fprintf(stderr, "no symbol %s\n", HOOK[i].n); }
    fx_ex = calloc(nsy, 8); fx_in = calloc(nsy, 8); fx_calls = calloc(nsy, 8); fx_i = calloc(nsy, 8); fx_d = calloc(nsy, 8); fx_n = calloc(nsy, 8);
    a_drive_step = addr_of("_drive_step"); a_main = addr_of("_main"); free(e);
}
static u64 call(const char *n, u32 a, u32 b, u32 c) {       /* runs one function, returns the cycles */
    u32 at = addr_of(n); if(!at) { printf("no %s\n", n); return 0; }
    memset(C->cs, 0, sizeof(C->cs)); C->nc = 0; C->r[4] = a; C->r[5] = b; C->r[6] = c; C->pr = 0xdead0000u; C->pc = at; stop_ret = 1; u64 t = cur; run(); return cur - t;
}
static const char *elf_name;
#include "sh4test.h"
int main(int c, char **v) {
    if(c < 4) { printf("usage: see the top of sh4sim.c\n"); return 2; }
    for(int i = 4; i < c; i++) if(!strncmp(v[i], "legs=", 5)) leg = atoi(v[i] + 5); else if(!strncmp(v[i], "hash=", 5)) want_hash = atoi(v[i] + 5);
    for(int i = 4; i < c; i++) if(!strncmp(v[i], "trace=", 6)) { char b[600]; snprintf(b, 600, "%s.%d.i", v[i] + 6, leg); tr_i = fopen(b, "wb"); b[strlen(b) - 1] = 'd'; tr_d = fopen(b, "wb"); }
    elf_name = v[1]; data = v[2]; prefix = v[3]; const char *cs = "mid"; int test = 0; irq_on = 1;
    for(int i = 4; i < c; i++) { char *q = strchr(v[i], '='); if(!q) continue; *q++ = 0;
        if(!strcmp(v[i], "real")) real = atoi(q); else if(!strcmp(v[i], "places")) places_fn = q; else if(!strcmp(v[i], "extra")) extra_ms = atof(q); else if(!strcmp(v[i], "perf")) perf_on = atoi(q); else if(!strcmp(v[i], "wild")) wild = atoi(q); else if(!strcmp(v[i], "irq")) irq_on = atoi(q); else if(!strcmp(v[i], "frames")) nframes = atoi(q); else if(!strcmp(v[i], "hz")) hz = atoi(q); else if(!strcmp(v[i], "start")) snprintf(start_txt, 17, "%s", q); else if(!strcmp(v[i], "gpu")) gpu_every = atoi(q); else if(!strcmp(v[i], "dump")) dump_every = atoi(q);
        else if(!strcmp(v[i], "dumps")) { for(char *z = strtok(q, ","); z && ndumps < 64; z = strtok(NULL, ",")) dumps[ndumps++] = atoi(z); } else if(!strcmp(v[i], "case")) cs = q; else if(!strcmp(v[i], "seek")) seek_s = atof(q); else if(!strcmp(v[i], "rate")) rate_bs = atof(q); else if(!strcmp(v[i], "from")) from_frame = atoi(q); else if(!strcmp(v[i], "test")) test = 1; else if(!strcmp(v[i], "tiles")) { char b[600]; snprintf(b, 600, "%s.tiles.txt", prefix); tiles = fopen(b, "w"); } else if(!strcmp(v[i], "spots")) spots_every = atoi(q); else if(!strcmp(v[i], "ticks")) ticks_on = atoi(q);
        else if(!strcmp(v[i], "gpus")) { FILE *f = fopen(q, "r"); if(!f) { perror(q); return 2; } gpus = malloc(200000 * sizeof(float)); while(ngpus < 200000 && fscanf(f, "%f", &gpus[ngpus]) == 1) ngpus++; fclose(f); }
        else if(!strcmp(v[i], "hot")) hotms = atof(q); else if(!strcmp(v[i], "conf")) conf = calloc((1 << 20) + 1, sizeof(*conf)); }
    if(!strcmp(cs, "fast")) { LAT = 14; OCC = 16; WB = 10; SQB = 20; UNC = 16; HK = 0.5; } if(!strcmp(cs, "slow")) { LAT = 30; OCC = 28; WB = 24; SQB = 28; UNC = 40; HK = 2; } if(!strcmp(cs, "ideal")) perfect = 1, irq_on = 0;
    if(getenv("B")) { pm_bypass = 1; pm_c.miss[1] = 31; }       /* second reading of the model: docs/GPU.md */
    ram = calloc(1, (16 << 20) + 64); char b[600]; snprintf(b, 600, "%s.log", prefix); lg = fopen(b, "w"); snprintf(b, 600, "%s.frames.csv", prefix); fcsv = fopen(b, "w"); snprintf(b, 600, "%s.disc.csv", prefix); dcsv = fopen(b, "w"); setvbuf(lg, NULL, _IOLBF, 0);
    static char head[700]; snprintf(head, 700, "frame,us,cpu,draw,step,io,steps,ins,st_i,st_d,st_dw,st_sq,imiss,dmiss,ta,ex,ey,ez,glow,gmid,ghigh,g0,g1,g2,g3,g4,g5,g6,g7,param,opb_op,opb_pt,opb_tr,opb_extra,layers,px_pt,px_tr,tris,culled,heads,max_pt,max_tr,tr_tile"); for(int i = 4; i < c; i++) if(!strcmp(v[i], "spots")) strcat(head, ",spot,way"); if(ticks_on) strcat(head, ",pre0"); if(real == 2) strcat(head, ",pre,wait,gap,miss"); fprintf(fcsv, "%s\n", head); fprintf(dcsv, "us,thread,what,file,offset,bytes\n");
    _mm_setcsr(_mm_getcsr() | 0x8040);                      /* FPSCR.DN is set on the console: numbers below 2^-126 count as 0 */
    mktab(); memset(itag, 255, sizeof(itag)); memset(dtag, 255, sizeof(dtag)); load(v[1]); if(hotms > 0) { hx = calloc(nsy + ((text1 - text0) >> 1), 8); hp = calloc(nsy, 8); pcf = calloc((text1 - text0) >> 1, 8); }
    if(leg >= 0 || want_hash || tr_i) m_spot = data_of("_m_spot");
    if(places_fn) places();
    sbrk_now = (end_sym + 31) & ~31u; u32 sb = data_of("_sbrk_base"); if(sb) H32(sb) = sbrk_now;
    SH.n = 1; SH.b[0].n = (2 << 20) - 0x31000;
    mainthr = C = newthr(a_main, 0x8d000000u - 64, 65536);
    u32 tc = data_of("_thd_current"); if(tc) H32(tc) = 0x8cfe8000u; /* a zeroed thread structure for errno and the like */
    if(test) { irq_on = 0; tests(); return 0; }
    push(a_main, 0xdead0000u); run(); return 0;
}
