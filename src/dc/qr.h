/* qr.h - text as a QR code (ISO/IEC 18004, byte mode, or the denser one for capitals and digits), written from the standard. No allocation, no floating point, little stack: it also runs on the crash screen.
 * diag.c draws the squares, tools/dc/read_qr.py reads the photos. docs/DIAG.md */
#ifndef QR_H
#define QR_H
#define QR_MAX_VER 18                           /* 89 x 89 squares, 560 letters */
int qr_make(const char *text, int len, int max_ver);    /* the smallest version that holds it, error correction M or better. Returns the squares of a side, 0 = too long */
int qr_dark(int x, int y);                      /* 1 = black. Without the white border of 4 squares */
int qr_room(int ver);                           /* letters that fit with M */
extern int qr_level;                            /* what qr_make chose: 1 = M, 2 = Q, 3 = H */
#endif
