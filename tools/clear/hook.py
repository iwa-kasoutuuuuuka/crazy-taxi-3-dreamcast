"""hook.py viewer.c host.c : puts search.c into COPIES of the two files (build.sh)."""
import sys
v, h = sys.argv[1:3]
def edit(f, L):
    s = open(f, encoding='utf8', newline='').read().replace('\r\n', '\n')
    for a, b in L: assert s.count(a) == 1, (f, s.count(a), a); s = s.replace(a, b)
    open(f, 'w', encoding='utf8', newline='\n').write(s)
edit(v, [('static int steps_now(int due', 'static int wheel = 128;\n#include "search.c"\nstatic int steps_now(int due'), ('            static int wheel = 128; ', '            '),
         ('            for(; !rp && istep < nstep; acc -= 1.0f, istep++) {', '            if(cx_now >= 0 && !rp && nstep > 0) cs_main();\n            for(; !rp && istep < nstep; acc -= 1.0f, istep++) {')])
edit(h, [('static void finish(int code);\n', 'static void finish(int code);\nint cs_quiet;\n')])
s = open(h, encoding='utf8').read() + '\nvoid cs_alone(void) { nth = 1; dog_off(); }\ndouble *cs_clk(void) { return &clk; }\n'
s = s.replace('dog_off();', 'clk_max = 1e9;')
open(h, 'w', encoding='utf8', newline='\n').write(s)
