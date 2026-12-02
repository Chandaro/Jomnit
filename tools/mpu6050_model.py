"""Turn the simulator's ideal IMU signal into what a real MPU6050 on a motorcycle reports.

Every episode gets its own random sensor and bike (domain randomization), so the model
learns the fall pattern instead of one exact sensor:
  * rubber mounting pad: a mild 30-60 Hz low-pass on the accelerometer (the simulator's
    crash contacts already have realistic compliance)
  * mounting error: the sensor is rotated a few degrees
  * engine vibration at the firing frequency (from speed and gear), road noise
  * MPU6050 internals: 1 kHz sampling, DLPF ~44 Hz, decimated to 200 Hz,
    bias, scale error, white noise, 16-bit quantisation, clipping at +-16 g / +-2000 dps

Vibration recorded on a real bike can replace the synthetic engine vibration (see Vibration).
Check a recording first:   python tools/mpu6050_model.py ride.csv [more.csv ...]
"""
import numpy as np
from scipy.signal import butter, lfilter, lfilter_zi, sosfiltfilt
from scipy.spatial.transform import Rotation

FS = 200
FS_INT = 1000  # MPU6050 internal rate with the DLPF on
ACC = ["ax_g", "ay_g", "az_g"]
GYR = ["gx_dps", "gy_dps", "gz_dps"]


def _lowpass(x, cutoff, fs, order=2):
    b, a = butter(order, cutoff / (fs / 2))
    zi = lfilter_zi(b, a)[:, None] * x[:1]  # start settled on the first value, no start-up transient
    y, _ = lfilter(b, a, x, axis=0, zi=zi)
    return y


class Vibration:
    """Vibration pieces cut from recordings made on a real bike (phone app CSVs, 200 Hz, bike axes).

    * Only the fast part (above HP_HZ) is kept. Gravity, lean, turns and braking are in the slow part
      and the simulator already makes those, as it does most of the road's effect on the suspension.
    * Only 1 s pieces with the bike upright, the engine running and no hard knock are used.
    * The recordings have no speed, so the pieces are sorted from quiet to strong: a standing bike
      gets quiet ones, a fast one gets strong ones.
    """
    LEN = 200            # 1 s pieces, overlapped by half when they are joined
    HP_HZ = 10.0
    MIN_RMS_G = 0.01     # quieter than this: engine off (a still MPU6050 measures about 0.004 g in total)
    MAX_PEAK_G = 4.0     # stronger than this: a knock or a drop, not vibration
    MAX_TILT = 50.0      # degrees from upright
    V_FULL = 22.0        # m/s at which the strongest pieces are used

    def __init__(self, recordings):
        """recordings: list of (t, x), with t in seconds and x an (N, 6) array in g and deg/s."""
        sos = butter(4, self.HP_HZ / (FS / 2), "high", output="sos")
        pieces, self.seconds, self.skipped = [], 0.0, dict(tilted=0, engine_off=0, knock=0)
        for t, x in recordings:
            cuts = np.flatnonzero(np.abs(np.diff(t) - 1 / FS) > 0.5 / FS) + 1   # lost samples: do not join across them
            for seg in np.split(x, cuts):
                self.seconds += len(seg) / FS
                if len(seg) < 2 * self.LEN:
                    continue
                fast = sosfiltfilt(sos, seg, axis=0)
                for i in range(0, len(seg) - self.LEN + 1, self.LEN // 2):
                    m, v = seg[i:i + self.LEN, :3].mean(0), fast[i:i + self.LEN]
                    tilt = np.degrees(np.arccos(np.clip(m[2] / max(np.linalg.norm(m), 1e-6), -1, 1)))
                    rms = float(np.sqrt((v[:, :3] ** 2).sum(1).mean()))
                    if tilt > self.MAX_TILT:
                        self.skipped["tilted"] += 1
                    elif rms < self.MIN_RMS_G:
                        self.skipped["engine_off"] += 1
                    elif np.abs(v[:, :3]).max() > self.MAX_PEAK_G:
                        self.skipped["knock"] += 1
                    else:
                        pieces.append((rms, v))
        pieces.sort(key=lambda p: p[0])
        self.rms = np.array([p[0] for p in pieces])
        self.pieces = [p[1] for p in pieces]

    @classmethod
    def load(cls, paths):
        import pandas as pd
        recs = []
        for p in paths:
            d = pd.read_csv(p).dropna()
            recs.append((d["t_s"].to_numpy(float), d[ACC + GYR].to_numpy(float)))
        return cls(recs)

    def make(self, speed, on, rng):
        """(N, 6) vibration for a ride. speed: m/s; on: 1 while the engine runs, 0 when it is off."""
        n, hop = len(speed), self.LEN // 2
        out = np.zeros((n + 2 * self.LEN, 6))
        fade = np.sin(np.pi * (np.arange(self.LEN) + 0.5) / self.LEN)[:, None]  # constant power when pieces overlap
        gain = np.r_[np.full(3, rng.uniform(0.7, 1.4)), np.full(3, rng.uniform(0.7, 1.4))]  # other bikes shake more or less
        for i in range(0, n + hop, hop):      # piece centred on sample i
            level = np.clip(speed[min(i, n - 1)] / self.V_FULL + rng.normal(0, 0.1), 0, 1)
            out[i:i + self.LEN] += fade * self.pieces[int(round(level * (len(self.pieces) - 1)))]
        return out[hop:hop + n] * gain * on[:, None]


def apply_mpu6050(df, rng, vibration=None, real_share=0.6):
    """df: one simulated episode (ideal IMU at 200 Hz). Returns a copy with realistic sensor data.

    vibration: optional Vibration. A share of the rides (real_share) then gets real engine vibration;
    the rest keep the synthetic kind, so the model does not learn one single bike.
    """
    out = df.copy()
    n = len(df)
    acc = df[ACC].to_numpy(float)
    gyr = df[GYR].to_numpy(float)
    riding = (df["fall"].to_numpy() == 0)
    speed = df["speed_mps"].to_numpy(float)

    # 1. Rubber mounting pad
    acc = _lowpass(acc, rng.uniform(30, 60), FS)

    # 2. Mounting error: a small fixed rotation
    R = Rotation.from_euler("xyz", rng.normal(0, 3, 3), degrees=True).as_matrix()
    acc = acc @ R.T
    gyr = gyr @ R.T

    # 3. Up-sample to the sensor's internal 1 kHz and add vibration there
    t = np.arange(n) / FS
    ti = np.arange(n * 5) / FS_INT
    acc_i = np.column_stack([np.interp(ti, t, acc[:, k]) for k in range(3)])
    gyr_i = np.column_stack([np.interp(ti, t, gyr[:, k]) for k in range(3)])
    spd_i = np.interp(ti, t, speed)
    run_i = np.interp(ti, t, riding.astype(float))

    real = None
    if vibration is not None and rng.random() < real_share:
        # at a crash the engine stalls, or keeps idling (no speed: quiet pieces)
        on = np.ones(n) if rng.random() < 0.5 else riding.astype(float)
        real = vibration.make(np.where(riding, speed, 0.0), on, rng)
    else:
        # Engine: rpm from speed with a random gearing, firing frequency depends on cylinders
        rpm = np.clip(1300 + spd_i * rng.uniform(120, 320), 1300, 10000)
        fire = rpm / 60 * rng.choice([0.5, 1.0, 2.0])
        phase = 2 * np.pi * np.cumsum(fire) / FS_INT
        engine_on = np.ones_like(run_i) if rng.random() < 0.5 else run_i  # engine stalls at crash or keeps idling
        a_amp = rng.uniform(0.03, 0.5, 3) * np.array([0.7, 0.4, 1.0])
        g_amp = rng.uniform(0.3, 4.0, 3)
        h2 = rng.uniform(0.2, 0.7)
        for k in range(3):
            ph = rng.uniform(0, 2 * np.pi, 2)
            wave = np.sin(phase + ph[0]) + h2 * np.sin(2 * phase + ph[1])
            acc_i[:, k] += engine_on * a_amp[k] * wave
            gyr_i[:, k] += engine_on * g_amp[k] * wave
    # Road / chassis broadband noise grows with speed
    road = rng.uniform(0.01, 0.06) * np.clip(spd_i / 20, 0, 1.5) * run_i
    acc_i += rng.normal(0, 1, acc_i.shape) * road[:, None]

    # 4. MPU6050 white noise (datasheet ~400 ug/sqrt(Hz), 0.005 dps/sqrt(Hz); clone chips are worse)
    acc_i += rng.normal(0, 0.004 * rng.uniform(1, 3), acc_i.shape) * np.sqrt(FS_INT / 2 / 44)
    gyr_i += rng.normal(0, 0.05 * rng.uniform(1, 3), gyr_i.shape) * np.sqrt(FS_INT / 2 / 44)

    # 5. Internal clipping at the ADC, DLPF (~44 Hz), decimate to 200 Hz
    acc_i = np.clip(acc_i, -16, 16)
    gyr_i = np.clip(gyr_i, -2000, 2000)
    acc = _lowpass(acc_i, 44, FS_INT)[::5][:n]
    gyr = _lowpass(gyr_i, 44, FS_INT)[::5][:n]
    if real is not None:  # recorded through a real MPU6050, so it is added after the sensor's own filter
        acc = acc + real[:, :3]
        gyr = gyr + real[:, 3:]

    # 6. Bias and scale error (after a basic calibration), quantisation, clipping
    acc = acc * (1 + rng.normal(0, 0.02, 3)) + rng.normal(0, 0.03, 3)
    gyr = gyr * (1 + rng.normal(0, 0.02, 3)) + rng.normal(0, 1.0, 3)
    acc = np.clip(np.round(acc * 2048) / 2048, -16, 16)     # +-16 g -> 2048 LSB/g
    gyr = np.clip(np.round(gyr * 16.4) / 16.4, -2000, 2000)  # +-2000 dps -> 16.4 LSB/dps

    out[ACC] = acc
    out[GYR] = gyr
    return out


if __name__ == "__main__":
    import sys
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    for path in sys.argv[1:]:
        v = Vibration.load([path])
        half = Vibration.LEN / FS / 2
        print(f"{path}: {v.seconds:.0f} s recorded, about {len(v.pieces) * half:.0f} s usable  (skipped: "
              + ", ".join(f"{k.replace('_', ' ')} {c * half:.0f} s" for k, c in v.skipped.items()) + ")")
        if v.pieces:
            q = np.percentile(v.rms, [5, 50, 95])
            print(f"  vibration: quiet {q[0]:.3f} g, typical {q[1]:.3f} g, strong {q[2]:.3f} g")
