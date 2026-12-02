# Moto Fall Alert

**Motorbike crash detection with an ESP32-C6, an MPU6050 and an Android phone, trained in a physics simulator.**

A small sensor on the bike streams motion data to the phone over Bluetooth. The phone runs a random-forest
model every 0.1 s. When the bike falls and stays down, it waits quietly, then sounds a siren, and if nobody
taps **I'm OK** it sends your **location to a Telegram group**.

![crash replay](media/replay_crash.gif)

*A simulated low-side crash at a rail crossing, run through the real model. The 30 dots are the trees of the forest voting.*

![pipeline](media/pipeline.png)

## Results (simulated test rides the model never saw)

| | |
|---|---|
| Crashes caught | **348 / 348** |
| False alarms on normal rides | **0 / 848** |
| Decision every | 0.1 s, from the last 1 s of data |
| Model | random forest, 30 trees, depth 10, 32 input numbers, 166 KB |
| Median time from crash to trigger | 1.6 s, then the 1 s "lying down" check |

> Tested on simulated rides and on the real board on a desk. **Not yet validated on real crashes.
> This is a student/test project, not a certified safety device.**

## What's in this repo

| Folder | What it is |
|---|---|
| [`firmware/esp32_stream`](firmware/esp32_stream) | MicroPython for the XIAO ESP32-C6: MPU6050 at 200 Hz → Bluetooth LE |
| [`firmware/onboard_detector_micropython`](firmware/onboard_detector_micropython) | Fallback: a smaller model running on the board itself |
| [`android/`](android) | The **Moto Fall Alert** app (Kotlin, no libraries): model, alarm, Telegram |
| [`model_package/`](model_package) | The trained model + a numpy-only runner + C header + examples |
| [`Source/`](Source) | The physics simulator (C++ core) and its Unreal Engine 5.7 viewer |
| [`tools/`](tools) | Training, model comparison, replay tools, the browser **Model Tester** |
| [`docs/`](docs) | Guides and the interactive explainer page |
| [`media/`](media) | Pictures, GIFs and videos used in the docs |

## Read more

- **[How it works, in simple words](docs/HOW_IT_WORKS.md)**: from the simulator to the alarm, with figures.
- **[Board and phone setup](docs/PHONE_SETUP.md)**: wiring, firmware, app, Telegram, every ride.
- **[Using the model](model_package/README.md)**: input format, Python and C usage, file format.
- **[The simulator](docs/SIMULATOR.md)**: physics, Cambodian roads, scenarios, data generation.
- **Interactive explainer**: [`docs/fall_detector_story.html`](docs/fall_detector_story.html) (download and open in a browser).

## Quick start

**Try the model (no hardware):**

```
pip install numpy
cd model_package
python fallmodel.py example_crash.csv      # FALL CONFIRMED at 34.8 s
python fallmodel.py example_normal.csv     # no fall
python fallmodel.py --angles 60 0          # bike lying at 60° roll
```

Or open `tools/model_lab.html` in a browser.

**On the bike:** flash `firmware/esp32_stream/main.py`, install the APK, and follow [PHONE_SETUP.md](docs/PHONE_SETUP.md).

**Build the app:** `android/build_apk.cmd` (Android SDK + JDK 17), output `MotoFallAlert-debug.apk`.

## Pictures

| Pothole vs crash | Model choice |
|---|---|
| ![signals](media/signals_pothole_vs_crash.png) | ![compare](media/model_comparison.png) |

| Simulator: Cambodian road | Simulator: five bike types |
|---|---|
| ![road](media/sim_cambodia_road.jpg) | ![showroom](media/sim_showroom.jpg) |

| Normal ride with a pothole: no alarm | Model Tester (browser) |
|---|---|
| ![pothole](media/replay_pothole.gif) | ![tester](media/model_tester.jpg) |

## Rebuild the media

```
python tools/make_media.py        # needs matplotlib, Pillow, ffmpeg
```

## Credits

Textures, sky and tree models in the simulator are from [Poly Haven](https://polyhaven.com) (CC0). They are
not in this repo; `tools/fetch_assets.py` downloads them.
