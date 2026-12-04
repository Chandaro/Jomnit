# The simulator (MotoFallSim)

Back to the [main README](../README.md).

A motorcycle simulator that generates realistic **MPU6050** data (accelerometer and gyroscope at
200 Hz) to train a fall detector for an **ESP32-C6** on a motorcycle, plus an Unreal Engine 5.7
world to watch it ride and crash.

```
Core physics (C++, 1 kHz)  ->  ride logs (ideal IMU)  ->  MPU6050 model  ->  Random Forest  ->  models/fall_model.h
        |
        +-> Unreal Engine 5.7: the same simulation shown live (watch.ps1)
```

Checked against known physics, with the sources: [PHYSICS_AND_SOURCES.md](PHYSICS_AND_SOURCES.md).

## What is simulated (Source/MotoFallSim/Core)

**Motorcycle** (`Moto.cpp`): a rigid frame + rider with real geometry (1.40 m wheelbase, 24 deg caster,
0.10 m trail, 278 kg). It has:
- front and rear suspension with separate wheel masses, top-out and bottoming
- motorcycle tyres: a round profile (the contact point moves with lean), slip plus camber thrust,
  relaxation length, and a friction-ellipse grip limit that depends on load
- wheel spin, brakes that lock (ABS optional), engine power limit, aero drag
- gyroscopic torque from the wheels
- crash contact points (pegs, bar ends, engine cases, mirrors, tail) with sliding friction ~0.45
  (SAE sliding-motorcycle tests)

Falls are **not scripted**: they happen when the physics says so.

**Rider** (`Sim.cpp`): follows lanes through junctions and balances by steering, with countersteer
from the roll dynamics. They choose speed from the speed limit and a personal cornering and braking
style, plan braking for corners and stop signs, put their feet down when stopped, and follow or
yield to traffic. Sudden hazards are only reacted to after a human reaction time of 0.7–3 s.

**World** (`World.cpp`):
- a city grid with avenues, curbs, sidewalks, painted lines, zebra crossings, manholes, potholes,
  speed bumps, stop signs, parked cars, street lights and buildings
- a hilly rural loop with bends of 45–400 m radius, gravel shoulders, trees and guardrails
- road roughness from **ISO 8608** (classes A–E; E only on Cambodian side streets and neglected laterite roads, where riders slow down)
- grip per surface, dry or wet: asphalt, wet paint, manholes, gravel, oil, sand, grass
- traffic that sees the motorcycle

**Scenarios**: normal riding (including potholes and hard ABS stops), too fast into a curve, a
gravel/oil/sand/wet-paint patch in a curve, a front-brake grab in a curve, rear lock then release
(highside), a car pulling out, a car ahead braking with a distracted rider, a foot slipping at a
stop. Many of these end as **near-falls** that the rider saves; those are labelled "no fall".

**Labels**: a crash is confirmed when a part other than the tyres touches the ground or the bike
hits an obstacle at more than 1.5 m/s (a gentle nudge in slow traffic is not a crash). The fall label starts at the loss of control (up to 2 s before). Crash types are
detected automatically: lowside, highside, obstacle, tipover.

**Off-road and extra situations**:
- **Dirt tracks** (ISO class C–D) branch off the country loop. Riders use the middle, with gentle braking (mostly rear) and lower speeds, and feel wheelspin.
- **Surfaces:** rocks, mud patches (grip 0.3, 0.22 wet) and dirt (0.62, 0.40 wet).
- **Off-road scenarios:** mud in a bend, rock hit, too fast on dirt.
- **Road hazards:** a pedestrian stepping out, a deer running across, a parked-car door opening.

**More situations:**
- rear-ended while stopped at a junction
- slow full-lock U-turn tip-over (a foot dab can save small leans)
- road-edge drop-off and re-entry (country roads have a 5 cm asphalt edge drop)
- black ice and wet leaves
- side-wind gusts
- rear wheel seize at speed

**Physics details:**
- Tyres envelope the road as a ring, sampled at 5 points along the contact, so small holes are bridged and edges are met gradually.
- Road heights follow the terrain at each point, so crossing roads join without steps.
- Country junctions have 12 m asphalt aprons.
- Riders limit braking by lean angle, look further ahead at speed, and change lean smoothly.

**Sim-to-real techniques (as used for robots and self-driving):**
- **Domain randomization:** every ride gets a different bike (scooter, 125 cc commuter, sport, cruiser or adventure, each with its own geometry, mass, wheels, suspension and power). On top of that, tyre and suspension parameters, rider weight (50–110 kg), ABS, and the IMU mount (seat, tank, tail, headstock or engine) all vary.
- **What you see is what is simulated:** in Unreal every ride builds its bike from the ride's own parameters: the type's bodywork (step-through scooter, 125 cc single, sport with fairing, V-twin cruiser with wire wheels, adventure with panniers), wheelbase, steering angle, tyre sizes, rider size and riding position, and the green MPU6050 box at the ride's mount point.
- **Robust control:** the same rider model rides all five bike types (88–97% of normal rides clean).
- **Tyre grip falls off past the peak** (Pacejka-like), so sliding tyres can step out and bite back (highsides). There is also a throttle-highside scenario.
- **Data engine (hard-example mining):** `python tools\train.py data\v5 --pool data\pool` trains a model, scores a separate pool of rides, adds the 15% hardest with extra sensor variations, and retrains. This cut first-stage false triggers by 62%.

## On the bike: board + Android app

See [PHONE_SETUP.md](PHONE_SETUP.md).
- **The board** (`firmware/esp32_stream/main.py`, MicroPython) streams the raw MPU6050 readings (200 Hz, ±16 g, ±2000 °/s) over Bluetooth.
- **The Android app** (`android/`, Kotlin, built by `android/build_apk.cmd` into `MotoFallAlert-debug.apk`) does the rest:
  - runs the full model and the lying-down check
  - sounds a siren with an I'M OK countdown
  - then sends a Telegram message with the location
  - records rides as CSV for real-data training
- **On-board fallback:** `firmware/onboard_detector_micropython` runs a small 16-tree model on the board itself.
- **Checks:** `tools/check_mpy_detector.py` checks the board code against Python, and the app's unit test checks the phone code against Python.

## Cambodia (default world)

`--cambodia` (console) / `-cambodia` (Unreal, on by default in `watch.ps1`) builds roads, traffic and riders
modelled on Cambodia. Motorcycle riders are about 70–80% of Cambodian road deaths. The main crash causes recorded in 2025 are
speeding (49%), not giving way (21%) and not keeping to the correct side (11%). About 82% of rural roads are unpaved
([sources](PHYSICS_AND_SOURCES.md)).

**Roads:**
- **Phnom Penh–style streets:** few stop signs, worn surfaces, high kerbs, rows of parked motorbikes and street-food carts, 40–50 km/h.
- **National roads:**
  - asphalt/DBST on a 1–1.8 m embankment above the rice paddies
  - a 2 m laterite shoulder that motorbikes use
  - a crumbling asphalt edge, a faded centre line, 80 km/h, long straights
- **Red laterite roads:**
  - crowned, with washboard ripples and wheel ruts, and many potholes
  - in the rainy season the potholes fill with water, so their depth is hidden
- **Villages:** single-track concrete slabs that settle into steps at the joints, a 12 cm drop at the edge, speed bumps, houses.
- **Wooden plank bridges:** gaps between planks, sometimes a missing plank, and the canal beside the deck.
- **Metre-gauge railway crossings** at angles, with steel rails (very slippery when wet) and 5 cm flangeway grooves.
- **Red laterite washed onto the asphalt** where dirt roads join.
- **Floods:** standing water that drags on the tyres; tyres start to aquaplane above about 12 m/s.
- **Weather:** 40% of rides are wet (rainy season), and paddies hold water when it rains.

**Traffic:** mostly motorbikes, then cars and SUVs, tuk-tuks (remorks) and trucks. Motorbikes keep to the
right edge, and 8% ride against the traffic along the edge. Motorbikes and tuk-tuks also use the laterite roads.

**Bikes and loads:**
- Bikes are mostly 110–125 cc underbones and scooters.
- 55% carry 1–3 passengers (children often in front or between), and some carry up to 150 kg of cargo high on the rack.
- Legs can only hold so much, so overloaded bikes tip over more easily.

**Cambodia scenarios:**
- wrong-way motorbike head-on
- oncoming car overtaking in my lane, with the rider swerving onto the shoulder
- a vehicle turning across
- washboard laterite while braking into a bend
- a hidden pothole in a flood
- a shallow-angle rail crossing
- a wet plank bridge
- a cow wandering in, or a dog darting out
- red laterite spilled in a turn
- an overloaded bike in a slow U-turn

The other road user sometimes reacts too: the overtaker squeezes back in, and the wrong-way rider moves aside.

```powershell
.\generate.ps1 -Rides 4000 -Seed 93 -Cambodia -Out data\kh1
python tools\train.py data\kh1 data\v6 --pool data\kh_pool     # Cambodian + generic rides, hard examples from Cambodia
.\watch.ps1                                                     # Cambodia (add -Generic for the original world)
python -I tools\scen_table.py data\kh1                          # outcome per scenario
```

## Cheap debugging tools

- `tools\simtest.exe ground <seed> <x> <y>` — road height grid around a point (finds steps)
- `tools\simtest.exe gen <dir> <rides> <seed> <crashprob> <threads> <cityShare>` — `cityShare 0` starts rides on country roads

These keep output short:
- `tools\replay.py <seed> <ride>` — compact replay of the last seconds of a ride
- `tools\shoot.ps1 -Launch -Rural` — launches the game, waits until it renders, then prints a one-line image analysis per frame and saves a small preview
- `tools\ue_py.ps1 <script>` — runs an Unreal Python script and prints only its own lines

## Use it

```powershell
.\generate.ps1 -Rides 2000 -Seed 21                 # ~20 h of riding in ~1 min -> data\seed21
python tools\train.py data\seed21                   # -> models\fall_model.h, models\report.txt
.\watch.ps1                                         # watch it in Unreal (Esc to quit)
.\watch.ps1 -CrashProb 0 -Record                    # normal riding only, saves each ride's CSV
.\watch.ps1 -Showroom                              # one parked bike of each type, side view
.\watch.ps1 -SideCam                               # follow camera from the side instead of behind
```

Tools:
- `tools\physics_check.cmd` — compares the simulator with textbook physics
- `tools\simtest.exe hold 3` — roll-control test
- `tools\simtest.exe steer 12 2` — countersteer test
- `tools\simtest.exe probe <seed> <ride>` — replay one ride with full state
- `tools\build_simtest.cmd` — rebuilds the console core
- After changing C++ for Unreal, close Unreal and run Build.bat (see below)
- `tools\make_materials.py` — recreates the materials

Ride CSV columns: `t_s, ax_g, ay_g, az_g, gx_dps, gy_dps, gz_dps, fall, speed_mps, tilt_deg,
lean_deg, abnormal`. Sensor axes: **x forward, y left, z up**, mounted under the seat. Upright at
rest reads (0, 0, +1 g).

## Using the model on the ESP32-C6

`models/fall_model.h` is plain C with no libraries. Keep the last 200 samples (1 s at 200 Hz) and
every 0.1 s:

```c
static fall_state_t st;
if (fall_update(&st, win)) start_sos_countdown();   // with an "I'm OK" cancel button
```

`fall_update` is a two-step check:
1. The model triggers (3 positive decisions in a row).
2. The alarm is confirmed only if the bike then lies on its side (more than 55 deg) for 1 s.

The second step removes the near-fall false alarms. `tools/check_c_model.c` checks that the C code
gives the same scores as Python.

## Graphics assets

Real scanned textures, the sky and models are from [Poly Haven](https://polyhaven.com) (CC0, no credit
required): `asphalt_02`, `leafy_grass`, `concrete_pavement`, `beige_wall_001`, `brick_wall_003`,
the `kloofendal_48d_partly_cloudy_puresky` HDRI, the `island_tree_01` tree and `concrete_road_barrier`.

```powershell
python -I tools\fetch_assets.py          # download (~135 MB) into assets_src\
# then in the editor (the import needs the full editor, not the command-line mode):
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" MotoFallSim.uproject -ExecutePythonScript="tools/import_assets.py"
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" MotoFallSim.uproject -ExecutePythonScript="tools/fix_tree.py"
```

Roads, terrain, curbs and buildings are generated with UVs in metres, so textures keep their
real-world size. The motorcycle and cars are built in code (`MotoBike.cpp`, `WorldView.cpp`).

## Limits

- Everything is tested on simulated data. Before relying on it, record about 10 minutes of real
  riding with your own ESP32-C6 + MPU6050 (`python tools\train.py data\seed21 --vibration real.csv`,
  see [what to record](PHONE_SETUP.md#ride-recordings)). 60% of the simulated rides then get real vibration,
  quiet pieces at low speed and strong ones at high speed. `tools\check_vibration.py` checks that code.
  The shipped model was trained before class E roads were added, so regenerating `data\kh1` gives different rides.
  Tyre forces were also corrected after training ([what changed](PHYSICS_AND_SOURCES.md#2-what-the-check-found)).
  Then test real slow tip-overs onto mats.
- A real dataset exists for checking it: IFSTTAR "Dataset on powered two wheelers fall and critical
  events detection" (Boubezoul et al., Data in Brief 2019, doi:10.1016/j.dib.2019.103828), with
  stuntman falls recorded at 1 kHz.
- Bikes and riders are built from simple shapes, not detailed models.

Rebuild Unreal C++ (Unreal closed):
`"C:\Program Files\Epic Games\UE_5.7\Engine\Build\BatchFiles\Build.bat" MotoFallSimEditor Win64 Development -Project="D:\MotoFallSim\MotoFallSim.uproject"`
