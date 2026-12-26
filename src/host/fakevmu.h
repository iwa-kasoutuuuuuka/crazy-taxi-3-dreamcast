typedef struct { int plug, on[2], freeb, rderr, wrerr, pull; uint8_t d[2][2560]; int blk[2]; } card_t; extern card_t C[8]; extern int delay_us, nwrite;
extern void (*card_wrote)(int card, int whole);
