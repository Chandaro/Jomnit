"""Motorbike fall detector: runs fall_model.bin with only numpy (no scikit-learn needed).

Input  : MPU6050-style readings at 200 per second, in BIKE axes
         ax, ay, az in g        (x = forward, y = left, z = up; upright and still = 0, 0, +1)
         gx, gy, gz in deg/s    (rotation around those axes, offset removed)
Output : a fall score 0..1 every 0.1 s, and a confirmed fall (True) when the bike has fallen.

Use from the command line:
    python fallmodel.py example_ride.csv              # whole ride: when is a fall confirmed?
    python fallmodel.py --angles 60 0                 # a bike standing still at roll 60, pitch 0
    python fallmodel.py --values "0.028, 0.125, ..."  # your own 32 numbers

Use in code:
    from fallmodel import FallModel, FallDetector
    model = FallModel("fall_model.bin")
    det = FallDetector(model)
    for ax, ay, az, gx, gy, gz in readings:          # 200 per second
        if det.add(ax, ay, az, gx, gy, gz):
            print("FALL CONFIRMED")
"""
import struct
import sys
from collections import deque

import numpy as np

WIN = 200        # 1 s window at 200 Hz
HOP = 20         # one decision every 0.1 s
LAST = 50        # "lean angle, last 0.25 s" uses the newest 50 readings

FEATURE_NAMES = (
    [f"{c}_{s}" for c in ("ax_g", "ay_g", "az_g", "gx_dps", "gy_dps", "gz_dps") for s in ("mean", "std", "min", "max")]
    + ["amag_mean", "amag_std", "amag_max", "amag_min", "wmag_mean", "wmag_max", "tilt_win", "tilt_last"]
)


class FallModel:
    """The 30-tree random forest stored in fall_model.bin.

    File format (little-endian): b"FRF1", u16 trees, u16 nodes, u16 root index per tree, then per node
    i8 feature (-1 = leaf), f32 threshold (for a leaf: probability of "fall"), u16 left, u16 right.
    At a node: go left if features[feature] <= threshold, else right."""

    def __init__(self, path="fall_model.bin"):
        b = open(path, "rb").read()
        if b[:4] != b"FRF1":
            raise ValueError("not a fall_model.bin file")
        trees, nodes = struct.unpack_from("<HH", b, 4)
        self.roots = struct.unpack_from("<%dH" % trees, b, 8)
        node = np.frombuffer(b, dtype=np.dtype([("f", "<i1"), ("t", "<f4"), ("l", "<u2"), ("r", "<u2")]),
                             count=nodes, offset=8 + 2 * trees)
        self.feat, self.thr = node["f"].astype(int), node["t"]
        self.left, self.right = node["l"].astype(int), node["r"].astype(int)

    def tree_votes(self, f):
        """Each tree's probability of "fall" for one set of 32 numbers."""
        f = np.asarray(f, dtype=np.float32)
        votes = []
        for n in self.roots:
            while self.feat[n] >= 0:
                n = self.left[n] if f[self.feat[n]] <= self.thr[n] else self.right[n]
            votes.append(float(self.thr[n]))
        return votes

    def score(self, f):
        """Fall score 0..1 for one set of 32 numbers (average of the 30 trees)."""
        v = self.tree_votes(f)
        return sum(v) / len(v)


def tilt_deg(x, y, z):
    """Angle between the bike's up axis and gravity: 0 = upright, 90 = on its side."""
    n = max(float(np.sqrt(x * x + y * y + z * z)), 1e-6)
    return float(np.degrees(np.arccos(np.clip(z / n, -1, 1))))


def features(window):
    """The 32 numbers from one second of data: window = array (200, 6) of ax ay az gx gy gz, oldest first."""
    w = np.asarray(window, dtype=np.float64)
    assert w.shape == (WIN, 6), "need 200 readings x 6 values"
    f = np.concatenate([np.stack([w.mean(0), w.std(0), w.min(0), w.max(0)], 1).reshape(-1)])
    am = np.linalg.norm(w[:, :3], axis=1)
    wm = np.linalg.norm(w[:, 3:], axis=1)
    m = w[:, :3].mean(0)
    last = w[-LAST:, :3].mean(0)
    extra = [am.mean(), am.std(), am.max(), am.min(), wm.mean(), wm.max(), tilt_deg(*m), tilt_deg(*last)]
    return np.concatenate([f, extra]).astype(np.float32)


class FallDetector:
    """Streaming two-step detector (the same rule as the phone app and the C header):
    1. trigger: fall score above 0.5 three decisions in a row (0.3 s)
    2. confirm: within 4 s after the trigger, the bike leans over 55 deg for 1 s (10 decisions)."""

    def __init__(self, model):
        self.model = model
        self.buf = deque(maxlen=WIN)
        self.count = 0
        self.run = self.lying = 0
        self.triggered = False
        self.since = 0.0
        self.score = 0.0
        self.tilt = 0.0

    def add(self, ax, ay, az, gx, gy, gz):
        """Add one reading. Returns True at the moment a fall is confirmed."""
        self.buf.append((ax, ay, az, gx, gy, gz))
        self.count += 1
        if self.count < WIN or (self.count - WIN) % HOP:
            return False
        f = features(np.array(self.buf))
        self.score, self.tilt = self.model.score(f), float(f[31])
        if not self.triggered:
            self.run = self.run + 1 if self.score > 0.5 else 0
            if self.run < 3:
                return False
            self.triggered, self.since, self.lying = True, 0.0, 0
        else:
            self.since += 0.1
        self.lying = self.lying + 1 if self.tilt > 55 else 0
        if self.lying >= 10:
            self.triggered, self.run = False, 0
            return True
        if self.since > 4.0:
            self.triggered, self.run = False, 0
        return False


def still_window(roll_deg, pitch_deg, seed=0):
    """One second of a bike standing still at this roll/pitch (with small sensor noise)."""
    r, p = np.radians(roll_deg), np.radians(pitch_deg)
    g = np.array([-np.sin(p), np.cos(p) * np.sin(r), np.cos(p) * np.cos(r)])
    rng = np.random.default_rng(seed)
    w = np.zeros((WIN, 6))
    w[:, :3] = g + rng.normal(0, 0.01, (WIN, 3))
    w[:, 3:] = rng.normal(0, 0.3, (WIN, 3))
    return w


def _show(model, f):
    v = model.tree_votes(f)
    s = sum(v) / len(v)
    print("fall score %.3f  (%d of %d trees say fall)  lean %.0f deg" % (s, sum(x > 0.5 for x in v), len(v), f[31]))
    if s > 0.5:
        print("-> FALL-LIKE" + (" and lying over 55 deg: looks like a fallen bike" if f[31] > 55 else ", but leaning under 55 deg: the phone would not alarm"))
    else:
        print("-> normal")


def main(argv):
    here = __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0] if ("/" in __file__ or "\\" in __file__) else "."
    model = FallModel(here + "/fall_model.bin")
    if len(argv) >= 3 and argv[0] == "--angles":
        _show(model, features(still_window(float(argv[1]), float(argv[2]))))
    elif len(argv) >= 2 and argv[0] == "--values":
        v = [float(x) for x in argv[1].replace(";", ",").replace(" ", ",").split(",") if x]
        if len(v) != 32:
            sys.exit("need exactly 32 numbers, got %d" % len(v))
        _show(model, np.array(v, dtype=np.float32))
    elif len(argv) == 1:
        import csv
        det = FallDetector(model)
        with open(argv[0]) as fh:
            rows = csv.reader(fh)
            head = next(rows)
            idx = [head.index(c) for c in ("ax_g", "ay_g", "az_g", "gx_dps", "gy_dps", "gz_dps")]
            it = head.index("t_s") if "t_s" in head else None
            n = falls = 0
            top = 0.0
            for row in rows:
                if len(row) < len(head):
                    continue
                n += 1
                if det.add(*(float(row[i]) for i in idx)):
                    falls += 1
                    if falls == 1:   # it confirms again every ~1.5 s while the bike stays down
                        print("FALL CONFIRMED at %.1f s" % (float(row[it]) if it is not None else n / 200))
                top = max(top, det.score)
        print("%d readings (%.0f s), highest fall score %.2f, %s" % (n, n / 200, top,
              "no fall" if not falls else "fall confirmed (again %d times while the bike stayed down)" % (falls - 1)))
    else:
        print(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
