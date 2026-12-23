"""unlock.py VH DATA OUT : called by unlock.sh. Plays the 25 stages in turn, each in a new run of the program with the card of the run before, and compares with the conditions of the original
(0x5F390 stages, 0x5F5A0 steps of the unlocking, 0x24B30 endings), written down here once more on their own. Python standard library only."""
import sys, os, re, subprocess
VH, DATA, OUT = sys.argv[1:4]
CARD = OUT + "/card.bin"; bad = 0; ALL = 0x1ffffff
NAME = ["1-" + c for c in "ABCDEFGHIJKL"] + ["2-" + c for c in "ABCDEFGHIJ"] + ["3-A", "3-B", "S-S"]
PAIR = [(0, 1), (1, 2), (2, 3), (3, 4), (4, 5), (6, 7), (7, 8), (8, 9), (9, 10), (10, 11)]
def want_open(c):
    has = lambda *s: all(c >> k & 1 for k in s); o = 0xfff
    for i, p in enumerate(PAIR): o |= has(*p) << (12 + i)
    return o | has(12, 13, 14, 17, 18, 19) << 22 | has(14, 15, 16, 19, 20, 21) << 23 | has(22, 23) << 24
def want_level(c): return 0 if c & 0xfff != 0xfff else 1 if c >> 12 & 0x3ff != 0x3ff else 2 if c >> 22 & 3 != 3 else 3 if not c >> 24 & 1 else 4
def fail(n, t):
    global bad; bad += 1; print(f"BAD  {n}: {t}")
def run(name, text, card=True):
    d = f"{OUT}/{name}"; os.makedirs(d, exist_ok=True); open(d + "/script.txt", "w").write(text)
    e = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000", UBSAN_OPTIONS="print_stacktrace=1")
    with open(d + "/log.txt", "w") as f:
        try: c = subprocess.run([VH, DATA, d, d + "/script.txt"] + (["cardfile=" + CARD] if card else []), stdout=f, stderr=subprocess.STDOUT, env=e, timeout=240).returncode
        except subprocess.TimeoutExpired: c = 124
    log = open(d + "/log.txt", errors="replace").read()
    for m in re.findall(r"^(?:CHECK|SCRIPT|HANG|MAIN RET|.*runtime error|.*AddressSanitizer|NOMEM|NOVRAM).*", log, re.M)[:3]: fail(name, m)
    if c: fail(name, f"exit code {c}")
    return log
def state(log, n):
    m = re.search(r"STATE " + n + r": level (\d+) cleared (\w+) open (\w+) reach (\w+) day (\d) drivers (\d) rides (\d) map (\d) state (\d+) dirty (\d)", log)
    return dict(zip("level cleared open reach day drivers rides map state dirty".split(), [int(x, 16) if i in (1, 2, 3) else int(x) for i, x in enumerate(m.groups())])) if m else None
def expect(name, what, got, want):
    if got != want: fail(name, f"{what}: {got}, expected {want}")
def check(name, s, c, reach=True):
    if not s: return fail(name, "no state")
    lv = want_level(c); w = dict(level=lv, cleared=c, open=want_open(c), day=int(lv >= 3), drivers=int(lv >= 4), rides=int(lv >= 2), map=int(lv >= 1))
    if reach: w["reach"] = want_open(c)
    for k, v in w.items(): expect(name, k, s[k], v)
TOP = "log MENU screen 0\nwait 2\nset see=1\npress START\nlog MENU screen 1\nwait 1\n"
# looks at the menu of a city (rows, what each does), at the choice of the driver, then plays stage s
def look(rows):
    t = TOP + "press A\nlog MENU screen 2\nwait 1\npress UP\nwait 0.3\nstate rules\npress DOWN\nwait 0.2\npress A\nlog MENU screen 3\nwait 2\n"
    t += "press RIGHT\nwait 0.6\n" * 5 + "press DOWN\nwait 0.6\npress X\nwait 1\nsay driver done\npress B\nlog MENU screen 2\nwait 1\n"
    for r in range(4, rows - 1): t += f"say row {r}\n" + "press DOWN\nwait 0.2\n" * r + "press A\nwait 3\npress B\nwait 1.5\n" + ("press B\nlog MENU screen 1\nwait 1\npress A\nlog MENU screen 2\nwait 1\n")
    return t + "press B\nlog MENU screen 1\nwait 1\n" + "press DOWN\nwait 0.2\n" * 3 + "press A\nlog MENU screen 5\nwait 1\nstate map\n"
def rows_of(c): lv = want_level(c); return 5 + (lv >= 1) + (lv >= 3)
VALUE = {0: 40100, 1: 45100, 7: 8}
def play(s, v, ride, start=0):
    return ("goto 97\nwait 0.3\npress RIGHT\nwait 0.3\n" if ride else "") + f"goto {s}\nwait 0.3\npress A\nlog STAGE state 0 -> 1\nwait 0.5\nset clear={v}\nlog STAGE clear stage {s} \n" + ("wait 1\npress START\nwait 0.6\npress DOWN\npress DOWN\npress A\n" if start else "") + f"log MENU screen 5\nwait 4\nstate after\nshot after\n"
def at(log): return [tuple(map(int, x)) for x in re.findall(r"AT screen (\d+) row (\d+) driver (\d+) ride (\d+) minutes (\d+) day (\d) wait (\d+)", log)]
def check_look(name, log, c):
    check(name, state(log, "rules"), c, False); check(name, state(log, "map"), c)
    lv = want_level(c); m = re.search(r"row (\d+) [^\n]*\n(?:(?!AT ).*\n)*?.*STATE rules", log); expect(name, "last row of the rules", m and int(m[1]), rows_of(c) - 1)
    a = at(log[log.find("STATE rules"):log.find("SAY", log.find("STATE rules"))]); who = {x[2] for x in a if x[0] == 3}; expect(name, "drivers to choose from", sorted(who), [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11][:4] if lv < 4 else sorted({0, 1, 2, 3, 11}))
    expect(name, "vehicles by X", max(x[3] for x in a if x[0] == 3), int(lv >= 2))
    for r in range(4, rows_of(c) - 1):
        b = at(log[log.find(f"say row {r}"):] if f"say row {r}" in log else log[re.search(rf"SAY \[[\d.]+\] row {r}", log).start():])[:r + 4]
        day = lv >= 3 and r == 4; expect(name, f"row {r} leads to", 3 if any(x[0] == 3 for x in b) else 6 if any(x[0] == 6 for x in b) else None, 3 if day else 6)
        if day: expect(name, "ANOTHER DAY", any(x[5] == 1 and x[0] == 3 for x in b), True)
# OPTIONS, the row STAGES & CABS: all open and back. Every record and the step of the unlocking stay, also over a new start
def switch(n, c):
    go = "log MENU screen 1\nwait 0.6\n" + "press DOWN\nwait 0.2\n" * 5 + "press A\nlog OPTIONS screen\nwait 0.5\npress UP\nwait 0.2\npress UP\nwait 0.2\npress %s\nwait 0.2\nshot switch\npress DOWN\nwait 0.2\npress A\nlog OPTIONS left\nwait 3\n" + "press UP\nwait 0.2\n" * 2 + "press A\nlog MENU screen 5\nwait 1\nstate %s\n"
    top = TOP.replace("log MENU screen 1\nwait 1\n", "")
    def is_open(name, s):
        if not s: return fail(name, "no state")
        for k, v in dict(open=ALL, reach=ALL, rides=1, map=1, cleared=c, level=want_level(c), dirty=0).items(): expect(name, k, s[k], v)
    a = run(n + "_open", top + go % ("LEFT", "map")); is_open(n + "_open", state(a, "map"))
    a = run(n + "_back", top + "log MENU screen 1\nwait 0.6\n" + "press DOWN\nwait 0.2\n" * 3 + "press A\nlog MENU screen 5\nwait 1\nstate start\npress B\n" + go.replace("press DOWN\nwait 0.2\n" * 5, "press DOWN\nwait 0.2\n" * 2, 1) % ("RIGHT", "map")); is_open(n + "_back", state(a, "start")); check(n + "_back", state(a, "map"), c)
    expect(n, "saved", state(a, "map") and state(a, "map")["dirty"], 0); print(f"{n}: all open and back to {bin(want_open(c)).count('1')} stages, level {want_level(c)}", flush=True)
def step(i, s, c):
    n = f"{i:02d}_{NAME[s]}"; ride = i % 5 == 4 and want_level(c) >= 2; v = VALUE.get(s, 1200 + 10 * s)
    log = run(n, look(rows_of(c)) + play(s, v, ride, s in (11, 21)))      # START there must not stop anything: the notice would be lost
    check_look(n, log, c); new = c | 1 << s
    a = state(log, "after"); check(n, a, new)
    if a: expect(n, "saved", (a["state"], a["dirty"]), (OK, 0))
    m = re.search(r"STAGE clear stage (\d+) value (\d+) rank (\d+) level (\d) -> (\d)", log); expect(n, "result", m and tuple(int(m[i]) for i in (1, 2, 4, 5)), (s, v, want_level(c), want_level(new)))
    expect(n, "notices", [int(x) for x in re.findall(r"NOTICE (\d)", log)], list(range(want_level(c), want_level(new))))
    print(f"{n:9s} level {want_level(c)} -> {want_level(new)}  open {bin(want_open(new)).count('1'):2d}  rows {rows_of(new)}  notices {re.findall(r'NOTICE (.)', log)}  {m[0] if m else 'no result'}", flush=True)
    return new
# a round in a city: rows down in the rules, driver by RIGHT, the sum in cents
def city(name, c, down, right, x, cents, ending, start="press A\n", rule=""):
    t = TOP + start + "log MENU screen 2\nwait 1\n" + "press DOWN\nwait 0.2\n" * down + "press A\nlog MENU screen 3\nwait 2\n" + "press RIGHT\nwait 0.6\n" * right + "press X\nwait 1.5\n" * x + "press A\nlog MENU start\nlog GAME phase 0 -> 1\nwait 0.5\n" + f"set earn={cents}\nlog RESULT total {cents} \nrepeat 20\npress A\nwait 0.6\nend\n"
    t += "log ENDING city\nwait 3\npress START\nlog ENDING left\nrepeat 12\npress START\nwait 0.6\nend\n" if ending else ""
    log = run(name, t + "log GAME OVER\nlog MENU screen 1\nwait 4\nstate after\n"); a = state(log, "after"); check(name, a, c, False)
    if a: expect(name, "saved", (a["state"], a["dirty"]), (OK, 0))
    expect(name, "ending", "ENDING city" in log, ending); m = re.search(r"MENU start .*", log); r = re.search(r"RESULT total .*", log); print(f"{name}: {m and m[0]}; {r and r[0]}; ending {'ENDING city' in log}", flush=True)
    return log
OK = 1
if os.path.exists(CARD): os.remove(CARD)
ORDER = [0, 1, 5, 6, 2, 3, 4, 7, 8, 9, 10, 11, 12, 17, 13, 14, 18, 19, 15, 16, 20, 21, 23, 22, 24]; c = 0
log = run("empty", TOP + "press DOWN\nwait 0.2\n" * 3 + "press A\nlog MENU screen 5\nwait 1\nstate map\ngoto 25\npress A\nlog MENU screen 1\nwait 0.5\n"); check("empty", state(log, "map"), 0); m = re.search(r"CARD event.*", log)
s0 = state(log, "map"); OK = s0["state"] if s0 else 1
city("city0_low", c, 0, 0, 0, 90000, False); city("city0_high", c, 0, 1, 0, 2500000, True); city("city0_3min", c, 1, 2, 0, 2500000, False)
for i, s in enumerate(ORDER):
    c = step(i, s, c)
    if i == 5: switch("switch0", c)
    if s == 11: city("city1", c, 0, 0, 1, 2500000, True); switch("switch1", c)            # level 1: X must not change the car
    if s == 21: city("city2", c, 0, 0, 2, 2500000, True)
    if s == 22: city("city3_day", c, 4, 3, 0, 2500000, True)
    if s == 24: city("city4_all", c, 4, 5, 3, 2500000, True)
log = run("again", look(rows_of(c)) + play(0, 41000, 0)); check_look("again", log, c); check("again", state(log, "after"), c); expect("again", "notices", re.findall(r"NOTICE (\d)", log), [])
print(f"{'OK' if not bad else 'NOT OK'}, {bad} differences; logs in {OUT}"); sys.exit(1 if bad else 0)
