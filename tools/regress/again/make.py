#!/usr/bin/env python3
"""make.py OUT CLEAR_RUNS   writes the scripts of run.sh into OUT: NAME.txt, and NAME.pairs with a line "ROUND_A ROUND_B STEPS" for each comparison."""
import sys, os, random, shutil
O, C = sys.argv[1:3]; os.makedirs(O, exist_ok=True)
def drive(f, seed, n):                                  # gas, wheel, hop, back, dash: a player without a plan, always the same one
    r = random.Random(seed); at = 1
    with open(f, 'w') as h:
        while at < n:
            k = r.random(); b = []; x = 0 if r.random() < .5 else r.randint(-127, 127); g, z = (255, 0) if k < .8 else (0, 255) if k < .9 else (0, 0)
            if r.random() < .12: b.append('Y')
            if r.random() < .1: b.append('A')
            if r.random() < .08: b.append('B')
            h.write(f'{at} {"+".join(b) or "-"} {x} {z} {g}\n'); at += r.randint(4, 45)
for c in range(3): drive(f'{O}/city{c}.in', 100 + c, 3600)
class S:
    def __init__(s): s.l = []; s.p = []; s('set bot=0', 'set botwait=6', 'log MENU screen 0', 'wait 1', 'press START', 'log MENU screen 1', 'wait 1')
    def __call__(s, *a): s.l += a
    def city(s, c, n, name, f=None): s(f'row {c}', 'wait .3', 'press A', 'log MENU screen 2', 'wait 1', 'row 0', 'press A', 'log MENU screen 3', 'wait 1', 'row 0', 'wait .3', f'arm {f or f"{O}/city{c}.in"} {n} {name}', 'press A', 'played')
    def pause(s, row):                                  # a row of the pause menu, then YES
        s('press START', 'wait .6')
        for _ in range(row): s('press DOWN', 'wait .3')
        s('press A', 'wait .4', 'press UP', 'wait .4')
    def retry(s, f, n, name): s.pause(1); s(f'arm {f} {n} {name}', 'press A', 'played')
    def menu(s, screen=1, row=2): s.pause(row); s('press A', f'log MENU screen {screen}', 'wait 1.5')
    def stages(s): s('row 3', 'wait .3', 'press A', 'log MENU screen 5', 'wait 1.5')
    def stage(s, k, f, n, name): s(f'goto {k}', 'wait .3', f'arm {f} {n} {name}', 'press A', 'played')
    def replays(s): s('row 4', 'wait .3', 'press A', 'log MENU screen 7', 'wait 1', 'row 1', 'press A', 'log MENU screen 5', 'wait 1.5')
    def replay(s, k, n, name): s(f'goto {k}', 'wait .3', f'arm - {n} {name}', 'press A', 'played')
    def back(s): s('press B', 'wait 1.5')
    def pair(s, a, b, n): s.p.append(f'{a} {b} {n}')
    def write(s, name):
        s('quit'); open(f'{O}/{name}.txt', 'w').write('\n'.join(s.l) + '\n'); open(f'{O}/{name}.pairs', 'w').write('\n'.join(s.p) + '\n')
N = 3600
for c in range(3):
    s = S(); f = f'{O}/city{c}.in'; d = (c + 1) % 3
    s.city(c, N, 'first'); s.retry(f, N, 'retry'); s.retry(f, N, 'retry2'); s.menu(); s.city(c, N, 'menu'); s.menu()
    s.city(d, N, 'other'); s.menu(); s.city(c, N, 'after_city'); s.menu(); s.stages(); s.stage(24, '-', 900, 'stage'); s.menu(5); s.back(); s('log MENU screen 1', 'wait 1'); s.city(c, N, 'after_stage')
    for x in ('retry', 'retry2', 'menu', 'after_city', 'after_stage'): s.pair('first', x, N)
    s.write(f'city{c}')
    s = S(); s.city(c, N, 'first'); s.menu(); s.replays(); s.replay(1 + c * 5, 1500, 'rep'); s.pause(3); s('press A', 'log MENU screen 5', 'wait 1.5'); s.back(); s.back(); s('row 0'); s.city(c, N, 'after_replay'); s.menu(); s.back(); s('log MENU screen 0', 'log MOVIE', 'wait 12', 'press START', 'log MENU screen 0', 'wait 1', 'press START', 'log MENU screen 1', 'wait 1'); s.city(c, N, 'after_demo')
    for x in ('after_replay', 'after_demo'): s.pair('first', x, N)
    s.write(f'demo{c}')
def again(s, n, name): s('press START', 'wait .6', 'press DOWN', 'wait .3', 'press A', 'wait .4', 'press UP', 'wait .4', f'arm - {n} {name}', 'press A', 'played')      # AGAIN in the pause menu of a replay
def end(s): s.pause(3); s('press A', 'log MENU screen 5', 'wait 1.5')
for c in range(3):                                      # a replay of the disc, and that of the last drive (row 0)
    k = 1 + c * 5; s = S(); s.replays(); s.replay(k, 2500, 'first'); again(s, 2500, 'again'); end(s); s.replay(1 + (k + 5) % 15, 1000, 'other'); end(s); s.replay(k, 2500, 'list'); end(s); s.back(); s.back()
    s.city(c, N, 'round'); s.menu(); s.replays(); s.replay(k + 1, 2500, 'after_round'); end(s); s.replay(0, 3000, 'own'); again(s, 3000, 'own_again'); end(s); s.replay(0, 3000, 'own_list')
    for x in ('again', 'list', 'after_round'): s.pair('first', x, 2500)
    for x in ('own_again', 'own_list'): s.pair('own', x, 3000)
    s.write(f'rep{c}')
# file of the stage: its place on the map, and a step before the recorded drive (tools/clear) clears it
STAGES = dict(x0=(5, 1215), x1=(8, 3600), x2=(9, 2980), x3=(11, 2590), x4=(13, 2070), x5=(15, 1705), x6=(16, 2570), x7=(18, 2340), x8=(19, 2600), x9=(20, 3600), xa=(21, 2140), xb=(0, 1040), xc=(1, 620), xd=(2, 1835), xe=(3, 1605), xf=(4, 2015),
              xg=(6, 2200), xh=(7, 3600), xi=(10, 1755), xj=(12, 2745), xk=(14, 2775), xl=(17, 3170), xm=(22, 3600), xn=(23, 3600), xo=(24, 3600))
for x, (k, n) in STAGES.items():
    f = f'{O}/{x}.in'; shutil.copy(f'{C}/{x}.txt', f); g = (k + 7) % 25; h = next(y for y in STAGES if STAGES[y][0] == g)
    s = S(); s('set bot=-1'); s.stages(); s.stage(k, f, n, 'first'); s.retry(f, n, 'retry'); s.retry('-', 200, 'fail'); s('set cxtime=2', 'log STAGE state 1 -> 2', 'wait 5', f'arm {f} {n} ask', 'press A', 'played'); s.menu(5); s.stage(k, f, n, 'menu'); s.menu(5)
    s.stage(g, f'{O}/{h}.in', min(1500, STAGES[h][1]), 'other'); s.menu(5); s.stage(k, f, n, 'after_stage'); s.menu(5); s.back(); s('log MENU screen 1', 'wait 1'); s.city(1, 1200, 'city'); s.menu(); s.stages(); s.stage(k, f, n, 'after_city')
    for y in ('retry', 'ask', 'menu', 'after_stage', 'after_city'): s.pair('first', y, n)
    s.write(x)
    s = S(); s('set bot=-1'); s.stages(); s.stage(k, f, n, 'round'); s.menu(5); s.back(); s('log MENU screen 1', 'wait 1'); s.replays(); n = min(n - 60, 3000); s.replay(0, n, 'own'); again(s, n, 'own_again'); end(s); s.replay(0, n, 'own_list')
    for y in ('own_again', 'own_list'): s.pair('own', y, n)
    s.write('o' + x)
