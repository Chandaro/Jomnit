# Motorcycle fall detector for MicroPython (ESP32-C6) - also runs on a PC for testing.
#
# Feed it one sample at a time (200 per second): accelerometer in g and gyro in deg/s, already in
# bike axes (x forward, y left, z up, upright at rest reads 0, 0, +1 g). Every 20 samples (0.1 s)
# it scores the last 1 s with a small random forest (fall_model.bin, made by tools/train.py --mpy)
# and runs the same two-step check as the tests:
#   1. trigger: 3 fall decisions in a row
#   2. confirm: the bike then lies on its side (tilt > 55 deg) for 1 s within 4 s
# add() returns 1 the moment a fall is confirmed, otherwise 0.

import math
import struct

try:
    from array import array
except ImportError:  # very old MicroPython
    from uarray import array

WIN = 200    # samples in a window (1 s)
HOP = 20     # decision every 20 samples (0.1 s)
LAST = 50    # "last 0.25 s" for the lying-down tilt
RAD2DEG = 57.2957795


class Forest:
    """Random forest stored as flat arrays (about 9 bytes per node)."""

    def __init__(self, path="fall_model.bin"):
        with open(path, "rb") as f:
            data = f.read()
        if data[:4] != b"FRF1":
            raise ValueError("not a fall_model.bin file")
        n_trees, n_nodes = struct.unpack_from("<HH", data, 4)
        self.roots = struct.unpack_from("<%dH" % n_trees, data, 8)
        off = 8 + 2 * n_trees
        self.feat = array("b", bytes(n_nodes))
        self.thr = array("f", bytes(4 * n_nodes))
        self.left = array("H", bytes(2 * n_nodes))
        self.right = array("H", bytes(2 * n_nodes))
        for i in range(n_nodes):
            k, t, l, r = struct.unpack_from("<bfHH", data, off + 9 * i)
            self.feat[i] = k
            self.thr[i] = t
            self.left[i] = l
            self.right[i] = r
        self.n_nodes = n_nodes

    def score(self, f):
        feat, thr, left, right = self.feat, self.thr, self.left, self.right
        s = 0.0
        for n in self.roots:
            k = feat[n]
            while k >= 0:
                n = left[n] if f[k] <= thr[n] else right[n]
                k = feat[n]
            s += thr[n]  # leaf: fall probability
        return s / len(self.roots)


def tilt_deg(x, y, z):
    n = math.sqrt(x * x + y * y + z * z)
    if n < 1e-6:
        n = 1e-6
    c = z / n
    if c > 1.0:
        c = 1.0
    elif c < -1.0:
        c = -1.0
    return math.acos(c) * RAD2DEG


class Detector:
    def __init__(self, model_path="fall_model.bin"):
        self.forest = Forest(model_path)
        # Ring buffers: the 6 channels, their squares around a reference (accurate std in 32-bit
        # floats), and the accelerometer / gyro magnitudes.
        self.ch = [array("f", bytes(4 * WIN)) for _ in range(6)]
        self.sq = [array("f", bytes(4 * WIN)) for _ in range(6)]
        self.amag = array("f", bytes(4 * WIN))
        self.asq = array("f", bytes(4 * WIN))
        self.wmag = array("f", bytes(4 * WIN))
        self.ref = [0.0, 0.0, 1.0, 0.0, 0.0, 0.0]  # upright, still
        self.pos = 0
        self.count = 0
        self.f = [0.0] * 32
        self.score = 0.0
        self.tilt = 0.0
        # two-step state
        self.run = 0
        self.lying = 0
        self.triggered = False
        self.since = 0.0

    def add(self, ax, ay, az, gx, gy, gz):
        p = self.pos
        ch, sq, ref = self.ch, self.sq, self.ref
        v = (ax, ay, az, gx, gy, gz)
        for c in range(6):
            x = v[c]
            ch[c][p] = x
            d = x - ref[c]
            sq[c][p] = d * d
        a = math.sqrt(ax * ax + ay * ay + az * az)
        self.amag[p] = a
        self.asq[p] = (a - 1.0) * (a - 1.0)
        self.wmag[p] = math.sqrt(gx * gx + gy * gy + gz * gz)
        self.pos = p + 1 if p + 1 < WIN else 0
        self.count += 1
        if self.count < WIN or (self.count - WIN) % HOP:
            return 0
        return self._decide()

    def features(self):
        f, ch, sq, ref = self.f, self.ch, self.sq, self.ref
        for c in range(6):
            mean = sum(ch[c]) / WIN
            dm = mean - ref[c]
            var = sum(sq[c]) / WIN - dm * dm
            f[c * 4] = mean
            f[c * 4 + 1] = math.sqrt(var) if var > 0 else 0.0
            f[c * 4 + 2] = min(ch[c])
            f[c * 4 + 3] = max(ch[c])
        amean = sum(self.amag) / WIN
        dm = amean - 1.0
        var = sum(self.asq) / WIN - dm * dm
        f[24] = amean
        f[25] = math.sqrt(var) if var > 0 else 0.0
        f[26] = max(self.amag)
        f[27] = min(self.amag)
        f[28] = sum(self.wmag) / WIN
        f[29] = max(self.wmag)
        f[30] = tilt_deg(f[0], f[4], f[8])
        # mean of the newest LAST samples (the ring ends at pos - 1)
        p = self.pos
        m = [0.0, 0.0, 0.0]
        for k in range(3):
            a = ch[k]
            if p >= LAST:
                m[k] = sum(a[p - LAST:p])
            else:
                m[k] = sum(a[:p]) + sum(a[WIN - (LAST - p):])
        f[31] = tilt_deg(m[0] / LAST, m[1] / LAST, m[2] / LAST)
        return f

    def _decide(self):
        f = self.features()
        self.tilt = f[31]
        self.score = self.forest.score(f)
        if not self.triggered:
            self.run = self.run + 1 if self.score > 0.5 else 0
            if self.run >= 3:
                self.triggered = True
                self.since = 0.0
                self.lying = 0
            else:
                return 0
        else:
            self.since += 0.1
        self.lying = self.lying + 1 if f[31] > 55.0 else 0
        if self.lying >= 10:
            self.triggered = False
            self.run = 0
            return 1
        if self.since > 4.0:
            self.triggered = False
            self.run = 0
        return 0
