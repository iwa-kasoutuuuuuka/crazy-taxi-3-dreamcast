"""The warning may be missing in the first two pictures (its text is made in one and sent in the next); the first block is written more than a second later.
autosave.py VH DATA OUT CARDREAD : called by autosave.sh. Every case is one start of the program with an empty card (or one that comes later) and ends with the power going off. Standard library only."""
import sys, os, re, subprocess
from concurrent.futures import ThreadPoolExecutor
VH, DATA, OUT, READ = sys.argv[1:5]
MENU = "log MENU screen 0\nwait 1.5\npress START\nlog MENU screen 1\nwait 1\n"
START = "press A\nlog MENU screen 2\nwait 1\npress A\nlog MENU screen 3\nwait 2\npress A\nlog GAME phase 0 -> 1\nwait 0.3\n"
CITY = MENU + START
UP = "set timeup=%d\nlog -> 6 time\n"                            # the clock runs out: TIME UP
MASH = "repeat 12\npress A\nwait 0.3\nend\n"
PAUSE = "press START\nwait 0.4\n"; YES = "press A\nwait 0.4\npress UP\nwait 0.3\npress A\n"
STAGE = MENU + "press DOWN\nwait 0.2\n" * 3 + "press A\nlog MENU screen 5\nwait 1\ngoto 0\nwait 0.3\npress A\nlog STAGE state 0 -> 1\nwait 0.5\nset clear=40100\nlog STAGE clear stage 0 \n"
A = ["city 0 90000"]; B = A + ["city 0 80000"]; X = ["stage 0 40100"]
# name, script, what must be on the card when the power goes off, what must not
CASES = [
    ("result_0.5s", CITY + UP % 90000 + "log RESULT total 90000\nwait 0.5\n", A),                          # off as soon as one has read the sum
    ("result_1.5s", CITY + UP % 90000 + "log RESULT total 90000\nwait 1.5\n", A),
    ("result_skipped", CITY + UP % 90000 + "log RESULT total 90000\n" + MASH[:9].replace("12", "3") + "\npress A\nwait 0.2\nend\n", A),
    ("game_over_off", CITY + UP % 90000 + "log GAME OVER\n", A),
    ("menu_off", CITY + UP % 90000 + "log RESULT total 90000\nrepeat 4\npress A\nwait 0.4\nend\nlog GAME OVER\nlog MENU screen 1\n", A),
    ("next_round_at_once", CITY + UP % 90000 + "log RESULT total 90000\nrepeat 4\npress A\nwait 0.4\nend\nlog GAME OVER\nlog MENU screen 1\nwait 1\n" + START + UP % 80000 + "log RESULT total 80000\nwait 0.5\n", B),
    ("ending", CITY + UP % 2500000 + "log ENDING city\nwait 0.5\n", ["city 0 2500000"]),
    ("time_up_retry", CITY + UP % 90000 + "wait 0.3\n" + PAUSE + "press DOWN\nwait 0.3\n" + YES + "wait 2.5\n", A),
    ("time_up_menu", CITY + UP % 90000 + "wait 0.3\n" + PAUSE + "press DOWN\nwait 0.3\npress DOWN\nwait 0.3\n" + YES + "log MENU screen 1\nwait 1\n", A),
    ("time_up_five_buttons", CITY + UP % 90000 + "wait 0.3\npress A+B+X+Y+START\nlog MENU screen 0\nwait 2.5\n", A),
    ("fare_being_counted", "set bot=1\nset botwait=5\nset botmax=1\n" + CITY + "log served 1\nset left=0\nlog -> 6 time\nlog RESULT total\nwait 0.5\n", "result"),
    ("card_out_and_back", "" + CITY + "set card0=unplug\n" + UP % 90000 + "log RESULT total 90000\nwait 1\nshot out\nset card0=plug\nwait 5\n", A),
    ("card_comes_late", "set card0=unplug\n" + CITY + UP % 90000 + "log RESULT total 90000\nwait 1\nshot none\nset card0=plug\nwait 6\n", A),
    ("write_fails_once", CITY + "set card0=wrerr1\n" + UP % 90000 + "log GAME OVER\nlog MENU screen 1\nwait 3\n", A),
    ("stage_clear", STAGE + "wait 2.6\nshot clear\n", X),
    ("stage_map", STAGE + "log MENU screen 5\n", X),
    ("stage_next", STAGE + "log MENU screen 5\nwait 1\npress A\nlog STAGE state 0 -> 1\nset clear=39000\nlog STAGE clear stage\nlog MENU screen 5\n", X + ["stage 0 39000"]),
    ("given_up", CITY + "wait 1\n" + PAUSE + "press DOWN\nwait 0.3\npress DOWN\nwait 0.3\n" + YES + "log MENU screen 1\nwait 4\n", []),      # the round was not finished: no result is shown and there is no record
]
def run(c):
    name, script, want = c; d = f"{OUT}/{name}"; os.makedirs(d); open(d + "/script.txt", "w").write(script); bad = []
    e = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:detect_odr_violation=0:max_malloc_fill_size=100000000", UBSAN_OPTIONS="print_stacktrace=1")
    with open(d + "/log.txt", "w") as f:
        try: k = subprocess.run([VH, DATA, d, d + "/script.txt", f"cardfile={d}/card.bin", "carddelay=300000", "cardlog=2"], stdout=f, stderr=subprocess.STDOUT, env=e, timeout=240).returncode
        except subprocess.TimeoutExpired: k = 124
    log = open(d + "/log.txt", errors="replace").read()
    for m in re.findall(r"^(?:CHECK|SCRIPT|HANG|MAIN RET|.*runtime error|.*AddressSanitizer|NOMEM|NOVRAM).*", log, re.M)[:3]: bad.append(m)
    if k: bad.append(f"exit code {k}")
    card = subprocess.run([READ, d + "/card.bin"], capture_output=True, text=True).stdout.split("\n"); have = [l for l in card if l[:4] in ("city", "stag")]
    if want == "result": want = ["city 0 %s" % m for m in re.findall(r"RESULT total (\d+)", log)]; bad += [] if want and want != ["city 0 0"] else ["no sum"]
    for w in want: bad += [] if w in have else [f"shown, but not on the card: {w}"]
    if sorted(have) != sorted(want) and not bad: bad.append(f"on the card: {have}")
    saves = re.findall(r"HOST save ([\d.]+) to ([\d.]+), (\d+) pictures, (\d+) without", log); quiet = sum(int(s[3]) for s in saves); of = sum(int(s[2]) for s in saves)
    if quiet > 2 * len(saves): bad.append(f"{quiet} of {of} pictures during the writing without the words")
    t = lambda r, g=log: (lambda m: float(m[1]) if m else None)(re.search(r"\[([\d.]+)\] " + r, g)); shown = t("RESULT total") or t("STAGE clear"); w = re.search(r"card 0 written at ([\d.]+)", log)
    safe = f"on the card {float(w[1]) - shown:+.2f} s from the result" if w and shown else ""
    return name, bad, f"{of} pictures while writing", safe
bad = 0
only = os.environ.get("ONLY", "").split()
with ThreadPoolExecutor(int(os.environ.get("JOBS") or 4)) as p:
    for name, b, *t in p.map(run, [c for c in CASES if not only or c[0] in only]): bad += bool(b); print(f"{'BAD ' if b else 'good'} {name:22s} {'; '.join(t)}" + "".join("\n       " + x for x in b))
print(f"{'OK' if not bad else 'NOT OK'}, {bad} cases differ; logs in {OUT}"); sys.exit(1 if bad else 0)
