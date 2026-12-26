/* autosave.c - autosave CARDFILE: what is on the card that host.c kept (cardfile=). Prints the records of the better file: "city RULE CENTS" and "stage N VALUE", and the settings. Used by autosave.py */
#include <stdio.h>
#include "save_ref.h"
#include "fakevmu.h"
int main(int n, char **a) {
    static card_t c; static SaveData d; FILE *f = n > 1 ? fopen(a[1], "rb") : NULL; SaveErr e, g;
    if(!f || fread(&c, sizeof c, 1, f) != 1) { puts("no card file"); return 2; }
    int w = save_pick(&d, c.on[0] ? c.d[0] + 640 : NULL, c.on[0] ? (size_t)c.blk[0] * 512 - 640 : 0, c.on[1] ? c.d[1] + 640 : NULL, c.on[1] ? (size_t)c.blk[1] * 512 - 640 : 0, &e, &g);
    if(w < 0) { puts("no save"); return 0; }
    printf("serial %u\n", (unsigned)d.serial);
    for(int i = 0; i < SAVE_CITIES * SAVE_RULES; i++) for(int k = 0; k < SAVE_PLACES; k++) { const SaveRec *r = &d.arcade[i / SAVE_RULES][i % SAVE_RULES][k]; if(r->cabbie != SAVE_EMPTY) printf("city %d %d\n", i % SAVE_RULES, (int)r->value); }
    for(int s = 0; s < SAVE_STAGES; s++) for(int k = 0; k < SAVE_RANKS; k++) if(d.crazy[s][k].cabbie != SAVE_EMPTY) printf("stage %d %d\n", s, (int)d.crazy[s][k].value);
    return 0;
}
