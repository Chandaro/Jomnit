"""Data for the explainer page (docs/fall_detector_story.html): real rides, the model's decisions
and each tree's vote at every moment, and the first questions of one real tree. Uses the same model
file as the phone app. Writes docs/story_data.js."""
import json, os, struct, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "model_package"))
import fallmodel as fm   # noqa: E402

PLAIN = {
    "ax_g": "forward push", "ay_g": "sideways push", "az_g": "up-down push",
    "gx_dps": "roll speed", "gy_dps": "pitch speed", "gz_dps": "turn speed",
    "mean": "average", "std": "jumpiness", "min": "lowest", "max": "highest",
}
EXTRA = {"amag_mean": "average shaking", "amag_std": "shaking jumpiness", "amag_max": "strongest shake",
         "amag_min": "weakest shake", "wmag_mean": "average spinning", "wmag_max": "fastest spin",
         "tilt_win": "lean angle (last 1 s)", "tilt_last": "lean angle (last 0.25 s)"}
UNIT = {"g": "g", "dps": "°/s"}


def plain(name):
    if name in EXTRA:
        return EXTRA[name]
    ch, unit, stat = name.rsplit("_", 2)[0], name.split("_")[1], name.rsplit("_", 1)[1]
    what = PLAIN[ch + "_" + unit]
    return f"how jumpy the {what} is" if stat == "std" else f"{PLAIN[stat]} {what}"


def unit_of(name):
    if name.startswith("tilt"):
        return "°"
    if name.startswith("w") or "_dps_" in name:
        return "°/s"
    return "g"


def ride(path, label, crash_t):
    d = np.loadtxt(path, delimiter=",", skiprows=1)
    t, x = d[:, 0], d[:, 1:7]
    model = fm.FallModel(os.path.join(ROOT, "model_package", "fall_model.bin"))
    dec = []
    for e in range(fm.WIN, len(x) + 1, fm.HOP):
        f = fm.features(x[e - fm.WIN:e])
        v = model.tree_votes(f)
        dec.append(dict(t=round(float(t[e - 1]), 2), s=round(sum(v) / len(v), 3), lean=round(float(f[31]), 1),
                        shake=round(float(f[26]), 2), spin=round(float(f[29]), 0), up=round(float(f[8]), 2),
                        v=[round(a, 2) for a in v]))
    # raw traces at 25 Hz for drawing
    k = 8
    lean = [round(fm.tilt_deg(*x[i:i + k, :3].mean(0)), 1) for i in range(0, len(x) - k, k)]
    shake = [round(float(np.linalg.norm(x[i:i + k, :3], axis=1).max()), 2) for i in range(0, len(x) - k, k)]
    return dict(label=label, crashT=crash_t, dt=k / 200, lean=lean, shake=shake, dec=dec)


def first_questions(tree=0, depth=3):
    """The first questions of one real tree of the trained forest, in words, with the share of
    "fall" training moments that end up below each answer (from the trained scikit-learn tree)."""
    import joblib
    rf = joblib.load(os.path.join(ROOT, "models", "fall_rf.joblib"))
    tr = rf.estimators_[tree].tree_
    names = fm.FEATURE_NAMES
    def walk(n, d):
        val = tr.value[n][0]
        p = float(val[1] / val.sum())
        if tr.feature[n] < 0 or d == depth:
            return dict(leaf=round(p, 2))
        nm = names[tr.feature[n]]
        return dict(q=plain(nm), thr=round(float(tr.threshold[n]), 2), unit=unit_of(nm), p=round(p, 2),
                    yes=walk(tr.children_left[n], d + 1), no=walk(tr.children_right[n], d + 1))
    return walk(0, 0)


def main():
    lab = os.path.join(ROOT, "data", "lab")
    import csv
    meta = {r["file"]: r for r in csv.DictReader(open(os.path.join(lab, "episodes.csv")))}
    crash = ride(os.path.join(lab, "ep_00002.csv"), "Low-side crash at a rail crossing", float(meta["ep_00002.csv"]["crash_t"]))
    pot = ride(os.path.join(lab, "ep_00007.csv"), "Normal ride with a big pothole", -1)
    tree = first_questions()
    imp = json.load(open(os.path.join(ROOT, "tools", "model_lab_data.json")))["features"]
    importance = [dict(name=plain(f["name"]), share=f["importance"]) for f in imp[:8]]
    cmp_path = os.path.join(ROOT, "tools", "model_compare.json")
    compare = json.load(open(cmp_path)) if os.path.exists(cmp_path) else None
    out = dict(crash=crash, pothole=pot, tree=tree, importance=importance, compare=compare)
    os.makedirs(os.path.join(ROOT, "docs"), exist_ok=True)
    p = os.path.join(ROOT, "docs", "story_data.js")
    with open(p, "w") as f:
        f.write("window.STORY = " + json.dumps(out, separators=(",", ":")) + ";\n")
    print("wrote", p, os.path.getsize(p) // 1024, "KB")
    print(json.dumps(tree, indent=1)[:1500])


if __name__ == "__main__":
    main()
