"""scen.py OUT_DIR : writes the input scripts for tools/soak/host/script.h (words: docs/SOAK.md)."""
import os, sys, random
O = sys.argv[1]; os.makedirs(O, exist_ok=True)
NUM = [8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3]             # place in the menu -> driver number printed in the log
ORDER = [0, 1, 2, 3, 8, 9, 10, 11, 4, 5, 6, 7]           # cursor of the 12-driver screen -> place
FIRST = [0, 8, 4]; MIN = [0, 3, 5, 10, 0]
class S:
    def __init__(s, name): s.n = name; s.l = []; s('log MENU screen 0', 'wait 1')
    def __call__(s, *a): s.l += a
    def p(s, *b): s.l += ['press ' + x for x in b]
    def rep(s, b, n): s.p(*[b] * n)
    def mode(s): s.p('START'); s('log MENU screen 1')
    def city(s, c, rule, cur, twelve=False):             # from the title to the loading picture
        s.mode(); s.rep('DOWN', c); s.p('A'); s('log MENU screen 2'); s.rep('DOWN', rule); s.p('A'); s('log MENU screen 3')
        s.cursor(cur, twelve); s.p('A')
        s(f'log MENU start city {c} driver {NUM[ORDER[cur] if twelve else FIRST[c] + cur]} minutes {MIN[rule]}')
    def cursor(s, cur, twelve):
        if twelve: s.rep('DOWN', cur // 4)
        s.rep('RIGHT', cur % 4)
    def stage(s, i, cur):
        s.mode(); s.rep('DOWN', 3); s.p('A'); s('log MENU screen 5', f'goto {i}'); s.p('A'); s('log MENU screen 3'); s.cursor(cur, True); s.p('A'); s('log MENU start')
    def replay(s, i): s.mode(); s.rep('DOWN', 4); s.p('A'); s('log MENU screen 5', f'goto {i}'); s.p('A')
    def result(s): s('log RESULT', 'wait 3'); s.p('A'); s('title', 'wait 1')
    def home(s): s.p('B'); s('log MENU screen 1'); s.p('B'); s('log MENU screen 0', 'wait 1')
    def mark(s, k): s('base' if k == 1 else 'same' if k > 1 else 'wait 0')       # rounds 0..3 of the same thing
    def save(s): open(f'{O}/{s.n}.txt', 'w', newline='\n').write('\n'.join(s.l) + '\n')

# ---- every menu path and back
s = S('menus')
for r in range(2):
    if r: s('set unlock=1')
    s.mode(); s.p('B'); s('log MENU screen 0', 'wait 1'); s.mode(); s.p('UP', 'A'); s('title', 'wait 1'); s.mode()
    for c in range(3):
        s.rep('DOWN', c); s.p('A'); s('log MENU screen 2'); s.p('B'); s('log MENU screen 1')     # the cursor stays on the city
        s.p('A'); s('log MENU screen 2'); s.p('UP', 'A'); s('log MENU screen 1')                 # EXIT row
        for rule in range(5 if r else 4):
            s.p('A'); s('log MENU screen 2'); s.rep('DOWN', rule); s.p('A'); s('log MENU screen 3'); s.p('RIGHT', 'RIGHT', 'RIGHT', 'RIGHT', 'LEFT', 'UP', 'DOWN', 'B'); s('log MENU screen 2'); s.p('B'); s('log MENU screen 1')
        s.rep('UP', c)
    s.rep('DOWN', 3); s.p('A'); s('log MENU screen 5')
    for i in range(25): s(f'goto {i}'); s.p('A'); s('log MENU screen 3'); s.p('RIGHT', 'DOWN', 'LEFT', 'UP', 'UP', 'B'); s('log MENU screen 5')
    s('goto 99'); s.p('A'); s('log MENU screen 1'); s.p('A'); s('log MENU screen 5'); s.p('UP', 'UP', 'B'); s('log MENU screen 1')
    s.p('DOWN', 'A'); s('log MENU screen 5', 'goto 99'); s.p('A'); s('log MENU screen 1'); s.p('A'); s('log MENU screen 5'); s.p('B'); s('log MENU screen 1')
    for k in range(2): s.p('DOWN', 'A'); s('log OPTIONS screen'); s.p('DOWN', 'DOWN', 'UP', 'LEFT', 'B'); s('log OPTIONS left')
    s.p('B'); s('log MENU screen 0', 'wait 1')
s.save()

# ---- rounds: drivers x cities x rules, 12 to 30 seconds each; whole rounds, driving by itself
for c in range(3):
    s = S(f'drivers{c}'); s('set unlock=1', 'set demo=1', 'wait 1')
    for d in range(12): s.city(c, d % 5, d, True); s('log GAME phase', 'wait 8', f'set time={4 + d}'); s.result()
    for k in range(4): s.city(c, 0, 0, True); s('log GAME phase', 'wait 5', 'set time=3'); s.result(); s.mark(k)
    s.save()
    for r in range(5): s = S(f'round{c}{r}'); s('set unlock=1', 'set demo=1', 'wait 1', 'set timeout=3000'); s.city(c, r, (c * 4 + r) % 12, True); s.result(); s.save()

# ---- Crazy X
CLEAR = ('set poke=1', 'log STAGE clear', 'log MENU screen 5', 'wait 1')                                                              # goes back to the stage list by itself
def tour_stage(s, i):
    s.stage(i, i % 12); s('log GAME phase', 'log STAGE ask', 'wait 0.5'); s.p('A')                                                       # time up, "Try again?" YES
    s('log GAME phase', 'wait 2', f'set demo={i % 2}', 'set poke=2', 'log STAGE ask', 'wait 0.5'); s.p('UP', 'DOWN', 'A')                # again
    s('log GAME phase', 'wait 5', *CLEAR); s.p('A'); s('log MENU screen 3'); s.p('A'); s('log MENU start', 'log GAME phase')              # same stage from the list
    s('set demo=0', 'wait 0.2'); s.p('START'); s('wait 0.5'); s.p('START'); s('wait 0.2', 'set poke=3', 'log STAGE ask', 'wait 0.5'); s.p('DOWN', 'A'); s('log MENU screen 5', 'wait 1', 'title', 'wait 1')       # NO
for q in range(5):
    s = S(f'crazyx{q}'); s('set demo=0', 'set timeout=900')
    for i in range(q * 5, q * 5 + 5): tour_stage(s, i)
    for k in range(4): s.stage(q * 5, 0); s('wait 6', *CLEAR, 'title', 'wait 1'); s.mark(k)
    s.save()
    s = S(f'crazym{q}'); s(f'set seed={70 + q}', 'set timeout=900')                                                                       # random driving on every stage, and every stage driven by itself
    for i in range(q * 5, q * 5 + 5):
        s('set demo=0'); s.stage(i, (i * 7) % 12); s('log GAME phase', 'monkey drive 70', 'title', 'wait 1')
        s('set demo=1'); s.stage(i, (i * 5) % 12); s('log GAME phase', 'monkey all 60', 'title', 'wait 1')
    s.save()

# ---- replays
s = S('replays'); s('set demo=1')
def watch(s, i):
    s.replay(i); s('log REPLAY', 'log loaded', 'wait 6')
    for b in 'ABXY': s.p(b); s('wait 1.5')
    s('trig 255 0', 'wait 1', 'trig 0 0', 'wait 1', 'trig 0 255', 'wait 1', 'trig 0 0', 'wait 1'); s.p('UP', 'DOWN', 'LEFT', 'RIGHT')
    s('stick 127 0', 'wait 3', 'stick -128 0', 'wait 8', 'stick 0 0', 'wait 1'); s.p('START'); s('wait 1'); s.p('X', 'A', 'Y'); s('wait 1'); s.p('START'); s('wait 2')
    s.p('START'); s('wait 0.5'); s.p('START'); s('wait 0.5'); s.p('START'); s('wait 0.5'); s.p('UP', 'A', 'UP', 'A'); s('log MENU screen 5', 'wait 1'); s.home()
def peek(s, i): s.replay(i); s('log REPLAY', 'log loaded', 'wait 3'); s.p('B', 'START', 'UP', 'A', 'UP', 'A'); s('log MENU screen 5', 'wait 1'); s.home()      # for drives shorter than watch() needs
def to_end(s, i): s.replay(i); s('log REPLAY', 'log loaded', 'stick 127 0', 'log MENU screen 5', 'stick 0 0', 'wait 1'); s.home()
for i in range(6): watch(s, i)
for i in range(6): to_end(s, i)
s.save()
s = S('lastdrive'); s('set demo=1')
for c in (0, 2, 1): s.city(c, 1, 1); s('log GAME phase', 'wait 60', 'set time=5'); s.result(); watch(s, 0); watch(s, 1 + (c + 1) % 3); watch(s, 0); to_end(s, 0)      # another city in between
s('set demo=0')
for i in (5, 9, 18, 24): s.stage(i, 5); s('wait 30', *CLEAR, 'title', 'wait 1'); peek(s, 0); watch(s, 3); peek(s, 0); to_end(s, 0)
s.city(0, 0, 0); s('wait 8'); s.p('START'); s('wait 0.3'); s.p('B'); s('title', 'wait 1'); to_end(s, 0)                # left in the middle
for k in range(4): s.replay(1); s('log loaded', 'wait 5'); s.p('START', 'UP', 'A', 'UP', 'A'); s('log MENU screen 5'); s.home(); s.mark(k)
s.save()

# ---- options, records, save, load, layout B, cards coming and going
s = S('options')
def opt(s, row=5): s.mode(); s.rep('DOWN', row); s.p('A'); s('log OPTIONS screen', 'wait 0.5')
def out(s): s('log OPTIONS left', 'wait 0.2'); s.p('B'); s('title', 'wait 1')
opt(s)
for row in range(3): s.rep('RIGHT', 9); s.rep('LEFT', 10); s.rep('RIGHT', 4); s.p('DOWN')
s.p('RIGHT', 'DOWN', 'A'); s('wait 0.3'); s.p('RIGHT', 'DOWN', 'A'); s('wait 0.3')           # controller setting: B
s.p('DOWN', 'A'); s('wait 0.3')                                                              # sound
for row in range(6): s.rep('RIGHT', 9); s.rep('LEFT', 3); s.p('DOWN')
s.p('A'); s('wait 0.3'); s.p('B'); out(s)
opt(s); s.rep('RIGHT', 3); s.p('UP', 'A'); out(s)
opt(s); s.rep('UP', 2); s.p('A'); s('wait 1')                                                # save & load
s.p('DOWN', 'A'); s('wait 2'); s.p('DOWN', 'A'); s('wait 1'); s.p('RIGHT', 'A'); s('wait 2'); s.p('LEFT', 'RIGHT', 'B', 'B'); s('title', 'wait 1')
for i, x in enumerate(['card0=unplug', 'card0=plug', 'card2=plug', 'card0=free0', 'card0=wrerr2', 'card0=wrerr9', 'card0=ok', 'card0=garble', 'card0=empty', 'card0=rderr', 'card0=ok', 'card0=pull', 'card0=plug', 'card3=plug']):
    s('set ' + x); opt(s); s.p('DOWN', 'RIGHT' if i % 2 else 'LEFT'); s.rep('UP', 3); s('wait 1'); s.p('A'); s('wait 1'); s.p('RIGHT', 'DOWN', 'A'); s('wait 1.5'); s.p('RIGHT', 'A'); s('wait 1.5'); s.p('DOWN', 'A'); s('wait 1.5'); s.p('RIGHT', 'A'); s('wait 1.5'); s.p('B', 'B'); s('wait 0.3'); s.p('B'); s('wait 0.3', 'title', 'wait 1')
opt(s, 6)
for row in range(4): s.rep('RIGHT', 14); s.rep('LEFT', 7); s.p('DOWN')
s.p('A'); out(s)
s.city(1, 0, 2); s('log GAME phase', 'hold A', 'wait 4', 'hold B', 'wait 2', 'hold Y+A', 'wait 1', 'hold -', 'trig 255 0', 'wait 0.5', 'trig 0 255', 'wait 0.5', 'trig 0 0', 'set time=3'); s.result()
s.save()

# ---- buttons at every moment
for b in ('START', 'B', 'A', 'START+A', 'X', 'Y', 'START+B'):
    s = S('mash_' + b.replace('+', '_')); s('set demo=1')
    for c, i in ((0, 0), (1, 1), (2, 2), (3, 0), (3, 4)):
        s.city(c, 0, 0) if c < 3 else s.stage(i, 0)
        s('repeat 150', f'press {b}', 'end', 'title', 'wait 1'); s.replay(i); s('repeat 100', f'press {b}', 'end', 'title', 'wait 1')
    s('repeat 200', f'press {b}', 'end', 'title', 'wait 22', 'repeat 100', f'press {b}', 'end', 'title'); s.save()

# ---- nobody there: demonstrations
s = S('attract'); s('set timeout=3000')
for k in range(12): s('log MENU screen 0', 'wait 1', 'base' if k in (3, 6) else 'same' if k == 9 else 'wait 0')
s.save()
s = S('attract_start')
for k in range(9): s('log loaded', f'wait {[0, 1, 5][k % 3]}'); s.p('START'); s('log MENU screen 0')
s.save()

# ---- the same stages from the back, 20 seconds each, all in one run without going back to the start of the program
def every_stage(s, i, sec):
    s('set demo=0'); s.stage(i, (i * 7) % 12); s('log GAME phase', f'monkey drive {sec}', 'title', 'wait 1')
    s('set demo=1'); s.stage(i, (i * 5) % 12); s('log GAME phase', f'monkey all {sec}', 'title', 'wait 1')
s = S('long2')
for q in range(4, -1, -1):
    s('wait 1', f'set seed={70 + q}', 'set timeout=900')
    for i in range(q * 5, q * 5 + 5): every_stage(s, i, 20)
s.save()

# ---- mixed play with random hands
def mix(s, seed, twelve):                                # twelve: all 12 drivers are open (they stay open until the program ends)
    random.seed(seed); s(f'set seed={seed + 1}', 'set timeout=2500')
    if seed % 2: s('set unlock=1')
    for k in range(12):
        q = random.random(); s(f'set demo={random.randrange(2)}')
        if q < .45: s.city(random.randrange(3), random.randrange(4), random.randrange(4), twelve); s(f'monkey {random.choice(["drive", "drive", "all"])} {random.randrange(20, 200)}', 'title')
        elif q < .7: s.stage(random.randrange(25), random.randrange(12)); s(f'monkey {random.choice(["drive", "all", "wild"])} {random.randrange(20, 150)}', 'title')
        elif q < .85: s.replay(random.randrange(6)); s(f'monkey {random.choice(["all", "wild", "menu"])} {random.randrange(10, 60)}', 'title')
        else: s(f'monkey menu {random.randrange(20, 90)}', 'title')
        s('wait 1')
for seed in range(8): s = S(f'mix{seed}'); mix(s, seed, seed % 2 > 0); s.save()
s = S('long1'); twelve = False                           # five of them in one run
for seed in (0, 1, 2, 4, 5): twelve |= seed % 2 > 0; s('wait 1'); mix(s, seed, twelve)
s.save()
for seed in range(6):
    s = S(f'wild{seed}'); s(f'set seed={seed + 100}', 'set timeout=900')
    if seed % 2: s('set unlock=1')
    for k in range(10): s(f'monkey {["wild", "all", "menu"][k % 3]} 90', 'title', 'wait 1')
    s.save()

# ---- disc, memory and card troubles: the same short tour, machine settings come from the command line
s = S('tour'); s('set demo=1', 'set timeout=1500')
s.city(0, 1, 0); s('log GAME phase', 'wait 12', 'set time=4'); s.result()
s.stage(5, 3); s('log GAME phase', 'wait 3', *CLEAR, 'title', 'wait 1')
s.replay(2); s('log loaded', 'wait 5', 'title', 'wait 1'); opt(s); s.p('RIGHT', 'B'); s('wait 1', 'title', 'wait 1')
s.city(2, 0, 1); s('log GAME phase', 'wait 12', 'set time=4'); s.result(); s.save()

# ---- two old faults that need their own way: a car pack that cannot be read once, result pictures of the stages in the cities
s = S('bug05'); s('set demo=1', 'wait 1', 'set failfile=trafcar.pak:4')
for k in range(2): s.city(0, 0, 0); s('log GAME phase', 'wait 20', 'title', 'wait 1')
s.save()
s = S('bug10'); s('set demo=1')
for i in (22, 23, 24): s.stage(i, 0); s('log GAME phase', 'wait 6', 'set poke=2', 'log STAGE ask', 'wait 0.5', 'title', 'wait 1'); s.stage(i, 0); s('log GAME phase', 'wait 6', *CLEAR, 'title', 'wait 1')
s.save()
