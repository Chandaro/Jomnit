<div align="center">

# 🏍️ Jomnit · Moto Fall Alert

### When a rider can't call for help, Jomnit does.

**A small sensor on the motorbike and an Android app that notice a crash, check on the rider,<br>and send family the location and the nearest hospitals.**

Its AI learned from 6,000 rides in a physics simulator we built for Cambodian roads, so nobody had to crash to train it.

![ESP32-C6](https://img.shields.io/badge/board-XIAO%20ESP32--C6-E7352C)
![MPU6050](https://img.shields.io/badge/sensor-MPU6050%20200%20Hz-2bd17e)
![Android](https://img.shields.io/badge/app-Android%208%2B%20·%20Kotlin-3DDC84?logo=android&logoColor=white)
![Model](https://img.shields.io/badge/model-random%20forest%2030%20trees-4fa3ff)
![Unreal](https://img.shields.io/badge/simulator-C%2B%2B%20·%20Unreal%205.7-0E1128?logo=unrealengine&logoColor=white)
![Status](https://img.shields.io/badge/status-research%20prototype-ffb300)

<img src="media/sim_crash_behind.gif" width="85%" alt="simulated crash in Unreal">

*Too fast into a turn: the scooter's tyres lose grip and it slides into parked motorbikes. Nothing is scripted; the bike falls when the tyre physics says so. ([MP4](media/sim_crash_behind.mp4))*

### [⬇️ Download the Android app (APK, 1.1 MB)](https://github.com/Chandaro/Jomnit/raw/main/download/MotoFallAlert.apk)

Android 8 or newer · needs the sensor board · [how to set it up](docs/PHONE_SETUP.md)

</div>

---

## Contents

- [Why we built it](#why-we-built-it)
- [What makes it different](#what-makes-it-different)
- [What it does](#what-it-does)
- [The real device](#the-real-device)
- [Results](#results)
- [How the simulator works](#how-the-simulator-works)
- [How the model decides](#how-the-model-decides)
- [On the bike: board + phone](#on-the-bike-board--phone)
- [Nearest hospitals in the alert](#nearest-hospitals-in-the-alert)
- [Quick start](#quick-start)
- [Repository map](#repository-map)
- [Docs](#docs)

## Why we built it

Road crashes killed **at least 1,307 people in Cambodia** from January to October 2026
([National Police, reported by The Star](https://www.thestar.com.my/aseanplus/aseanplus-news/2026/11/03/cambodia-traffic-accidents-claim-over-1300-lives-in-first-10-months-of-2026)).
In the first nine months of 2025, **78% of the people killed were motorcyclists**
([Cambodianess](https://cambodianess.com/index.php/article/five-people-die-on-cambodias-roads-every-day-teaching-children-to-ride-safely-could-help-change-that)).

A rider who crashes alone, at night or on a quiet road, may not be able to reach for a phone. Jomnit is made for that
moment: if the bike goes down and the rider doesn't answer, their family finds out **where they are** and
**where the nearest hospitals are**, without the rider touching anything.

## What makes it different

| | |
|---|---|
| 🇰🇭 **Made for Cambodian roads** | Trained on red laterite, potholes, plank bridges, rail crossings, floods and mixed traffic, not only smooth asphalt |
| 🧪 **Learned without hurting anyone** | Our own physics simulator makes the crashes. Falls aren't scripted: they happen when the tyres lose grip |
| 🧠 **Knows a pothole from a crash** | 30 decision trees read the motion 10 times a second, then the bike must also stay on its side |
| 🤫 **Doesn't cry wolf** | Pick the bike up or tap **I'm OK**, and nobody is messaged |
| 🏥 **Tells family where to go** | Map location, the three nearest of 92 hospitals with routes, and the 119 ambulance number |
| 📴 **Detects without internet** | The AI and the hospital list are on the phone. Only sending the message needs a connection |
| 🔓 **Nothing hidden** | Firmware, app, simulator, training code and the trained model are all in this repository |

## What it does

```mermaid
flowchart LR
    A["🏍️ MPU6050 on the bike<br/>200 readings/s"] -- Bluetooth LE --> B["📱 Phone app<br/>model every 0.1 s"]
    B -->|bike falls and stays down| C["⏳ Quiet wait 15 s<br/>stand bike up = cancel"]
    C -->|still down| D["🚨 Siren 30 s<br/>tap I'm OK = cancel"]
    D -->|no answer| E["📨 Telegram<br/>location + nearest hospitals"]
```

1. A **XIAO ESP32-C6** with an **MPU6050** streams raw motion data (200 Hz, ±16 g, ±2000 °/s) to the phone.
2. The **Android app** runs a **random forest** on the last second of data, ten times a second.
3. When the model triggers **and** the bike stays on its side, the phone waits quietly, then rings, then sends your
   location to a **Telegram group**. A normal drop you pick up from never rings.

## The real device

Jomnit isn't only a simulation. This is the sensor unit we built: small enough to hold in one hand, with its own
rechargeable battery.

<img src="media/device_parts.jpg" alt="The open sensor unit held in one hand, with labels: on/off switch, XIAO ESP32-C6, USB-C charger, battery, MPU-6050 and case">

| Part | Job |
|---|---|
| **MPU-6050** | Measures push and rotation, 200 times a second |
| **XIAO ESP32-C6** | Reads the sensor and sends the data by Bluetooth |
| **Battery** | Powers the unit without a cable |
| **USB-C charger** (4056) | Charges the battery |
| **On/off switch** | Turns the unit on for a ride |
| **Case** | Holds everything together |

<img src="media/device_in_hand.jpg" width="75%" alt="The open sensor unit from another angle">

<sub>The same unit from another angle. The sensor, switch and charger are lifted out of the case to show them.</sub>

## Results

Measured on **1,196 simulated rides the model never saw** (441,297 decisions):

| Crashes caught | False alarms on normal rides | Decision rate | Model size |
|:---:|:---:|:---:|:---:|
| **348 / 348** | **0 / 848** | every **0.1 s** | **166 KB** |

<table>
<tr>
<td width="50%"><img src="media/replay_crash.gif" alt="crash replay"><br><sub><b>Crash:</b> the 30 trees switch to red, the bike stays down → alarm.</sub></td>
<td width="50%"><img src="media/replay_pothole.gif" alt="pothole replay"><br><sub><b>Big pothole:</b> hard shaking, but the trees stay green → nothing happens.</sub></td>
</tr>
</table>

> ⚠️ Tested on simulated rides and on the real board on a desk. **Not yet validated on real crashes.
> This is a student research prototype, not a certified safety device.**

## How the simulator works

> **Is the physics real?** We checked it against known formulas and standards: gravity, cornering, braking, coasting,
> falling, sliding and ISO 8608 road roughness. See **[the checks, the sources and what we estimated](docs/PHYSICS_AND_SOURCES.md)**.

Real crashes are dangerous to record, so the training data comes from a physics simulator: a **C++ core at
1 kHz**, shown live in **Unreal Engine 5.7**.

<table>
<tr>
<td width="50%"><img src="media/sim_ride_behind.gif" alt="riding"><br><sub>Wet red laterite road: another motorbike overtakes on the left, then the scooter crosses a wooden plank bridge (2× speed).</sub></td>
<td width="50%"><img src="media/sim_sidecam.gif" alt="side camera"><br><sub>Side camera: two people on a 125 cc bike ride past an animal crossing the dirt road, then lose grip where it meets the asphalt and fall on their side (lowside, 1.8× speed).</sub></td>
</tr>
<tr>
<td width="50%"><img src="media/sim_showroom.jpg" alt="bike types"><br><sub>The five bike types, left to right: adventure, cruiser, sport, 125 cc commuter, scooter. Each has its own geometry, mass and power.</sub></td>
<td width="50%"><img src="media/sim_cambodia_road.jpg" alt="road"><br><sub>Wet asphalt road with red laterite shoulders; a 125 cc bike carrying a box of cargo.</sub></td>
</tr>
</table>

**What is simulated**

| | |
|---|---|
| 🏍️ **Bike** | real geometry (wheelbase, caster, trail), suspension, round tyre profile, slip + camber thrust, grip that falls off past the peak (highsides), brakes that lock, gyroscopic torque, crash contact points |
| 🧍 **Rider** | follows lanes, balances by countersteering, picks speed by style, brakes for corners, reacts to hazards after 0.7–3 s |
| 🛣️ **Roads** | Phnom Penh streets, national roads on embankments, red laterite with washboard and ruts, village concrete slabs, plank bridges, rail crossings, floods; roughness from ISO 8608 |
| 🌧️ **Conditions** | 40 % wet rides, grip per surface (asphalt, paint, steel rails, mud, gravel, oil), wind gusts |
| 🚗 **Traffic** | motorbikes, cars, tuk-tuks, trucks, wrong-way riders, overtakers, dogs, cows, pedestrians |
| 📡 **Sensor** | an MPU6050 model: noise, bias, range limits, mounted on the seat, tank, tail, headstock or engine |

**Many hazards end as near-falls the rider saves**, which is exactly what the model must *not* alarm on:

![scenarios](media/sim_scenarios.png)

**Every ride is randomised** (bike, rider weight 50–110 kg, tyres, sensor mount, weather):

![randomisation](media/sim_randomisation.png)

<table>
<tr>
<td width="50%"><img src="media/sim_crash_scatter.png" alt="crash scatter"></td>
<td width="50%"><img src="media/sim_crash_types.png" alt="crash types"></td>
</tr>
</table>

More: [docs/SIMULATOR.md](docs/SIMULATOR.md)

## How the model decides

<img src="media/pipeline.png" alt="pipeline">

1. Every 0.1 s, take the **last 1 second** (200 readings × 6 values) and sum it up as **32 numbers**
   (average, jumpiness, min, max of each axis, overall shaking and spin, lean angle).
2. **30 decision trees** each vote *fall* / *no fall*. The **fall score** is the share voting *fall*.
3. **Trigger:** score > 0.5 three times in a row. **Confirm:** the bike lies over 55° for 1 s within 4 s.

<table>
<tr>
<td width="50%"><img src="media/signals_pothole_vs_crash.png" alt="signals"><br><sub>Shaking alone can't tell a pothole from a crash. Lean afterwards can.</sub></td>
<td width="50%"><img src="media/model_comparison.png" alt="comparison"><br><sub>Five models compared. The 30-tree forest: best score that still fits a phone.</sub></td>
</tr>
</table>

<img src="media/feature_importance.png" width="70%" alt="importance">

Full story in simple words: [docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md) ·
interactive version: [docs/fall_detector_story.html](docs/fall_detector_story.html)

## On the bike: board + phone

### The app

<img src="media/app_screens.jpg" alt="Moto Fall Alert app screens">

<sub>Left to right: riding and protected · fall detected (the board was tipped over; the alarm rings in 12 s unless the bike is stood up or I'm OK is tapped) · emergency contact (Telegram) · alarm times and sensor position · phone settings.
One big button on the home screen; everything else lives in Settings and saves automatically.</sub>

### Wiring

| MPU6050 | XIAO ESP32-C6 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | D4 |
| SCL | D5 |

### After a fall

| Time after the fall | What happens | Cancel by |
|---|---|---|
| 0 s | **Fall detected**, vibration | standing the bike up (2 s) or **I'm OK** |
| 15 s | **Are you OK?** siren, vibration, flashlight | **I'm OK** |
| 45 s | **Getting help**: Telegram message + map location + the **3 nearest hospitals** and the 119 ambulance number (retries ~5 min) | – |

Setup guide: [docs/PHONE_SETUP.md](docs/PHONE_SETUP.md)

## Nearest hospitals in the alert

A location alone doesn't tell the family where to send help. So the Telegram alert also names the **three nearest
hospitals**, how far they are, and a **route link** from the crash to each one, plus Cambodia's ambulance number, **119**.

<img src="media/hospital_map.png" alt="Map of the 92 hospitals in the app, with an example crash and its three nearest hospitals">

**What the family receives** (example beside Calmette Hospital, links shortened)

```text
MOTORBIKE CRASH ALERT
Dara's motorbike fell and stayed down, and the rider did not answer the alarm (sent at 14:05).
Location: https://maps.google.com/?q=11.581500,104.917000 (accuracy about 12 m)
Please call or go to them now.

Ambulance: call 119 and tell them where the rider is.

Nearest hospitals (straight line, the road is longer):
1. Calmette Hospital, Phnom Penh, about 0.1 km
   Phone: 023 426 948
   Route: https://www.google.com/maps/dir/...
2. Preah Ket Mealea Hospital, Phnom Penh, about 0.5 km
   Route: https://www.google.com/maps/dir/...
3. Sunrise Japan Hospital, Phnom Penh, about 1.5 km
   Phone: 023 260 151
   Route: https://www.google.com/maps/dir/...
```

**How it works**

1. The app has a list of **92 hospitals in all 25 provinces** inside it, with the position of each one.
2. After a fall, the phone gets its GPS position.
3. It works out the straight-line distance to every hospital and picks the three nearest. This needs **no internet**;
   only sending the message does.
4. The message and a map pin go to the Telegram group.

| Situation | What the message says |
|---|---|
| Location known, in Cambodia | Map link, 119, and the three nearest hospitals |
| No location yet | 119, and "location not available yet" |
| More than 100 km from every hospital in the list (another country) | Map link, and "call the local ambulance" |

**Which hospitals are in the list**

| | |
|---|---|
| ✅ Included | National, provincial and district referral hospitals, and large general private hospitals |
| ❌ Left out | Maternity, children's, eye and cancer hospitals, small clinics and health centres |
| 📍 Positions | 59 from OpenStreetMap, 33 from the Ministry of Health's referral hospital list (2010) |
| ☎️ Phone numbers | Only 5 hospitals, because only numbers on the UK and Australian governments' lists are used: a wrong number costs time |

📋 [Full list by province](docs/HOSPITALS.md) · 🗺️ [Map you can zoom](docs/hospitals.geojson)

> ⚠️ **Limits.** The alert goes to the family: the app does **not** contact hospitals or ambulances itself. A hospital may
> have moved since the list was made, and the nearest one is not always the best for a serious injury.
> **Call 119 first.**

The code: [`Hospitals.kt`](android/app/src/main/java/com/motofall/app/Hospitals.kt) (finds the nearest),
[`AlertText.kt`](android/app/src/main/java/com/motofall/app/AlertText.kt) (writes the message),
[`make_hospitals.py`](tools/make_hospitals.py) (makes the list).

## Quick start

**Try the model without hardware**

```bash
pip install numpy
cd model_package
python fallmodel.py example_crash.csv      # FALL CONFIRMED at 34.8 s
python fallmodel.py example_normal.csv     # no fall
python fallmodel.py --angles 60 0          # bike lying at 60° roll
```

Or open [`tools/model_lab.html`](tools/model_lab.html) in a browser (works offline):

<img src="media/model_tester.jpg" width="70%" alt="model tester">

**Generate data and train (Windows)**

```powershell
.\generate.ps1 -Rides 4000 -Seed 93 -Cambodia -Out data\kh1
python tools\train.py data\kh1 data\v6 --pool data\kh_pool
.\watch.ps1                       # watch it ride in Unreal
```

**Get the app:** [download the APK](https://github.com/Chandaro/Jomnit/raw/main/download/MotoFallAlert.apk), or build it with
`android\build_apk.cmd` (Android SDK + JDK 17). It's a test build, not from the Play Store, so Android asks you to allow the install.

## Repository map

| Folder | What it is |
|---|---|
| [`firmware/esp32_stream`](firmware/esp32_stream) | MicroPython: MPU6050 at 200 Hz → Bluetooth LE |
| [`firmware/onboard_detector_micropython`](firmware/onboard_detector_micropython) | Fallback: a 16-tree model on the board itself |
| [`download/`](download) | The app, ready to install (APK) |
| [`android/`](android) | **Moto Fall Alert** app (Kotlin, no libraries) |
| [`model_package/`](model_package) | Trained model, numpy runner, C header, examples |
| [`Source/`](Source) | Simulator: C++ physics core + Unreal viewer |
| [`tools/`](tools) | Training, comparison, replay, Model Tester, media scripts |
| [`docs/`](docs) | Guides and the interactive explainer |
| [`media/`](media) | Pictures, GIFs, videos (`python tools/make_media.py`) |

## Docs

- 📖 [How it works, in simple words](docs/HOW_IT_WORKS.md)
- 🔧 [Board and phone setup](docs/PHONE_SETUP.md)
- 🧠 [Using the model](model_package/README.md)
- 🌏 [The simulator](docs/SIMULATOR.md)
- 🏥 [Hospitals in the app](docs/HOSPITALS.md)

## Credits

Textures, sky and tree models in the Unreal viewer are from [Poly Haven](https://polyhaven.com) (CC0) and are
downloaded by `tools/fetch_assets.py`, not stored here.

Hospital positions (`android/app/src/main/assets/hospitals.csv`): © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)
(ODbL) and the Cambodian Ministry of Health via
[Open Development Cambodia](https://data.opendevelopmentcambodia.net/dataset/health-facility-of-cambodia-2010) (CC BY).
Made by `tools/make_hospitals.py`. Province borders on the map: [geoBoundaries](https://www.geoboundaries.org/), from OpenStreetMap (ODbL).
