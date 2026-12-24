/* dcscript.h - Dreamcast side of tools/regress/host/script.h, the one reader of the scripts: /cd/soak.txt is the script, the pads of the game are what it says; the log goes to the serial port as before.
 * hook.py puts this into a copy of viewer.c, build_dc.sh builds it. */
#include <stdarg.h>
#include <ctype.h>
int host_printf(const char *, ...) __attribute__((format(printf, 1, 2)));
int host_demo, host_poke, host_time = -1, host_unlock, host_clear = -1, host_earn = -1, host_see;
static menu_t *menu_now;                                /* hook.py: the menu of the game, for goto */
static double soak_clk; static int want_all, soak_titles; static int script_over; static size_t s_heap, s_vram;
#define clk soak_clk
#define script soak_script
#define line soak_line
#define pad soak_pad
#define loop soak_loop
#define set soak_set
#define btn soak_btn
#define kv soak_kv
#define fresh soak_fresh
#define pc soak_pc
#define lg soak_lg
#define ln soak_ln
#define lp soak_lp
#define rs soak_rs
#define rnd soak_rnd
#define mark soak_mark
#define finish soak_finish
#define SOAK                                            /* waits while the rows of a menu slide, leaves a round by the pause menu */
#define slow_max 0
#define LOGN (32 * 1024)
#define LINES 2500
static void finish(int code) { if(!script_over) printf("SOAK end %d [%.1f]\n", code, clk); script_over = 1; }
static void mem_report(const char *why) { struct mallinfo m = mallinfo(); printf("MEM [%.1f] %s: heap %lu, taken from the system %lu, VRAM free %lu\n", clk, why, (unsigned long)m.uordblks, (unsigned long)m.arena, (unsigned long)pvr_mem_available()); }
static void at_title(void) { char b[24]; snprintf(b, sizeof(b), "title %d", ++soak_titles); mem_report(b); }
static void mark(int compare) {
    struct mallinfo m = mallinfo(); size_t v = pvr_mem_available();
    if(compare) printf("%s [%.1f]: heap %+ld VRAM free %+ld\n", (size_t)m.uordblks == s_heap && v == s_vram ? "SAME" : "GROWTH", clk, (long)m.uordblks - (long)s_heap, (long)v - (long)s_vram);
    s_heap = m.uordblks; s_vram = v;
}
static int set_machine(const char *s) { (void)s; return 1; }        /* disc and card troubles, clear=, hear=, bot= ... exist only on the PC */
static int bot_set(const char *s) { (void)s; return 0; }
static void heard(const char *s) { (void)s; }
static void shot_name(const char *s) { printf("SHOT [%.1f] %s\n", clk, s); }                 /* no picture: the time for the ones of emulator/run.ps1 */
#include "mapgo.h"
static void say_state(const char *s) { printf("STATE %s: level %d day %d drivers %d dirty %d\n", s, prog_level(), prog_unlock_day(), prog_unlock_drivers(), prog_dirty()); }
#include "script.h"
#undef SOAK
#undef slow_max
#define pads_take(d, n) 0                               /* the states between two pictures come from the real pad: the script holds for the whole picture */
static void soak_input(cont_state_t *in) {
    static int ready; static char text[20000];
    soak_clk = timer_us_gettime64() * 1e-6;
    if(!ready) {
        ready = 1; file_t f = fs_open("/cd/soak.txt", O_RDONLY); int n = f == FILEHND_INVALID ? 0 : fs_read(f, text, sizeof(text) - 1); if(f != FILEHND_INVALID) fs_close(f);
        for(char *p = text; p < text + n && nline < LINES; ) { char *e = memchr(p, '\n', text + n - p); if(!e) break; *e = 0; if(*p && *p != '=') line[nline++] = p; p = e + 1; }
        printf("SOAK script %d lines\n", nline);
    }
    if(!nline) return;
    if(!script_over) script(); else memset(pad, 0, sizeof(pad));
    *in = pad[0];
}
#undef script
#undef line
#undef pad
#undef loop
#undef set
#undef btn
#undef kv
#undef fresh
#undef pc
#undef lg
#undef ln
#undef lp
#undef rs
#undef rnd
#undef mark
#undef finish
#undef clk
#define printf host_printf
