"""hook.py viewer.c host|dc : puts the test switches into a COPY of viewer.c (self-driving, forced end of a stage, seconds left; dc: pad script from the disc)."""
import sys
f, kind = sys.argv[1:3]; s = open(f, encoding='utf8', newline='').read().replace('\r\n', '\n')
def r(a, b):
    global s
    assert s.count(a) == 1, (s.count(a), a)
    s = s.replace(a, b)
if kind == 'host': r('#define crash_init()\n#define crash_stage(s)\n#define crash_watchdog(n)\n', '#define crash_init()\n#define crash_stage(s) host_stage(s)\n#define crash_watchdog(n) host_watchdog(n)\n')
if kind == 'host': r('        const ctpk_texture_t *x = &cur_tex[ti];\n', '        const ctpk_texture_t *x = &cur_tex[ti];\n        if(!cur_tx[ti]) { host_notex(ti, cur_tex == ttex ? 1 : cur_tex == prp.tex ? 2 : cur_tex == pedpak.tex ? 3 : cur_tex == mtex ? 4 : 5); }\n')
r('demo = attract || auto_menu;', 'demo = attract || auto_menu || host_demo;')
POKE = ' if(host_poke) { cxg.state = host_poke == 1 ? CX_CLEAR : CX_FAIL; cxg.frames = 0; cxg.why = host_poke - 1; host_poke = 0; } if(host_time >= 0) { cxg.time = host_time * 60; host_time = -1; }'
c = ' cx_step2(&cxg, &in, &cc, &go, &cx);' if 'cx_step2(' in s else ' cx_step(&cxg, &in, &go, &cx);'
r(c, POKE + c)
r('else { game_step(&game, &in, &go);', 'else { if(host_time >= 0) { game.time = host_time * 60; host_time = -1; } game_step(&game, &in, &go);')
r('    while(n-- > 0) ev |= prog_step();\n', '    if(host_unlock) { prog_unlock_all(); host_unlock = 0; }\n    while(n-- > 0) ev |= prog_step();\n')
if 'ask_frame += frames;' in s: r('    ask_frame += frames;', '    if(!ask_frame) printf("STAGE ask\\n");\n    ask_frame += frames;')
if kind == 'dc':
    r('#define VBUF_BYTES ', '#include "dcscript.h"\n#define VBUF_BYTES ')
    r('    MAPLE_FOREACH_END()\n    uint32_t tap = pads_taps();', '    MAPLE_FOREACH_END()\n    soak_input(&in);\n    uint32_t tap = pads_taps();')
    r('    static menu_t m;\n', '    static menu_t m;\n    menu_now = &m;\n')
    r('game_step(&game, &in, &go);', 'game_step(&game, &in, &go); if(host_earn >= 0 && game.phase == 1) { game.total = go.total = host_earn; host_earn = -1; game.result = 1; go.rank = game_rank(go.total); go.phase = GP_RESULT; }')
ANCHOR = 'static int tex_slot; ' if 'static int tex_slot; ' in s else 'static int send_header(' if s.count('static int send_header(') == 1 else 'static void send_header('
if kind == 'host': r(ANCHOR, 'void host_notex(int, int);\nstatic ctpk_texture_t *ttex; static pvr_ptr_t *ttx; typedef struct { uint8_t *mem; const ctpk_header_t *h; const ctpk_dir_t *dir; const ctpk_texture_t *tex; pvr_ptr_t *addr; size_t size; uint32_t moved; } pack_t; static pack_t prp, pedpak;\n' + ANCHOR); r('typedef struct { uint8_t *mem; const ctpk_header_t *h; const ctpk_dir_t *dir; const ctpk_texture_t *tex; pvr_ptr_t *addr; size_t size; uint32_t moved; } pack_t;\nstatic void drop_pack', 'static void drop_pack')
open(f, 'w', encoding='utf8', newline='\n').write(s)
if kind == 'dc':                                        # the game switches the serial port off without start.txt; the log of the script goes there
    s = open(f, encoding='utf8').read(); q = "if(!c[0] || c[0] == '-') { fflush(stdout); dbgio_disable(); }"
    if 'dbgio_disable' in s: r(q, ';'); open(f, 'w', encoding='utf8', newline='\n').write(s)
