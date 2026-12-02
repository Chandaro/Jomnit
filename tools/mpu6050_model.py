"""Turn the simulator's ideal IMU signal into what a real MPU6050 on a motorcycle reports.

Every episode gets its own random sensor and bike (domain randomization), so the model
learns the fall pattern instead of one exact sensor:
  * rubber mounting pad: a mild 30-60 Hz low-pass on the accelerometer (the simulator's
    crash contacts already have realistic compliance)
  * mounting error: the sensor is rotated a few degrees
  * engine vibration at the firing frequency (from speed and gear), road noise
  * MPU6050 internals: 1 kHz sampling, DLPF ~44 Hz, decimated to 200 Hz,
    bias, scale error, white noise, 16-bit quantisation, clipping at +-16 g / +-2000 dps
"""
import numpy as np
from scipy.signal import butter, lfilter, lfilter_zi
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


def apply_mpu6050(df, rng, real_vibration=None):
    """df: one simulated episode (ideal IMU at 200 Hz). Returns a copy with realistic sensor data.

    real_vibration: optional (N, 6) array of vibration recorded on the real bike at 200 Hz
    (accel g, gyro dps, with the mean removed). When given it replaces the synthetic engine vibration.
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

    if real_vibration is not None and len(real_vibration) > 0:
        start = rng.integers(0, max(1, len(real_vibration) - n))
        vib = real_vibration[start:start + n]
        if len(vib) < n:
            vib = np.resize(vib, (n, 6))
        acc += vib[:, :3]
        gyr += vib[:, 3:]
        acc_i = np.column_stack([np.interp(ti, t, acc[:, k]) for k in range(3)])
        gyr_i = np.column_stack([np.interp(ti, t, gyr[:, k]) for k in range(3)])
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

    # 6. Bias and scale error (after a basic calibration), quantisation, clipping
    acc = acc * (1 + rng.normal(0, 0.02, 3)) + rng.normal(0, 0.03, 3)
    gyr = gyr * (1 + rng.normal(0, 0.02, 3)) + rng.normal(0, 1.0, 3)
    acc = np.clip(np.round(acc * 2048) / 2048, -16, 16)     # +-16 g -> 2048 LSB/g
    gyr = np.clip(np.round(gyr * 16.4) / 16.4, -2000, 2000)  # +-2000 dps -> 16.4 LSB/dps

    out[ACC] = acc
    out[GYR] = gyr
    return out
