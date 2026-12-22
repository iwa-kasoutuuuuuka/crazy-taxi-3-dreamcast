"""Prints the unusual sounds of build/work_audio2/conv_*.json."""
import json, sys, os
from aclib import WORK
for k in sys.argv[1:]:
    R = json.load(open(os.path.join(WORK, "conv_%s.json" % k))); print("==", k, len(R)); T = lambda n, f, key, lim=12: (lambda q: print("--", n, len(q), "\n   " + "\n   ".join("%s %s %s" % (r["file"], r["id"], {a: r.get(a) for a in key}) for r in sorted(q, key=lambda r: r["snr"])[:lim])))([r for r in R if f(r)])
    T("bad", lambda r: r.get("bad"), ["bad"]); T("low SNR", lambda r: r["snr"] < 18, ["snr", "seg10", "corr", "delay", "rms", "peak", "err", "rate", "band", "dur"], 16)
    T("delay", lambda r: abs(r["delay"]) > .2 and r["corr"] > .5, ["snr", "delay", "corr", "rate", "drift"]); T("drift", lambda r: abs(r["drift"]) > .3, ["snr", "drift", "delay", "corr", "rate", "period"])
    T("level", lambda r: abs(r["level"]) > .3, ["snr", "level", "rms", "rate", "lost"]); T("DC", lambda r: abs(r["dc"]) > 3 , ["snr", "dc", "rms"]); T("clip", lambda r: r["clip"] > r["srcclip"] + 20, ["snr", "clip", "srcclip", "n"])
    T("band", lambda r: abs(r["band"][1]) > 2, ["snr", "band", "rate"]); T("duration", lambda r: abs(r["dur"][0] - r["dur"][1]) > .003 and not "pad" in r, ["dur", "rate", "n"]); T("end step", lambda r: abs(r.get("endstep", [0, 0])[1]) > max(600, 2 * abs(r.get("endstep", [0, 0])[0])), ["snr", "endstep", "peak"])
    T("rate lowered", lambda r: r["rate"][1] < .99 * r["rate"][0], ["snr", "rate", "lost"], 30)
    T("loop", lambda r: r.get("round_diff") or r.get("latched") or r.get("seam", 0) > max(2 * r.get("p99", 0), 1.5 * r.get("seam_src", 0)), ["round_diff", "latched", "seam", "seam_src", "p99", "period"]); T("period", lambda r: "period" in r and abs(r["period"][1] / r["period"][0] - 1) > 2e-4, ["period", "rate"], 30)
    T("silent source", lambda r: r["rms"] < 30, ["rms", "peak", "n"])
    S = sorted(R, key=lambda r: -r["nmr"][0]); print("-- most audible noise (nmr mean, worst 5 %); over 0:", sum(r["nmr"][0] > 0 for r in R)); [print("  ", r["file"], r["id"], r["nmr"], "snr", r["snr"], "rms", r["rms"], "peak", r["peak"], "clip", r["clip"], "rate", r["rate"], "vol", r["vol"]) for r in S[:14]]
