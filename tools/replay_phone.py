"""Replay a phone recording through the app's exact rules and print what happened, step by step:
arming (upright 2 s), the model's trigger and lying-down confirm, quiet wait, siren.
Run: python tools/replay_phone.py data/real/rides/ride_*.csv"""
import sys, os
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "model_package"))
import fallmodel as fm

GRACE = 15
ARM_DEG = float(os.environ.get("ARM_DEG", 40))      # upright = lean under this
ARM_TICKS = int(os.environ.get("ARM_TICKS", 5))     # for this many decisions (0.1 s each)


def replay(path, model):
    d = np.genfromtxt(path, delimiter=",", skip_header=1, invalid_raise=False)
    d = d[~np.isnan(d).any(1)]
    t, x = d[:, 0], d[:, 1:7]
    det = fm.FallDetector(model)
    armed, up, events = False, 0, []
    lean_min = 999; lean_max = 0; score_max = 0; pending = None
    for i in range(len(x)):
        fell = det.add(*x[i])
        if det.count >= fm.WIN and (det.count - fm.WIN) % fm.HOP == 0:
            lean_min, lean_max = min(lean_min, det.tilt), max(lean_max, det.tilt)
            score_max = max(score_max, det.score)
            up = up + 1 if det.tilt < ARM_DEG else 0
            if not armed and up >= ARM_TICKS:
                armed = True
                events.append((t[i], "armed (upright %.1f s)" % (ARM_TICKS / 10)))
            if pending is not None and up >= 20:     # really stood back up: 2 s upright
                events.append((t[i], "  -> bike stood back up: quiet wait cancelled")); pending = None
            if pending is not None and t[i] - pending >= GRACE:
                events.append((t[i], "  -> SIREN")); pending = None
        if fell:
            if armed:
                armed, up = False, 0
                events.append((t[i], "FALL CONFIRMED -> quiet wait"))
                pending = t[i]
            elif not events or "ignored" not in events[-1][1]:
                events.append((t[i], "fall confirmed but NOT ARMED -> ignored"))
    print(f"\n{os.path.basename(path)}: {t[-1]:.0f} s, lean {lean_min:.0f}..{lean_max:.0f} deg, top score {score_max:.2f}")
    for tt, e in events[:25]:
        print(f"  {tt:7.1f} s  {e}")
    if not events:
        print("  (nothing: never upright for 2 s, never a confirmed fall)")


if __name__ == "__main__":
    m = fm.FallModel(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "model_package", "fall_model.bin"))
    for p in sys.argv[1:]:
        replay(p, m)
