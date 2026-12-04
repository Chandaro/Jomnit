# How the fall detector works (in simple words)

Back to the [main README](../README.md). An interactive version with live figures is in
[`fall_detector_story.html`](fall_detector_story.html) (open it in a browser).

![pipeline](../media/pipeline.png)

## 1. The problem

A sensor on the bike measures **forward, sideways and up-down push** (accelerometer) and **roll, pitch and turn
speed** (gyroscope), 200 times a second. From those six numbers the phone must decide: *did the bike just fall?*

The hard part is that normal riding is noisy. A pothole, a rail crossing or a hard brake can shake the sensor
harder than a slow crash. What really separates them is **what happens next**: after a crash the bike ends up
lying on its side.

![pothole vs crash](../media/signals_pothole_vs_crash.png)

## 2. Where the examples came from

Real crashes are dangerous to record, so we built a **physics simulator** (C++ core, shown in Unreal Engine 5.7):
bikes with real geometry, tyres that slide and grip again, suspension, riders who steer and brake like people,
and roads modelled on Cambodia (laterite, potholes, plank bridges, rail crossings, floods, traffic).
Falls are not scripted: they happen when the physics says so. Every ride gets a different bike, rider weight and
sensor position, so the model can't memorise one bike.

| Simulator view | Five bike types |
|---|---|
| ![road](../media/sim_cambodia_road.jpg) | ![showroom](../media/sim_showroom.jpg) |

- **6,000 rides**: 4,000 on Cambodian roads + 2,000 general. 4 of 5 are for learning, 1 of 5 for testing.
- Each ride writes the sensor data plus the **answer key**: the exact moment the crash happened.
- A sensor model adds real MPU6050 effects (noise, offset, range limits).

## 3. Cutting rides into moments

The model does not look at a whole ride. Every **0.1 s** it looks at the **last 1 second** (200 readings) and
sums it up as **32 numbers**: average, jumpiness, lowest and highest of each of the 6 sensor values, plus overall
shaking, spinning, and the lean angle over the last 1 s and the last 0.25 s.

A moment is labelled "fall" if it ends at least 0.5 s after the crash started (by then the bike is clearly going
down). That gives hundreds of thousands of labelled moments.

## 4. Choosing the model

We compared five options on the same rides (1,440 for learning, 360 never seen for testing):

![model comparison](../media/model_comparison.png)

| Option | Moment score (F1) | Size | Notes |
|---|---|---|---|
| Lean-angle rule (no learning) | 0.934 | tiny | misses the early part of falls, slower |
| Logistic regression | 0.942 | tiny | more false "fall" moments |
| One decision tree | 0.927 | 2.5 KB | unstable |
| **Random forest, 30 trees** | **0.977** | **64 KB** | **chosen: accurate, small, fast** |
| Random forest, 150 trees | 0.987 | 837 KB | a little better, 13× bigger |

All five caught every test crash with no false alarms *once the second check (below) is added*; the forest is
the most sure at each moment, which means fewer near-misses and a steadier trigger.

**A random forest** is 30 small decision trees. Each tree asks yes/no questions like *"is the lean angle over
52°?"* or *"is the average up-down push below 0.89 g?"* and ends in "fall" or "no fall". The forest's **fall
score** is the share of trees that say fall (0 to 1).

What the trees look at most:

![importance](../media/feature_importance.png)

## 5. Training, then training again on the hard cases

1. Train **forest v1** on 4 of every 5 rides, each one twice with different sensor variations.
2. Run v1 on **3,000 extra rides** and pick the **450 rides (15%) it found hardest** (near-falls, big bumps).
3. Add those, train **forest v2**. This cut first-stage false triggers by about 60%.
4. Test on **1,196 rides** the model never saw: **348 / 348 crashes caught, 0 / 848 false alarms**
   (441,297 test moments).

## 6. From a score to an alarm: two checks

A single high score is not enough. The phone (and `fallmodel.py`) use two checks:

1. **Trigger**: fall score above 0.5 **three times in a row** (0.3 s).
2. **Confirm**: within 4 s, the bike **lies on its side** (lean over 55°) for **1 second**.

Here is a real simulated crash running through the real model. The 30 dots are the 30 trees voting:

![crash replay](../media/replay_crash.gif)

And a normal ride with a big pothole: the score barely moves and nothing triggers:

![pothole replay](../media/replay_pothole.gif)

(MP4 versions: [crash](../media/replay_crash.mp4), [pothole](../media/replay_pothole.mp4).)

## 7. On the phone

- **Arming**: the app only watches for falls after the bike has been upright for 0.5 s.
- **Quiet wait** (15 s): if you stand the bike up (2 s upright) or tap **I'm OK**, nothing rings.
- **Siren** (30 s): loud alarm, vibration and flashlight with a big **I'm OK** button.
- **Telegram**: your name, a Google Maps link and the location, the ambulance number (119) and the three nearest
  hospitals with a route to each. Retried for about 5 minutes without internet.

## 8. Limits and next steps

- Everything is trained and tested on simulated rides. Record real rides with the app and retrain.
- A public real-crash dataset exists for checking: IFSTTAR powered-two-wheeler falls (Boubezoul et al., 2019).
- A dropped parked bike looks like a fall. Tap I'm OK.

## Try the model yourself

- **In a browser**: open `tools/model_lab.html` (works offline). Move roll/pitch, pick a sample, or test a ride.
- **In Python**: see [`model_package/README.md`](../model_package/README.md).

![model tester](../media/model_tester.jpg)
