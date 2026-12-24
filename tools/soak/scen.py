"""scen.py OUT_DIR : writes the input scripts for tools/regress/host/script.h (words: docs/SOAK.md)."""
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
        s.mode(); s.rep('DOWN', 3); s.p('A'); s('log MENU screen 5', 'wait .5', 'goto 98'); s.rep('LEFT', 11); s.rep('RIGHT', cur); s(f'goto {i}'); s.p('A'); s('log MENU start')
    def replay(s, i): s.mode(); s.rep('DOWN', 4); s.p('A'); s('log MENU screen 7', 'wait .6'); s.p('DOWN', 'A'); s('log MENU screen 5', f'goto {i}'); s.p('A')
    def result(s): s('log RESULT', 'wait 3'); s.p('A'); s('title', 'wait 1')
    def home(s): s.p('B'); s('log MENU screen 7', 'wait .6'); s.p('B'); s('log MENU screen 1'); s.p('B'); s('log MENU screen 0', 'wait 1')      # from the list of replays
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
    for i in range(25): s(f'goto {i}'); s.p('Y', 'Y')
    s('goto 97'); s.p('RIGHT', 'RIGHT', 'RIGHT', 'RIGHT', 'LEFT', 'LEFT', 'LEFT', 'LEFT'); s('goto 98'); s.p('RIGHT', 'LEFT', 'LEFT')
    s('goto 99'); s.p('A'); s('log MENU screen 1'); s.p('A'); s('log MENU screen 5'); s.p('UP', 'UP', 'B'); s('log MENU screen 1')
    s.p('DOWN', 'A'); s('log MENU screen 7', 'wait .6'); s.p('DOWN', 'A'); s('log MENU screen 5', 'goto 99'); s.p('A'); s('log MENU screen 7'); s.p('A'); s('log MENU screen 5'); s.p('B'); s('log MENU screen 7', 'wait .6'); s.p('B'); s('log MENU screen 1')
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
    s('log GAME phase', 'wait 5', *CLEAR); s.p('A'); s('log MENU start', 'log GAME phase')              # same stage from the list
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
opt(s); s.rep('UP', 3); s.p('A'); s('wait 1')                                                # save & load
s.p('DOWN', 'A'); s('wait 2'); s.p('DOWN', 'A'); s('wait 1'); s.p('RIGHT', 'A'); s('wait 2'); s.p('LEFT', 'RIGHT', 'B', 'B'); s('title', 'wait 1')
for i, x in enumerate(['card0=unplug', 'card0=plug', 'card2=plug', 'card0=free0', 'card0=wrerr2', 'card0=wrerr9', 'card0=ok', 'card0=garble', 'card0=empty', 'card0=rderr', 'card0=ok', 'card0=pull', 'card0=plug', 'card3=plug']):
    s('set ' + x); opt(s); s.p('DOWN', 'RIGHT' if i % 2 else 'LEFT'); s.rep('UP', 4); s('wait 1'); s.p('A'); s('wait 1'); s.p('RIGHT', 'DOWN', 'A'); s('wait 1.5'); s.p('RIGHT', 'A'); s('wait 1.5'); s.p('DOWN', 'A'); s('wait 1.5'); s.p('RIGHT', 'A'); s('wait 1.5'); s.p('B', 'B'); s('wait 0.3'); s.p('B'); s('wait 0.3', 'title', 'wait 1')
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

# ---- the paths a player takes with the pad, one by one (p1..p8, docs/SOAK.md). hear=1, bot=, turn=, lid=: only on the PC (tools/regress/host/bot.h)
def boot(s): s('set hear=1', 'wait 1')
def stage_run(s, i, cur=0): s.stage(i, cur); s('log GAME phase')        # with a customer at the start it is not 0 -> 1

# (5) runs with passengers, seen again from memory, saved, loaded
for name, c, party in (('p5_one', 0, 1), ('p5_many', 1, 3), ('p5_two', 2, 2)):
    s = S(name); boot(s); s('set demo=1'); s.city(c, 3, 1); s('log GAME phase 0 -> 1', f'set bot={party}', 'log GAME phase 1 -> 2', 'log GAME phase 4 -> 1', 'log GAME phase 4 -> 1', 'set bot=-1', 'wait 2')
    s.p('START'); s('wait .5'); s.p('DOWN', 'DOWN', 'A', 'DOWN', 'A'); s('log MENU screen', 'title', 'wait 1')
    s.replay(0); s('log loaded')
    for k in range(20): s('wait 3', f'shot mem{k:02d}')
    s('title'); s.save()
s = S('p5_flee'); boot(s); s('set demo=1'); s.city(0, 3, 1); s('log GAME phase 0 -> 1', 'set bot=1', 'set botwait=1000', 'log GAME phase 2 -> 3', 'set demo=0', 'set bot=-1', 'log -> 5', 'log 5 -> 1', 'wait 3'); s.save()
s = S('p8_check'); boot(s); s('set demo=0', 'set bot=0', 'set botwait=6'); stage_run(s, 22); s('log STAGE', 'wait 12', 'title'); s.save()
for n, i, w in (('p8_1I', 8, 1), ('p8_2I', 20, 1), ('p8_3B', 23, 4), ('p8_SS', 24, 4)):
    s = S(n); boot(s); s('set timeout=700', f'set botwait={w}', 'set bot=0'); stage_run(s, i); s('log STAGE state', 'wait 10', 'title'); s.save()
# saved in three sizes, the program started again (cardfile=), loaded, played; also from the pause menu
def drive_with(s, c, party, n=2, flee=0):
    s('set demo=1'); s.city(c, 3, 1); s('log GAME phase 0 -> 1', f'set bot={party}'); s(*['log GAME phase 4 -> 1'] * n)
    if flee: s('set botwait=1000', 'log -> 5', 'log 5 -> 1')
    s('set bot=-1', 'wait 2'); s.p('START'); s('wait .5'); s.p('DOWN', 'DOWN', 'A', 'DOWN', 'A'); s('log MENU screen', 'wait .5')
def shots(s, w, n, every=3):
    for k in range(n): s(f'wait {every}', f'shot {w}{k:02d}')
def cardscreen(s, last=1): s.mode(); s.rep('DOWN', 4); s.p('A'); s('log MENU screen 7', 'wait .6'); s.p('DOWN', 'A'); s('log MENU screen 5', 'wait 1'); s.rep('DOWN', last); s.p('A'); s('log CARD list', 'wait .5')
def savedrive(s, q): s.p('A'); s('wait .3'); s.rep('DOWN', q); s.p('A'); s('log CARD save A1: error 0', 'wait .5'); s.p('A'); s('log CARD list', 'wait .5')
s = S('p5_save'); boot(s); drive_with(s, 2, 2, 2, 1); s('title', 'wait 1'); cardscreen(s)
for q in range(3): savedrive(s, q)
s('shot list'); s.p('DOWN', 'A'); s('wait .3'); s.p('A'); s('log loaded'); shots(s, 'one', 24); s('title'); s.save()
for q in range(3):
    s = S(f'p5_load{q}'); boot(s); s.mode(); s.rep('DOWN', 4); s.p('A'); s('log MENU screen 7', 'wait .6'); s.p('DOWN', 'A'); s('log MENU screen 5', 'wait 1', 'press A', 'log CARD list', 'wait .5'); s.rep('DOWN', q); s.p('A'); s('wait .3'); s.p('A'); s('log loaded'); shots(s, 'load', 24); s('title'); s.save()
s = S('p5_flee'); boot(s); drive_with(s, 0, 1, 0, 1); s('title', 'wait 1'); s.replay(0); s('log loaded', 'stick 127 0', 'wait 11', 'stick 0 0'); shots(s, 'flee', 25, 1); s('title'); s.save()
# SAVE in the pause menu of the replay of the last drive, then on with the replay from the card
s = S('p5_pause'); boot(s); drive_with(s, 0, 3, 1); s('title', 'wait 1'); s.replay(0); s('log loaded', 'wait 8'); s.p('START'); s('wait .3'); s.p('DOWN', 'DOWN'); s('shot pause'); s.p('A'); s('wait .2', 'shot ask'); s.p('A'); s('log CARD list', 'wait .5')
savedrive(s, 0); s.p('DOWN', 'A'); s('wait .3'); s.p('A'); s('log loaded', 'wait 5'); s.p('START'); s('wait .3'); s.p('DOWN', 'DOWN'); s('shot pause_card'); s.p('DOWN', 'A'); s('wait .3'); s.p('DOWN', 'A'); s('log MENU screen 5', 'wait 1', 'title'); s.save()
RESET = ('hold A+B+X+Y+START', 'wait .3', 'hold -')
def reset(s, name, within=3):                 # the title must come within three seconds; "loading" and "saving" may take longer
    s('seek', *RESET, f'say reset {name}', f'set timeout={within}', 'log MENU screen 0', 'set timeout=400', 'wait 1.2')
# (1) Try again?, chosen with the pad: YES 12 times in all ways, then NO; time up, quick presses, a pause just before
for q, i in enumerate((0, 6, 12, 20, 22, 24)):
    s = S(f'p1_try{q}'); boot(s); s('set demo=0'); s.stage(i, i % 12); s('log GAME phase', 'mem', 'wait .5')
    for k in range(12):
        s('set poke=2', 'log STAGE state 1 -> 2')
        if k % 4 == 1: s.p('START'); s('wait .4'); s.p('START'); s('wait .1')                             # pause under FAILED
        if k % 4 == 2: s('repeat 200' if k == 2 else 'repeat 60', 'press A', 'end')      # mashing through
        elif k % 4 == 3: s('log STAGE ask', 'wait .2'); s.p('DOWN', 'UP', 'UP', 'DOWN', 'START')
        else: s('log STAGE ask', 'wait .3', f'shot ask{k}'); s.p('A')
        s('wait .3', f'shot again{k}', 'wait 3.2'); s('base' if k == 4 else 'same' if k == 8 else 'wait 0')
    s('set poke=2', 'log STAGE ask', 'wait .3'); s.p('DOWN'); s('shot no'); s.p('A'); s('log MENU screen 5', 'wait 1', 'shot list'); s.p('A'); s('log MENU start', 'log GAME phase', 'set poke=2', 'log STAGE ask', 'wait .3'); s.p('UP', 'START'); s('log MENU screen 5', 'wait 1', 'title'); s.save()
# THE WRONG WAY !: driven against the arrow until the sign is there, then FAILED and Try again?; a city until the time is up
for n, i in (('2G', 18), ('3B', 23)):
    s = S('p1_wrong' + n); boot(s); s('set demo=0'); s.stage(i, 0); s('log GAME phase')
    for k in range(2): s('log GAME phase 0 ->' if k else 'wait 0', 'wait 2', 'set turn=1', 'wait .2', 'hold B', 'wait .1', 'hold -', 'trig 0 200', 'log SIGN 2', 'wait .3', f'shot sign{k}', 'set poke=2', 'log STAGE ask', *[x for j in range(6) for x in ('wait .2', f'shot ask{k}{j}')], 'trig 0 0'); s.p('A')
    s('title'); s.save()
s = S('p1_wrongcity'); boot(s); s('set demo=0'); s.city(0, 0, 0); s('log GAME phase', 'set bot=1', 'set botwait=1000', 'log GAME phase 2 -> 3', 'wait 2', 'set turn=1', 'wait .2', 'hold B', 'wait .1', 'hold -', 'trig 0 200', 'log SIGN 2', 'wait .3', 'shot sign', 'set time=1', 'log GAME phase 3 ->', *[x for j in range(6) for x in ('wait .2', f'shot up{j}')], 'title'); s.save()
s = S('p1_mash'); boot(s); s('set demo=0')
for i in (0, 9, 24):
    s.stage(i, 0); s('log GAME phase')
    for k in range(6): s('set poke=2', 'repeat 70', 'press START', 'end', 'wait .4')
    s('title', 'wait 1')
s.save()
# (2) endings left with START at different moments
for q, (c, cur, t) in enumerate(((0, 0, .1), (0, 0, 2.5), (1, 1, 30), (2, 2, 60), (0, 3, 100), (1, 0, 113), (2, 1, 118), (0, 1, 122), (1, 3, 200), (2, 0, 'reset'), (2, 3, 'reset2'))):
    s = S(f'p2_end{q}'); boot(s); s('set demo=1', 'set unlock=1', 'set timeout=700'); s.city(c, 0, cur * 4 % 12 + cur % 4, True); s('log GAME phase', 'wait 2', 'set earn=600000', 'log RESULT', 'wait 3'); s.p('A'); s('log ENDING city')
    if isinstance(t, str):
        s('wait 5' if t == 'reset' else 'wait 1'); s.p(*(['START'] if t == 'reset2' else [])); s('wait .5'); reset(s, 'ending'); s.replay(0); s('log loaded', 'wait 4', 'title'); s.save(); continue
    s(f'wait {t}', 'shot at'); s.p('START'); s('log ENDING left', 'wait .7', 'shot after')
    if q % 2: s.p('START')
    s('log GAME OVER', 'wait .5', 'shot over', 'log MENU screen 1', 'wait .5', 'shot menu'); s.p('A'); s('log MENU screen 2', 'title'); s.city((c + 1) % 3, 0, 0, True); s('log GAME phase', 'wait 3', 'shot next', 'title'); s.save()
s = S('p2_whole'); boot(s); s('set demo=1', 'set timeout=700'); s.city(0, 0, 0); s('log GAME phase', 'wait 2', 'set earn=900000', 'log RESULT', 'wait 3'); s.p('A'); s('log ENDING left', 'log GAME OVER', 'log MENU screen 1', 'title'); s.save()
# (3) options: set with the pad, seen in the next round (ROUND, HEAR, RUMBLE, PAD), then the program started again with the same card (p3_again)
def look(s, w, c=1):
    s('set demo=0'); s.city(c, 0, 0); s('log ROUND', 'log GAME phase', 'wait 1', 'trig 0 255', 'wait 1', 'trig 0 0', 'wait .5', 'hold A', 'wait 1', 'hold B', 'wait 1', 'hold X', 'wait 1', 'hold Y', 'wait 1', 'hold -', 'trig 255 0', 'wait 1', 'trig 0 0', f'shot {w}', 'say ' + w, 'title', 'wait 1')
    s('set demo=1'); s.stage(9, 2); s('log ROUND', 'log GAME phase', 'wait 3', 'title', 'wait 1')
s = S('p3_set'); boot(s); look(s, 'before')
opt(s); s.rep('RIGHT', 3); s.p('DOWN'); s.rep('RIGHT', 4); s.p('DOWN'); s.rep('RIGHT', 4); s.p('DOWN'); s.p('LEFT'); s('shot options'); s.p('DOWN', 'A'); s('wait .4'); s.p('RIGHT'); s('shot control'); s.p('DOWN', 'A'); s('wait .4')
s.p('DOWN', 'A'); s('wait .4'); s.rep('RIGHT', 1); s.p('DOWN'); s.rep('RIGHT', 2); s.p('DOWN'); s.rep('RIGHT', 3); s.p('DOWN'); s.rep('LEFT', 8); s.p('DOWN'); s.rep('LEFT', 2); s.p('DOWN'); s.rep('LEFT', 4); s('shot sound'); s.p('DOWN', 'A'); s('wait .4'); s.p('DOWN', 'DOWN', 'DOWN', 'A'); s('log OPTIONS left', 'log CARD', 'wait 1', 'title', 'wait 1')
look(s, 'after'); look(s, 'after0', 0); look(s, 'after2', 2); s('set demo=1'); s.save()
s = S('p3_again'); boot(s); look(s, 'again'); look(s, 'again0', 0); look(s, 'again2', 2); opt(s); s('shot again_opt'); s.p('B'); s('title'); s.save()
s = S('p3_undo'); boot(s); opt(s); s.rep('RIGHT', 3); s.p('B'); s('log OPTIONS left', 'title', 'wait 1'); look(s, 'undone'); s.save()
s = S('p3_reset'); boot(s); opt(s); s.rep('RIGHT', 3); reset(s, 'o'); look(s, 'after reset', 1); s('wait 3', 'quit') if 0 else s.save()
# (4) the last Crazy X drive from the menu: every kind of stage, cleared, failed and left
for q in range(5):
    s = S(f'p4_x{q}'); boot(s); s('set demo=1')
    for i in range(q * 5, q * 5 + 5):
        s.stage(i, (i * 7 + 2) % 12); s('log GAME phase', 'wait 9', f'shot run{i:02d}', 'wait 3')
        if i % 3 == 0: s('set poke=1', 'log STAGE clear', 'log MENU screen 5', 'wait 1')
        elif i % 3 == 1: s('seek', 'set poke=2', 'log STAGE ask', 'wait .3'); s.p('DOWN', 'A'); s('log MENU screen 5', 'wait 1')
        s('title', 'wait 1'); s.replay(0); s('log loaded', 'wait 3', f'shot rep{i:02d}a', 'wait 8.5', f'shot rep{i:02d}b'); s.p('START'); s('wait .4'); s.p('DOWN', 'A'); s('wait .3'); s.p('DOWN', 'A'); s('wait 3', f'shot rep{i:02d}c', 'stick 127 0', 'log MENU screen 5', 'stick 0 0', 'wait 1', 'title', 'wait 1')
    s.save()
# (6) A+B+X+Y+START from every screen
s = S('p6_menus'); boot(s)
s.mode(); reset(s, 1); s.mode(); s.p('A'); s('log MENU screen 2', 'wait .5'); reset(s, 2); s.mode(); s.p('A'); s('log MENU screen 2'); s.p('A'); s('log MENU screen 3', 'wait .3'); reset(s, 3)
s.mode(); s.rep('DOWN', 3); s.p('A'); s('log MENU screen 5', 'wait .5'); reset(s, 4); s.mode(); s.rep('DOWN', 4); s.p('A'); s('log MENU screen 7', 'wait .6'); s.p('DOWN', 'A'); s('log MENU screen 5', 'wait .5'); reset(s, 5)
opt(s); reset(s, 6)
for r in (4, 5, 6): opt(s); s.rep('DOWN', r); s.p('A'); s('wait 1'); reset(s, r)
opt(s, 6); reset(s, 7); s.city(0, 0, 0); s('wait .5'); reset(s, 'loading', 30)
s.city(0, 0, 0); s('log GAME phase', 'wait 1'); reset(s, 'city'); s.city(1, 0, 0); s('log GAME phase', 'wait 1'); s.p('START'); s('wait .3'); reset(s, 'pause'); s.city(1, 0, 0); s('log GAME phase'); s.p('START'); s('wait .3'); s.p('DOWN', 'A'); reset(s, 'pause ask')
s.city(0, 0, 0); s('log GAME phase', 'set time=1', 'log RESULT', 'wait 1'); reset(s, 'result'); s.replay(1); s('log loaded', 'wait 1'); reset(s, 'replay'); s.replay(1); s('log loaded', 'wait 1'); s.p('START'); reset(s, 'replay pause')
s('log loaded', 'wait 1'); s.p('START'); s('log MENU screen 0', 'wait 1')
s.stage(3, 0); s('log GAME phase', 'set poke=2', 'log STAGE state 1 -> 2', 'wait .5'); reset(s, 'failed'); s.stage(3, 0); s('log GAME phase', 'set poke=2', 'log STAGE ask', 'wait .5'); reset(s, 'ask'); s.stage(3, 0); s('log GAME phase', 'set poke=1', 'log STAGE clear', 'wait 1'); reset(s, 'cleared')
s.save()
s = S('p6_over'); boot(s); s('set demo=1'); s.city(0, 0, 0); s('log GAME phase', 'set time=1', 'log RESULT', 'wait 3'); s.p('A'); s('log GAME OVER', 'wait .3'); reset(s, 'over'); s.save()
# the notice: the first row of stages cleared for the first time (set clear= : the stages before count as cleared)
s = S('p6_notice'); boot(s); s('set demo=0')
def notice(s):
    for i in range(12): s.stage(i, 0); s('log GAME phase', 'set poke=1', 'log STAGE clear', *(['log MENU screen 5', 'wait 1', 'title', 'wait 1'] if i < 11 else ['log NOTICE', 'wait 1.5']))
notice(s); s('shot notice'); reset(s, 'notice'); s.save()
s = S('p6_notice2'); boot(s); s('set demo=0'); notice(s); s('press START', 'press A', 'press B', 'log MENU screen 5', 'wait 1', 'title', 'wait 1'); s.city(0, 0, 0); s('log GAME phase', 'title'); s.save()
s = S('p6_card'); boot(s); s('set demo=1', 'set carddelay=400000'); s.city(0, 0, 0); s('log GAME phase', 'wait 25'); s('title', 'wait 1')
cardscreen(s); reset(s, 'card', 3); cardscreen(s); s.p('A'); s('wait .3'); s.p('A'); s('wait .6', 'shot saving'); reset(s, 'saving', 60); s('set carddelay=20000'); cardscreen(s); savedrive(s, 0); reset(s, 'saved')
cardscreen(s); s('shot list'); s.p('A'); s('wait .3', 'shot ask'); reset(s, 'ask', 3); cardscreen(s); s.p('DOWN', 'A'); s('wait .3'); reset(s, 'file', 3); cardscreen(s); s.p('DOWN', 'A'); s('wait .3'); s.p('A'); s('wait .1'); reset(s, 'loading', 30)
s('set carddelay=0'); cardscreen(s); s.p('DOWN', 'A'); s('wait .3'); s.p('A'); s('log loaded', 'wait 3', 'title'); s.save()
s = S('p6_lid'); boot(s); s('set demo=1', 'set carddelay=400000'); s.city(0, 0, 0); s('log GAME phase', 'wait 25', 'set lid=2', 'log LID closed', 'wait .5', 'shot city_paused', 'wait .3'); s.p('START'); s('wait 2', 'shot goes_on', 'title', 'wait 1')
cardscreen(s); s.p('A'); s('wait .3'); s.p('A'); s('wait .6', 'set lid=4', 'wait 2', 'shot lid', 'log LID closed', 'log CARD save A1: error 0', 'wait 1', 'shot saved'); s.p('A'); s('log CARD list', 'wait .5'); s.p('A'); s('wait .3'); s.p('A'); s('wait .6', 'set lid=30', 'log LID closed', 'log CARD save A1: error 0', 'wait 1', 'set carddelay=0'); s.p('A'); s('log CARD list', 'wait .5', 'shot two'); s.p('DOWN', 'A'); s('wait .3'); s.p('A'); s('log loaded', 'wait 4', 'shot plays', 'title', 'wait 1')
s('set carddelay=300000'); opt(s); s.p('RIGHT', 'UP', 'A'); s('wait .1', 'set lid=3', 'log LID closed', 'log CARD', 'title', 'wait 1', 'set carddelay=0'); s.city(1, 0, 0); s('log GAME phase', 'set lid=1', 'log LID closed', 'wait .5'); reset(s, 'lid'); s.save()
# (7) the pause menu, every line
def pz(s, *b): s.p('START'); s('wait .4'); s.p(*b)
for q, kind in enumerate(('city', 'x', 'rep', 'last')):
    s = S(f'p7_{kind}'); boot(s); s('set demo=0', 'mem')
    def enter(first=1):
        if kind == 'city': s.city(1, 0, 0)
        elif kind == 'x': s.stage(9, 3)
        else: s.replay(0 if kind == 'last' else 2)
        s('log loaded' if q > 1 else 'log GAME phase', 'wait 2')
    if kind == 'last': s('set demo=1'); s.city(2, 0, 0); s('log GAME phase', 'wait 40', 'title', 'wait 1', 'set demo=0')
    enter(); pz(s); s('shot menu'); s.p('A'); s('wait .5', 'shot exit'); pz(s, 'START'); s('wait .5', 'shot exit2'); pz(s, 'B', 'X', 'Y'); s('wait .3', 'shot others'); s.p('A'); s('wait .3')
    for k in range(8):
        pz(s, 'DOWN', 'A'); s('wait .2', 'shot ask'); s.p('A'); s('wait .2'); s.p('A'); s('wait .2'); s.p('B'); s('wait .2'); s.p('A', 'UP', 'A'); s('wait 1' if q > 1 else 'log GAME phase', 'wait 1', f'shot again{k}'); s('base' if k == 3 else 'same' if k == 6 else 'wait 0')
    if q < 2:
        s('set hear=1'); pz(s, 'UP', 'RIGHT'); s('shot vib_off'); s.p('LEFT', 'RIGHT', 'START', 'DOWN', 'A'); s('wait 1', 'set hear=0'); pz(s, 'DOWN', 'DOWN', 'A', 'B', 'A', 'DOWN'); s('shot leave')
    else: pz(s, 'UP', 'A'); s('shot leave'); s.p('DOWN')
    s.p('A'); s('log MENU screen 1' if q == 0 else 'log MENU screen 5', 'wait 1', 'shot back', 'title', 'wait 1'); s.save()
# (9) a trouble in every part of the game, and the game goes on afterwards: the lid open (once also in the middle of loading), the controller pulled out for 3 s, the memory card pulled out and put back.
# t(w): the trouble at place w; paused = 1: the drive has stopped with the pause menu, START goes on
def trouble(kind):
    s = S('p9_' + kind); boot(s); s('set demo=1')
    on, off = {'lid': (('set lid=3',), ('log LID closed',)), 'pad': (('set pads=0',), ('wait 3', 'set pads=1')), 'card': (('set card0=pull', 'wait .1', 'set card0=unplug'), ('wait 3', 'set card0=plug'))}[kind]
    def t(w, paused=0):
        s(f'say {w}', *on, 'wait .3' if kind != 'lid' else 'wait 0', f'shot {w}', *off, 'wait .6')
        if paused and kind != 'card': s(f'shot {w}_after'); s.p('START'); s('wait .5')
    def loading(n):             # during the n-th read after the choice
        if kind == 'lid': s(f'set lidread={n}:4')
    t('title'); s('title', 'wait 1'); s.mode(); t('mode'); s.p('A'); s('log MENU screen 2'); t('rules'); s.p('A'); s('log MENU screen 3'); t('driver'); loading(6); s.p('A'); s('log MENU start', *(['log LID closed'] if kind == 'lid' else []), 'log GAME phase'); t('countdown', 1)
    s('wait 12'); t('drive', 1); s('wait 3'); s.p('START'); s('wait .4'); t('pause'); s.p('START'); s('wait 2', 'set time=1', 'log RESULT', 'wait 2'); t('result'); s('log GAME OVER'); t('over'); s('log MENU screen 1', 'title', 'wait 1')
    for n in (1, 30, 80, 86): s.mode(); s.p('DOWN', 'A'); s('log MENU screen 2'); s.p('A'); s('log MENU screen 3', 'wait 1'); loading(n); s.p('A'); s('log MENU start', *(['log LID closed'] if kind == 'lid' else []), 'log GAME phase', 'wait 4', 'title', 'wait 1')      # car, city, textures, people
    s.stage(3, 0); s('log GAME phase', 'wait 2'); t('stage', 1); s('set poke=2', 'log STAGE ask', 'wait .5'); t('again'); s.p('A'); s('wait 3', 'set poke=1', 'log STAGE clear', 'wait .5'); t('cleared'); s('log MENU screen 5', 'wait 1'); t('map'); s('title', 'wait 1')
    s.replay(1); s('log loaded', 'wait 3'); t('replay', 1); s('wait 2', 'title', 'wait 1'); opt(s); t('options'); s.p('B'); s('log OPTIONS left', 'title', 'wait 1'); cardscreen(s); t('card'); s('title', 'wait 1')
    s('set earn=600000'); s.city(0, 0, 0); s('log GAME phase', 'log RESULT', 'wait 3'); s.p('A'); s('log ENDING city'); t('ending'); s('wait 2'); s.p('START'); s('log GAME OVER', 'log MENU screen 1', 'title', 'wait 1')
    s('log REPLAY', 'log loaded', 'wait 3'); t('demo'); s('wait 1'); s.p('START'); s('log MENU screen 0', 'wait 1'); s.city(2, 0, 0); s('log GAME phase', 'wait 3', 'title', 'wait 1'); s.save()
for kind in ('lid', 'pad', 'card'): trouble(kind)
