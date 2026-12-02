"""Checks Vibration and apply_mpu6050 (mpu6050_model.py) with a made-up recording whose content is known.
    python tools/check_vibration.py"""
import sys
from pathlib import Path

import numpy as np
import pandas as pd

sys.path.insert(0, str(Path(__file__).parent))
from mpu6050_model import ACC, FS, GYR, Vibration, apply_mpu6050  # noqa: E402

rng = np.random.default_rng(1)
n = 120 * FS
t = np.arange(n) / FS


def recording(strength):
    """Upright bike, engine shaking at 25 Hz, plus slow braking and turning that must not leak through."""
    x = np.zeros((n, 6))
    x[:, 2] = 1
    x[:, 0] += 0.5 * np.sin(2 * np.pi * 0.3 * t)
    x[:, 5] += 40 * np.sin(2 * np.pi * 0.2 * t)
    x[:, :3] += (strength * np.sin(2 * np.pi * 25 * t))[:, None]
    x[:, 3:] += (10 * strength * np.sin(2 * np.pi * 25 * t))[:, None]
    return x


x = recording(np.linspace(0.02, 0.4, n))
x[:10 * FS] = [0, 0, 1, 0, 0, 0]                       # engine off
x[:10 * FS] += rng.normal(0, 0.002, (10 * FS, 6))
x[60 * FS:70 * FS, :3] = x[60 * FS:70 * FS, :3][:, [0, 2, 1]]   # lying on its side
x[90 * FS, 2] += 12                                    # a knock
v = Vibration([(t + 0.005, x)])


def check(name, ok, info=""):
    print(("ok    " if ok else "FAIL  ") + name, info)
    if not ok:
        check.failed = True


check.failed = False
check("engine-off, lying and knock pieces are skipped", v.skipped["engine_off"] >= 17 and v.skipped["tilted"] >= 17 and v.skipped["knock"] >= 1, v.skipped)
gap = Vibration([(np.r_[t[:n // 2], t[n // 2:] + 3], x)])
check("recording with a gap still works", 0 < len(gap.pieces) <= len(v.pieces), f"{len(gap.pieces)} pieces")

N = 60 * FS
ones = np.ones(N)
slow = np.mean([v.make(ones * 2, ones, rng)[:, :3].std() for _ in range(20)])
fast = np.mean([v.make(ones * 20, ones, rng)[:, :3].std() for _ in range(20)])
check("stronger at speed", fast > 3 * slow, f"{slow:.3f} g at 2 m/s, {fast:.3f} g at 20 m/s")
on = ones.copy(); on[N // 2:] = 0
check("silent when the engine is off", np.abs(v.make(ones * 10, on, rng)[N // 2:]).max() == 0)
y = v.make(ones * 10, ones, rng)
spec = np.abs(np.fft.rfft(y, axis=0)) ** 2
f = np.fft.rfftfreq(N, 1 / FS)
share = spec[f < 5].sum(0) / spec.sum(0)
check("turning and braking do not leak in", share.max() < 0.01, f"{share.max():.2%} of the power is below 5 Hz")

df = pd.DataFrame(np.tile([0, 0, 1.0, 0, 0, 0], (N, 1)), columns=ACC + GYR)
df["fall"] = (np.arange(N) >= N // 2).astype(int)
df["speed_mps"] = 15.0
out = apply_mpu6050(df, np.random.default_rng(3), v, real_share=1.0)
check("apply_mpu6050 output is complete", bool(np.isfinite(out[ACC + GYR].to_numpy()).all()) and len(out) == N)
sys.exit(1 if check.failed else 0)
