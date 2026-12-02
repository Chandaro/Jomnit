"""Writes tools/model_lab_data.json for the Model Lab page (tools/model_lab.html):
model facts, feature importances, the list of rides to test, and Python's own scores for two rides
so the page can show that its in-browser model gives exactly the same answers.
Run: python tools/lab_export.py   (then tools/model_lab.cmd)"""
import csv, glob, json, os, struct
import numpy as np, joblib
import train

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "android", "app", "src", "main", "assets", "fall_model.bin")


def bin_stats(path):
    b = open(path, "rb").read()
    trees, nodes = struct.unpack_from("<HH", b, 4)
    roots = struct.unpack_from("<%dH" % trees, b, 8)
    off = 8 + 2 * trees
    node = [struct.unpack_from("<bfHH", b, off + 9 * i) for i in range(nodes)]

    def depth(n):
        f, _, l, r = node[n]
        return 0 if f < 0 else 1 + max(depth(l), depth(r))

    leaves = sum(1 for n in node if n[0] < 0)
    return {"trees": trees, "nodes": nodes, "leaves": leaves, "maxDepth": max(depth(r) for r in roots), "bytes": len(b)}


def main():
    model = joblib.load(os.path.join(ROOT, "models", "fall_rf.joblib"))
    imp = sorted(zip(train.FEATURE_NAMES, model.feature_importances_), key=lambda x: -x[1])
    rides = []
    with open(os.path.join(ROOT, "data", "lab", "episodes.csv")) as f:
        for r in csv.DictReader(f):
            rides.append({"path": "data/lab/" + r["file"], "kind": "sim", "scenario": r["scenario"],
                          "crash": r["crash_type"], "crashT": float(r["crash_t"]), "confirmT": float(r["confirm_t"]),
                          "duration": float(r["duration_s"]), "bike": r["bike"], "speed": float(r["crash_speed_mps"])})
    for p in sorted(glob.glob(os.path.join(ROOT, "data", "real", "rides", "*.csv"))):
        if os.path.getsize(p) < 20000:
            continue
        rides.append({"path": os.path.relpath(p, ROOT).replace("\\", "/"), "kind": "real",
                      "scenario": "phone recording " + os.path.basename(p)[5:-4].replace("_", " "),
                      "crash": "unknown", "crashT": -1, "confirmT": -1})

    # Python's scores for two rides, to compare with the page's own
    parity = []
    for r in [x for x in rides if x["kind"] == "sim"][:1] + [x for x in rides if x["kind"] == "sim" and x["crash"] != "none"][:1]:
        d = np.loadtxt(os.path.join(ROOT, r["path"]), delimiter=",", skiprows=1)
        F, ends = train.window_features(d[:, 1:7])
        parity.append({"path": r["path"], "scores": [round(float(s), 6) for s in model.predict_proba(F)[:, 1]]})

    # Sample inputs for "Test the model directly": real windows from rides
    def window_at(path, t):
        d = np.genfromtxt(os.path.join(ROOT, path), delimiter=",", skip_header=1, invalid_raise=False)
        d = d[~np.isnan(d).any(1)][:, :7]
        F, ends = train.window_features(d[:, 1:7])
        k = int(np.argmin(np.abs(d[ends, 0] - t)))
        return F[k], d[ends[k], 0]

    sims = [x for x in rides if x["kind"] == "sim"]
    pick = lambda cond: next((x for x in sims if cond(x)), None)
    samples = []

    def add(name, why, path, t):
        f, at = window_at(path, t)
        samples.append({"name": name, "why": why, "source": "%s at %.1f s" % (path, at),
                        "values": [float(v) for v in f], "pythonScore": round(float(model.predict_proba(f[None])[0, 1]), 4)})

    r = pick(lambda x: x["scenario"] == "normal" and x["duration"] > 30)
    add("Riding normally", "upright, road vibration, gentle steering", r["path"], 20)
    r = pick(lambda x: x["scenario"] == "normal_pothole" and x["crash"] == "none")
    if r:
        d = np.loadtxt(os.path.join(ROOT, r["path"]), delimiter=",", skiprows=1)
        hit = d[np.argmax(np.linalg.norm(d[:, 1:4], axis=1)), 0]
        add("Pothole hit", "a big bump, but the bike stays upright", r["path"], hit + 0.3)
    c = pick(lambda x: x["crash"] == "lowside")
    add("Crash: sliding down", "0.6 s into a low-side crash", c["path"], c["crashT"] + 0.6)
    add("Lying on the ground", "a few seconds after the crash, bike on its side", c["path"], min(c["crashT"] + 4, c["duration"] - 0.1))
    tp = pick(lambda x: x["crash"] == "tipover")
    if tp:
        add("Slow tip-over", "bike falls over at walking speed", tp["path"], tp["crashT"] + 0.8)
    real = [x for x in rides if x["kind"] == "real" and "104050" in x["path"]]
    if real:
        add("Your board lying still on its end", "from your phone recording: still, but tilted 80 deg", real[0]["path"], 30)

    out = {"model": bin_stats(BIN), "samples": samples, "features": [{"name": n, "importance": round(float(v), 4)} for n, v in imp],
           "trainedOn": "data/kh1 (4000 Cambodian rides) + data/v6 (2000 generic rides), simulated",
           "simTest": {"crashes": "348 of 348 detected", "normal": "0 false alarms in 848 normal rides",
                       "medianAlarmS": 1.68},
           "rides": rides, "parity": parity}
    path = os.path.join(ROOT, "tools", "model_lab_data.json")
    json.dump(out, open(path, "w"), indent=1)
    # The same data plus the model itself as a script, so model_lab.html also works when opened
    # straight from the folder (browsers block reading files from a page opened that way).
    import base64
    with open(os.path.join(ROOT, "tools", "model_lab_data.js"), "w") as f:
        f.write("// Made by tools/lab_export.py: the fall model (android/.../fall_model.bin) and the lab data.\n")
        f.write("window.LAB_MODEL_B64 = \"%s\";\n" % base64.b64encode(open(BIN, "rb").read()).decode())
        f.write("window.LAB_DATA = %s;\n" % json.dumps(out))
    print("wrote", path, "-", len(rides), "rides,", out["model"])


if __name__ == "__main__":
    main()
