# Board and phone setup

Back to the [main README](../README.md).

| Home: protected | Fall detected | Emergency contact | Alarm and sensor | Phone settings |
|---|---|---|---|---|
| ![](../media/app_protected.jpg) | ![](../media/app_fall_detected.jpg) | ![](../media/app_settings_contact.jpg) | ![](../media/app_settings_alarm.jpg) | ![](../media/app_settings_phone.jpg) |

## What you need

- Seeed **XIAO ESP32-C6** with MicroPython 1.2x
- **MPU6050** sensor board
- An **Android 8+** phone (tested on a POCO F6 Pro, Android 16 / HyperOS 3)
- A **Telegram** bot and a chat or group to send alerts to

For a unit without a cable, like the one below, also: a small rechargeable battery, a **4056** USB-C charger module, an
on/off switch and a case.

<img src="../media/device_parts.jpg" width="80%" alt="The open sensor unit with its parts labelled">

> Charge the battery through the charger module, not the XIAO. Switch the unit **off** before plugging a USB cable into
> the XIAO, so the computer and the battery don't both power it.

## 1. Wire the board

| MPU6050 | XIAO ESP32-C6 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | D4 |
| SCL | D5 |

Optional: a status LED on GPIO15.

## 2. Install the firmware

1. Open **Thonny** with the board plugged in (interpreter: MicroPython (ESP32), the board's COM port).
2. Open `firmware/esp32_stream/main.py`, then **File → Save as → MicroPython device → `main.py`**.
3. Unplug the board and plug it back in.
4. Keep it still for 3 seconds after power-on (it measures the gyro offset; it retries if it is moved).

The board reads the MPU6050 at **200 Hz** (±16 g, ±2000 °/s) and streams the raw readings over Bluetooth
Low Energy as **XIAO-MPU6050**. If it crashes it writes the error to `error.txt` on the board.

## 3. Install the app

1. On the phone, download [`MotoFallAlert.apk`](https://github.com/Chandaro/Jomnit/raw/main/download/MotoFallAlert.apk)
   (or build it with `android/build_apk.cmd`).
2. Open it and allow "install unknown apps" when asked.
3. Open **Moto Fall Alert**. The home screen lists what is left to set up under **Finish setup**.

## 4. Emergency contact (Telegram)

1. In Telegram, open **@BotFather**, send `/newbot` and copy the **bot token**.
2. Make a group with your family, add the bot, and write one message in the group.
3. Open `https://api.telegram.org/bot<TOKEN>/getUpdates` in a browser and find `"chat":{"id":-...}`.
4. In the app: **Settings → Emergency contact**. Enter your name, the bot token and the chat or group ID.
5. Tap **Send a test message**. The group should receive it.

> Never commit your bot token to Git. The app keeps it only on the phone.

## 5. Sensor position (once, on the bike)

1. Fix the sensor firmly to the bike.
2. **Settings → Sensor position**: choose which way the arrow on the sensor points (Forward / Back / Left / Right).
3. Stand the bike upright and still, then tap **Save this as upright**. Any mounting angle works after this.

## 6. Phone settings

On the home screen, or in **Settings → Phone settings**:

- **Keep running in the background**: allow it, so protection works with the screen off.
- **Alarm on the lock screen**: allow it, so the alarm shows when the phone is locked.
- **Autostart** (Xiaomi, POCO, Redmi): allow it.
- Keep **Location** on, so the message contains your position.
- Do **not** pair the board in Android's Bluetooth settings. The app finds it by itself.

## Every ride

1. Power the board, keep it still for a few seconds.
2. Tap **Start ride**. The status goes **Connecting to the sensor → Stand the bike up → You're protected**.
   Falls only count once the bike has been upright for half a second, so a board lying on a desk never sets off an alarm.
3. Lock the phone and ride. Tap **End ride** when you stop.

## What happens after a fall

| Time | What you see / hear | How to cancel |
|---|---|---|
| 0 s | **Fall detected**, phone vibrates | Stand the bike up (2 s), or tap **I'm OK** |
| after the quiet time (15 s default) | **Are you OK?** Loud siren, vibration, flashlight | Tap **I'm OK** |
| after the answer time (30 s default) | **Getting help**: Telegram message + map location | – |
| no internet | **Message not sent**, keeps retrying for about 5 minutes | – |

Both times are in **Settings → Alarm**. **Try the alarm** plays the siren without sending anything.

## Nearest hospitals in the message

The Telegram message also has the 119 ambulance number and the three nearest hospitals, each with its distance and a
route link. The list of 92 general hospitals in Cambodia is inside the app, so finding them needs no internet.

- It's for the people who get the message. The app does **not** contact hospitals or ambulances itself.
- Distances are straight lines. The nearest hospital is not always the best one for a serious injury: ask 119.
- Part of the list is from 2010, so a hospital may have moved. Only five have a phone number, because only numbers on
  official government lists are used.
- More than 100 km from all of them (another country), the message says to call the local ambulance instead.

## Ride recordings

With **Save ride recordings** on (Settings → Advanced), each ride is saved as a CSV (200 rows a second, bike axes,
same columns as the simulator) in `Android/data/com.motofall.app/files/rides`. Copy them to the PC to check and
retrain the model with your bike's real vibration:

```
python tools/mpu6050_model.py <ride>.csv       # how much of a recording is usable
python tools/train.py data/kh1 data/v6 --pool data/kh_pool --vibration parked.csv ride.csv
python tools/replay_phone.py <ride>.csv        # run a recording through the app's exact alarm rules
```

What to record, with the sensor fixed to the bike and its position saved in the app:

1. Engine running, bike parked upright **outdoors**: 2 minutes, at idle and then gently revving.
2. A normal ride of about 10 minutes, including some bumps and rough road.

Training keeps only the fast shaking (above 10 Hz) from moments when the bike is upright and the engine is running.
It can't tell an engine from a hand shaking the sensor, so don't use recordings made on a desk.

## Limits

- Trained and tested on **simulated** rides. Test it yourself, for example a slow tip-over of the parked bike onto a mat.
- A bike dropped while parked also lies on its side and can raise the alarm (tap I'm OK).
- Telegram needs mobile data. Without it the alert waits and retries.
- **This is a student/test project, not a certified safety device.**
