"""Check the MicroPython fall detector (firmware/micropython/falldetect.py + fall_model.bin) on the PC.

Feeds simulated rides through the board code one sample at a time and compares, for every 0.1 s
decision, its score with the Python model, and the time of each confirmed alarm with the test code.
    python tools/check_mpy_detector.py [models_mpy] [data/kh1] [rides]
"""
import sys
import time
from pathlib import Path

import joblib
import numpy as np

root = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(root / "tools"))
sys.path.insert(0, str(root / "firmware" / "micropython"))
from train import CHANNELS, confirmed_alarm, load_episodes, window_features  # noqa: E402
from mpu6050_model import apply_mpu6050  # noqa: E402
from falldetect import Detector  # noqa: E402

mdir = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "models_mpy"
data = sys.argv[2] if len(sys.argv) > 2 else str(root / "data" / "kh1")
n_rides = int(sys.argv[3]) if len(sys.argv) > 3 else 120

model = joblib.load(mdir / "fall_rf.joblib")
rng = np.random.default_rng(7)
eps = load_episodes([data])
pick = rng.choice(len(eps), size=min(n_rides, len(eps)), replace=False)
max_diff, flips, alarm_same, alarm_diff, n_dec = 0.0, 0, 0, 0, 0
t_cpu = 0.0
for i in pick:
    ep = eps[i]
    x = apply_mpu6050(ep["df"], rng, None)[CHANNELS].to_numpy(np.float32)
    X, ends = window_features(x)
    p_py = model.predict_proba(X)[:, 1]
    det = Detector(str(mdir / "fall_model.bin"))
    scores, alarm_dev = [], None
    t0 = time.perf_counter()
    for k, r in enumerate(x):
        if det.add(*map(float, r)) and alarm_dev is None:
            alarm_dev = (k + 1) / 200.0
        if det.count >= 200 and (det.count - 200) % 20 == 0:
            scores.append(det.score)
    t_cpu += time.perf_counter() - t0
    scores = np.array(scores[: len(p_py)])
    d = np.abs(scores - p_py[: len(scores)])
    max_diff = max(max_diff, float(d.max()))
    flips += int(np.sum((scores > 0.5) != (p_py[: len(scores)] > 0.5)))
    n_dec += len(scores)
    t_end = (ends + 1) / 200.0
    conf = confirmed_alarm(p_py > 0.5, t_end, X)
    ref = conf[1] if conf else None
    if (ref is None) == (alarm_dev is None) and (ref is None or abs(ref - alarm_dev) < 0.051):
        alarm_same += 1
    else:
        alarm_diff += 1
        print(f"  differs: {ep['name']} ({ep['type']}): python {ref}, board code {alarm_dev}")

print(f"{len(pick)} rides, {n_dec} decisions: max score difference {max_diff:.5f}, "
      f"decisions on the other side of 0.5: {flips}")
print(f"confirmed alarms: {alarm_same} the same, {alarm_diff} different")
print(f"PC time for the board code: {t_cpu / (n_dec * 20) * 1e6:.1f} us per sample")
