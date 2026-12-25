"""patch.py viewer.c host.c steps.h kos.h : only in the copy that build.sh made. The taxi is put on the places of a list, one after another, gs_len steps each. Cities: customers on board, smoke, sparks, tyres; stages: the rules run on, one that ends is set running again.
With hop=STEP the small jump begins at that step (the wheels stay on the ground: shadow, smoke and fire at once, more than the game can show); drift=1: a drift before it; wet=1: comes out of the water; vel=V: speed at the start"""
import sys
def edit(f,R):
    s=open(f,encoding="utf-8",newline="").read().replace("\r\n","\n")
    for a,b in R: assert s.count(a)==1,(f,s.count(a),a); s=s.replace(a,b)
    open(f,"w",encoding="utf-8",newline="").write(s)
v,h,st,k=sys.argv[1:]
edit(v,[("static CxGame cxg;",'''extern int gs_n, gs_step, gs_view, gs_len; extern float gs_p[][5]; int gs_first(void), gs_end(void); void gs_done(void);
static int sw_on, sw_n; extern int gs_hop, gs_drift, gs_wet; void fx_test_wet(void); void drive_test_vel(float v); extern float gs_vel;
static CxGame cxg;'''),
("                int fell = 0;",'''                if(gs_n && !sw_on && steps > 60 && (cx_now >= 0 && cx_own() ? steps > 300 : (go.phase == GP_CARRY || steps > 2400))) { sw_on = 1; sw_n = 0; }
                int sw_new = 0;
                if(sw_on) { game.time = 3000; if(cx_now >= 0) { cxg.time = 3000; if(cxg.state != CX_RUN) { cxg.state = CX_RUN; cxg.frames = 0; cxg.falling = 0; } }
                  if(sw_n % gs_len == 0) { int v = gs_first() + sw_n / gs_len; if(v >= gs_end()) gs_done(); const float *q = gs_p[v]; float g[3] = { q[3], 0, q[4] }; gs_view = v; drive_start(vehicle(), q, g); fx_reset(); if(gs_vel > 0) drive_test_vel(gs_vel); sw_new = 1; } gs_step = sw_n % gs_len; sw_n++; st = 128; ac = 255; br = 0; }
                int fell = 0;'''),
("else fell = drive_step(st, ac, br, pad.gear_d, pad.gear_r, pad.hop) || (put && cx_now < 0);","else fell = drive_step(st, ac, br, pad.gear_d, pad.gear_r, pad.hop) || (sw_new && cx_now < 0);"),
("    fx_step(&f);",'''    if(sw_on) { if(sw_n % 12 == 11) { f.nhit = 1; f.sparks[0] = 8; memcpy(f.hit[0], d.pos, 12); } f.dash = sw_n % gs_len < 40 ? 2 : 0; f.dash_left = 30; for(int i = 0; i < 4; i++) f.w[i].slip = 1.0f;
      if(gs_hop) { f.hop = gs_step >= gs_hop ? 4 : 0; if(gs_drift && gs_step < gs_hop) f.heading = f.yaw + 0x1800; if(gs_wet && gs_step == gs_hop - 1 && f.water) fx_test_wet(); } }
    fx_step(&f);'''),
("            if(cut) { fill(1500.0f, 200);",'''            if(sw_on && sw_n % gs_len == 1) { fill(6000.0f, 2000); last = timer_us_gettime64(); acc = 0; }
            if(cut) { fill(1500.0f, 200);''')])
edit(h,[("static long long sum_v, sum_t;",'static long long sum_v, sum_t;\n#include "gpusweep.h"'),
("in_scene = 0; finished = 1; stored();","in_scene = 0; finished = 1; stored(); gs_picture();"),
("static int set_machine(const char *s) {\n    if(","static int set_machine(const char *s) {\n    if(gs_set(s)) ; else if("),
("int main(int c, char **v) {","void gs_done(void) { finish(0); }\nint main(int c, char **v) {")])
edit(st,[("return (uint64_t)rnd_us * 1000;","return gs_time();")])
import os; d=os.path.dirname(v) or "."
with open(d+"/fx.c","a",encoding="utf-8") as f: f.write("void fx_test_wet(void) { out_t = 0; }\nint fx_test_water(void) { return car.water && car.pos[1] < car.water_y ? is_water(car.w[2].attr) ? 2 : 1 : 0; }\n")
with open(d+"/drive.c","a",encoding="utf-8") as f: f.write("void drive_test_vel(float v) { float s = sinf((float)(C.rot[1] & 0xffff) * 6.2831853f / 65536.0f), c = cosf((float)(C.rot[1] & 0xffff) * 6.2831853f / 65536.0f); C.vel.x = s * v; C.vel.y = 0; C.vel.z = c * v; C.prevVel = C.vel; C.speed = v; C.heading = C.rot[1]; C.speedRpm = C.axleF = C.axleR = toRpm(&C, v); }\n")
