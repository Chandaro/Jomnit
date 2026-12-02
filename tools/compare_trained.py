"""Compare trained models on simulated rides that none of them has seen. Every model gets exactly the same
sensor readings. Run: python tools/compare_trained.py old=models new=data/r2/model -- data/r2/test_*"""
import glob
import sys
from pathlib import Path

import joblib
import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
import train as T  # noqa: E402


def main():
    cut = sys.argv.index("--")
    models = {}
    for a in sys.argv[1:cut]:
        name, d = a.split("=", 1)
        models[name] = joblib.load(Path(d) / "fall_rf.joblib")
        models[name].n_jobs = 8
    groups = {}
    for pat in sys.argv[cut + 1:]:
        for f in sorted(glob.glob(pat)):
            groups.setdefault(Path(f).name.rsplit("_", 1)[0], []).append(f)
    for g, folders in groups.items():
        rng = np.random.default_rng(2026)
        st = {m: dict(caught=0, false=0, early=0, trig=0, delay=[], tp=0, fp=0, fn=0, miss=[]) for m in models}
        crashes = normal = 0
        for folder in folders:
            for ep in T.load_episodes([folder]):
                X, y, t = T.episode_windows(ep, rng, None)
                crash = ep["type"] != "none"
                crashes += crash
                normal += not crash
                for m, rf in models.items():
                    s = st[m]
                    p = rf.predict_proba(X)[:, 1] > 0.5
                    s["tp"] += int((p & (y == 1)).sum()); s["fp"] += int((p & (y == 0)).sum()); s["fn"] += int((~p & (y == 1)).sum())
                    c, first = T.confirmed_alarm(p, t, X), T.first_alarm(p, t)
                    if not crash:
                        s["false"] += c is not None
                        s["trig"] += first is not None
                    elif c is None:
                        s["miss"].append(f"{ep['name']} ({ep['type']})")
                    elif c[1] < ep["crash_t"]:
                        s["early"] += 1
                    else:
                        s["caught"] += 1
                        s["delay"].append(c[1] - ep["crash_t"])
        print(f"\n{g}: {crashes} crashes, {normal} normal rides, {len(folders)} unseen road networks")
        for m, s in st.items():
            prec, rec = s["tp"] / (s["tp"] + s["fp"]), s["tp"] / (s["tp"] + s["fn"])
            print(f"  {m:5s} caught {s['caught']}/{crashes}  false alarms {s['false']}/{normal}  alarm before the crash {s['early']}  "
                  f"first-stage false triggers {s['trig']}  moments: precision {prec:.4f} recall {rec:.4f} F1 {2 * prec * rec / (prec + rec):.4f}  "
                  f"alarm confirmed after {np.median(s['delay']):.2f} s (95%: {np.percentile(s['delay'], 95):.2f})  missed {s['miss'][:5]}")


if __name__ == "__main__":
    main()
