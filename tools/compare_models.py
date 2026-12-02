"""Compare model types for the fall detector on the same simulated rides (split by ride).

Candidates: a simple lean-angle rule (no learning), logistic regression (a straight-line rule),
one decision tree, the random forest we use (30 trees, depth 10), and a bigger forest.
For each: per-moment accuracy, per-ride result with the lying-down confirmation, size, speed.
Writes tools/model_compare.json for the explainer page.

Run: python tools/compare_models.py data/kh1 data/v6 --rides 1800
"""
import argparse, json, time
from pathlib import Path

import numpy as np
from sklearn.ensemble import RandomForestClassifier
from sklearn.linear_model import LogisticRegression
from sklearn.metrics import f1_score, precision_score, recall_score
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler
from sklearn.tree import DecisionTreeClassifier

import train


class LeanRule:
    """No learning: 'fall' when the lean angle (last 0.25 s) is over 55 degrees."""
    def fit(self, X, y): return self
    def predict_proba(self, X):
        p = (X[:, train.FEATURE_NAMES.index("tilt_last")] > 55).astype(float)
        return np.column_stack([1 - p, p])


def nodes(m):
    if isinstance(m, RandomForestClassifier):
        return sum(e.tree_.node_count for e in m.estimators_)
    if isinstance(m, DecisionTreeClassifier):
        return m.tree_.node_count
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folders", nargs="+")
    ap.add_argument("--rides", type=int, default=1800, help="rides to use (split 80/20 by ride)")
    args = ap.parse_args()
    rng = np.random.default_rng(1)
    eps = train.load_episodes(args.folders)
    eps = [eps[i] for i in rng.permutation(len(eps))[: args.rides]]
    n_test = len(eps) // 5
    test, tr = eps[:n_test], eps[n_test:]

    def windows(lst, k):
        Xs, ys, per = [], [], []
        for ep in lst:
            for _ in range(k):
                X, y, t = train.episode_windows(ep, rng, None)
                Xs.append(X[y >= 0]); ys.append(y[y >= 0]); per.append((ep, X, y, t))
        return np.vstack(Xs), np.concatenate(ys), per

    Xtr, ytr, _ = windows(tr, 1)
    Xte, yte, per = windows(test, 1)
    print(f"{len(tr)} training rides ({len(Xtr)} moments), {len(test)} test rides ({len(Xte)} moments)")

    cands = [
        ("Lean-angle rule (no learning)", LeanRule()),
        ("Straight-line model (logistic regression)", make_pipeline(StandardScaler(), LogisticRegression(max_iter=2000, class_weight="balanced"))),
        ("One decision tree (depth 10)", DecisionTreeClassifier(max_depth=10, min_samples_leaf=20, class_weight="balanced", random_state=0)),
        ("Random forest, 30 trees (our choice)", RandomForestClassifier(n_estimators=30, max_depth=10, min_samples_leaf=20, class_weight="balanced", n_jobs=-1, random_state=0)),
        ("Big random forest, 150 trees, depth 16", RandomForestClassifier(n_estimators=150, max_depth=16, min_samples_leaf=5, class_weight="balanced", n_jobs=-1, random_state=0)),
    ]
    out = []
    for name, m in cands:
        t0 = time.time(); m.fit(Xtr, ytr); fit_s = time.time() - t0
        p = m.predict_proba(Xte)[:, 1] > 0.5
        t0 = time.time()
        for _ in range(3): m.predict_proba(Xte[:2000])
        us = (time.time() - t0) / 6000 * 1e6
        det = crashes = fa = normals = 0
        delays = []
        for ep, X, y, t in per:
            pp = m.predict_proba(X)[:, 1] > 0.5
            conf = train.confirmed_alarm(pp, t, X)
            if ep["type"] == "none":
                normals += 1; fa += conf is not None
            else:
                crashes += 1
                if conf is not None:
                    det += 1; delays.append(conf[1] - ep["crash_t"])
        n = nodes(m)
        r = dict(name=name, precision=round(precision_score(yte, p), 3), recall=round(recall_score(yte, p), 3),
                 f1=round(f1_score(yte, p), 3), crashes=crashes, detected=det, normals=normals, falseAlarms=fa,
                 medianDelayS=round(float(np.median(delays)), 2) if delays else None,
                 nodes=n, sizeKB=round(n * 9 / 1024, 1), microsPerDecision=round(us, 1), trainSeconds=round(fit_s, 1))
        out.append(r)
        print(f"{name:45s} F1 {r['f1']:.3f}  rides: {det}/{crashes} crashes, {fa}/{normals} false alarms  "
              f"size {r['sizeKB']} KB  {us:.1f} us")
    meta = dict(trainRides=len(tr), testRides=len(test), trainMoments=int(len(Xtr)), testMoments=int(len(Xte)),
                fallShare=round(float(ytr.mean()), 3))
    Path(__file__).with_name("model_compare.json").write_text(json.dumps(dict(meta=meta, models=out), indent=1))


if __name__ == "__main__":
    main()
