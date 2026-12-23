/* asm.h - runs single functions of the console program in the SH-4 model (../sh4sim.c) and lets the tests compare them with the C versions.  See docs/HWMODEL.md, section 8 */
#ifndef ASM_H
#define ASM_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define NEAREST_TO "_cd_matrix"
typedef union { float f; uint32_t i; } fi_t;
extern fi_t fr_in[16], fr_out[16], xf_in[16], xf_out[16];       /* fr_in: set the arguments with farg(); xf: the matrix */
extern uint32_t r_in[16], r_out[16], stk_in[4];                 /* r_in[4..7] = arguments, stk_in = the ones on the stack */
void farg(int k, float v);                                      /* k-th float argument: fr5 fr4 fr7 fr6 fr9 fr8 .. */
uint32_t symb(const char *name, const char *near_to);            /* near_to: which one, when several files have a function of that name; 0 = not there */
uint32_t sym_size(uint32_t at);
void *at(uint32_t addr);                                        /* the console's memory */
#define W32(a) (*(uint32_t *)at(a))
#define WF(a) (*(float *)at(a))
#define FREE 0x8c400000u                                        /* from here to 0x8cf00000: for the inputs */
/* what the function may read and write besides its stack and the constants of the program; go() forgets them */
void reads(uint32_t a, uint32_t n);
void writes(uint32_t a, uint32_t n);
/* runs the function: random values in all other registers, twice with different garbage behind the arrays, checks that both results are the same, that registers, FPSCR, GBR and
 * the matrix come back (keep_xf = 0: cd_matrix(), which loads the matrix by leaving the two register banks exchanged, FPSCR.FR; everything must work with either bank in front), addresses are aligned and nothing else is written. The pictures' data goes to shot[] */
int go(const char *who, uint32_t pc, uint32_t stop, int keep_xf);
extern uint32_t shot[]; extern int nshot; extern uint32_t last_queue;   /* 8 words each */
extern double noise;                                            /* error of FIPR, FTRV, FSRRA, FSCA: 0 or 2^-22 of the largest term */
#define TOL (noise > 0 ? 4e-6 : 1.2e-6)                         /* a decision this near (of the largest term) may go either way */
/* results */
void bad(const char *who, const char *fmt, ...);
void ok(const char *who, long cases, long soft);                /* soft: decisions that went the other way within TOL */
void worst(const char *who, double err);                        /* largest error, as a part of what is allowed */
void cover(uint32_t from, uint32_t stop, const char *who);      /* remember: all instructions of this one should be executed */
/* random numbers, always the same ones */
uint32_t rn(void);
int ri(int a, int b);
float rf(float a, float b);
void anyrot(float m[3][3]);                                        /* any rotation */
extern const char *data_dir;
void *slurp(const char *name, size_t *n);
void test_ops(const char *dis), test_city(double scale), test_scenery(double scale), test_hit(double scale), test_chars(double scale), test_skew(void);
#endif
