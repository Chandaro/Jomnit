# Motorbike Fall Detection Model

A small model that tells, from a motion sensor on a motorbike, whether the bike has **fallen**.
It is the model inside the Moto Fall Alert phone app (XIAO ESP32-C6 + MPU6050 board, Android app).

| | |
|---|---|
| Type | Random forest, 30 decision trees (18,924 nodes, max depth 10) |
| Input | 6 sensor values, 200 times a second, summarised as 32 numbers per second |
| Output | Fall score 0 to 1, every 0.1 s, plus a "fall confirmed" signal |
| Size | 166 KB (`fall_model.bin`) |
| Trained on | 6,000 simulated rides (4,000 Cambodian roads + 2,000 general), physics simulator |
| Status | Tested on simulated rides and desk tests with the real board. **Not yet validated on real crashes.** |

## Files

| File | What it is |
|---|---|
| `fall_model.bin` | The model (format below). Used by the Android app and `fallmodel.py`. |
| `fallmodel.py` | Runs the model with only Python + numpy. Command line or import. |
| `fall_model.h` | The same model as plain C (for a microcontroller): `fall_update()`. |
| `example_crash.csv` | A simulated ride with a low-side crash at 33.9 s. |
| `example_normal.csv` | A simulated normal ride (no crash). |

## Try it

```
pip install numpy
python fallmodel.py example_crash.csv        # FALL CONFIRMED at 34.8 s
python fallmodel.py example_normal.csv       # no fall
python fallmodel.py --angles 60 0            # bike standing still at roll 60, pitch 0 -> fall-like
python fallmodel.py --values "0.028, 0.125, ... (32 numbers)"
```

## 1. What the sensor must give

An MPU6050 (or any accelerometer + gyroscope) fixed to the bike, read **200 times a second**:

| Value | Unit | Meaning |
|---|---|---|
| `ax, ay, az` | g | acceleration along the bike: **x forward, y left, z up** |
| `gx, gy, gz` | deg/s | rotation speed around the same axes |

* A bike standing upright and still reads about `ax=0, ay=0, az=+1`, gyro about 0.
* If the sensor is mounted another way, **rotate the readings into bike axes first** (the app does
  this with its "Calibrate" button).
* Remove the gyro's own offset (measure the average while the board is still).
* The training data used the MPU6050 at ±16 g, ±2000 deg/s, 44 Hz low-pass filter.

CSV files use the columns `t_s, ax_g, ay_g, az_g, gx_dps, gy_dps, gz_dps`.

## 2. From readings to the 32 numbers

Every 0.1 s, take the **last 1 second (200 readings)** and compute:

| # | Numbers |
|---|---|
| 0-23 | For each of `ax ay az gx gy gz`: average, spread (standard deviation), minimum, maximum |
| 24-27 | Shaking = length of the acceleration vector `sqrt(ax²+ay²+az²)`: average, spread, maximum, minimum |
| 28-29 | Rotation = length of the gyro vector: average, maximum |
| 30 | Lean angle over the whole second: angle between the average acceleration and straight up, in degrees |
| 31 | Lean angle over the newest 0.25 s (50 readings) |

Lean angle = `acos(az / |a|)` in degrees: 0 upright, 90 on its side.
`features()` in `fallmodel.py` is the exact reference.

## 3. The model: fall score

The 30 trees each look at the 32 numbers and give a probability of "fall"; the **fall score** is the
average. Above 0.5 means "looks like a fall". The numbers the trees rely on most are the lean angle
(about 44 %) and the up-down acceleration (about 27 %).

## 4. The decision rule (use this, not the score alone)

A single high score is not an alarm. A fall is **confirmed** only when:

1. **Trigger:** the score is above 0.5 for **3 decisions in a row** (0.3 s), then
2. **Confirm:** within **4 s**, the lean angle (last 0.25 s) stays above **55°** for **1 s**.

This is `FallDetector` in `fallmodel.py`, `fall_update()` in `fall_model.h`, and `FallDetector.kt`
in the app. It ignores potholes, hard braking and bumps that do not leave the bike lying down.
While the bike stays down, it confirms again about every 1.5 s, so act on the first one.

## 5. What the phone app adds around it

* **Arming:** alarms only after the bike has been upright for 2 s (a board lying on a table, or a
  bike already on the ground, never alarms by itself).
* **Quiet wait (15 s):** after a confirmed fall the phone only vibrates; standing the bike back up
  cancels it.
* **Siren + I'M OK countdown (30 s)**, then a Telegram message with the location.

## 6. Use it in code

Python:
```python
from fallmodel import FallModel, FallDetector
det = FallDetector(FallModel("fall_model.bin"))
for ax, ay, az, gx, gy, gz in readings:          # 200 per second, bike axes, g and deg/s
    if det.add(ax, ay, az, gx, gy, gz):
        print("fall confirmed")
print(det.score, det.tilt)                       # latest fall score and lean angle
```

C (microcontroller):
```c
#include "fall_model.h"
static float win[FALL_WIN][6];                   // last 200 readings, oldest first
static fall_state_t st = {0};
// every 20 new readings (0.1 s):
if (fall_update(&st, win)) { /* fall confirmed */ }
```

## 7. `fall_model.bin` format

Little-endian:

```
"FRF1"                       4 bytes
trees                        u16  (30)
nodes                        u16  (18,924)
root node of each tree       u16 x trees
each node (9 bytes):         i8 feature, f32 threshold, u16 left, u16 right
```

At a node: if `features[feature] <= threshold` go to `left`, else `right`. A node with
`feature = -1` is a leaf, and its `threshold` is that tree's probability of "fall".
Fall score = average of the 30 leaves reached.

## 8. How good is it?

| Test | Result |
|---|---|
| 1,196 simulated test rides | 348 of 348 crashes confirmed, 0 false alarms in 848 normal rides; alarm a median 1.7 s after the crash starts |
| 40 new simulated Cambodian rides (never seen in training) | 12 of 12 crashes confirmed, 0 false alarms in 28 normal rides |
| Real board on a desk | tip-overs confirmed, standing back up cancels, lying still never alarms by itself |
| Same answers in Python, C, Android, browser | identical scores (differences below 0.000001) |

## 9. Limits

* Trained on **simulated** rides only. Real crashes may look different: test it on your bike before
  trusting it, and retrain with real recordings (the app saves every ride as a CSV).
* It detects a bike that **falls and stays down**. A crash where the bike stays upright (for example
  the rider is thrown off) is not detected.
* A parked bike knocked over looks like a fall (the app's arming and quiet wait reduce this).
* This is a test project, **not a certified safety system**.

Retraining (in the full project): `python tools/train.py data/kh1 data/v6 --pool data/kh_pool`,
then copy `models/` output into the app's `assets/fall_model.bin`.
