"""mix_cut.py OUTDIR   short WAV files of 20 s out of what mix.sh rendered, each around the loudest 20 s of one group. env OUT, STEMS as in mix_report.py; names of the two renderings: BASE, NEW (base, new)"""
import sys, os, wave
import numpy as np
import mix_report as m
L = [("1_replay_drift_before", "BASE", "replay", "drift"), ("2_replay_drift_after", "NEW", "replay", "drift"), ("3_west_coast_customer", "NEW", "ac", "customers"), ("4_glitter_oasis_horns", "NEW", "jam_lv", "horn/pass"),
     ("5_tunnel_west_coast", "NEW", "tunnel", "room"), ("6_subway_small_apple", "NEW", "subway", "room"), ("7_harbour_ship_horn", "NEW", "harbour", "props"), ("8_result", "NEW", "result", "announcer")]
os.makedirs(sys.argv[1], exist_ok=True); at = {}
for f, n, s, g in L:
    n = os.environ.get(n, n.lower()); P, X, ev, a, b = m.scene(n, s); p = P[g]; k = min(200, len(p)); i = at.setdefault(s, int(np.argmax(np.convolve(p, np.ones(k), "valid"))))
    with wave.open(f"{m.OUT}/{n}/{s}.wav") as w:
        w.setpos(int((a + i / 10) * w.getframerate())); d = w.readframes(20 * w.getframerate()); pr = w.getparams()
    with wave.open(f"{sys.argv[1]}/{f}.wav", "wb") as w: w.setparams(pr); w.writeframes(d)
    print(f, "from %.1f s" % (a + i / 10), len(d) / 4 / pr.framerate, "s", pr[:3])
