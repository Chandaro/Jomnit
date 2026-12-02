MOTORBIKE FALL DETECTOR - MICROPYTHON FIRMWARE (XIAO ESP32-C6 + MPU6050)
=========================================================================

This replaces esp32_code\main.py from the Motorbike Tilt Monitor. Same wiring, same Bluetooth
name, same roll/pitch messages, so the laptop page keeps working. What is new:

- The sensor is set up the way the simulated sensor was during training:
  +-16 g, +-2000 deg/s, 44 Hz filter, exactly 200 readings a second. The old code left the
  sensor at +-2 g / +-250 deg/s, which clips during a crash.
- The board itself decides whether the bike has fallen, with the trained model (a small
  random forest, fall_model.bin) and then a check that the bike is lying on its side for 1 s.
- A second Bluetooth value sends the result: READY at start, FALL,<score>,<tilt> when a fall is
  confirmed (repeated every 5 s while the bike is down), UPRIGHT when it is picked up again.


FILES
-----
main.py          The program (starts by itself)
falldetect.py    The fall detector
fall_model.bin   The trained model (made by tools\train.py --mpy)
laptop\          The tilt monitor server with the board's fall alert added


WIRING (unchanged)
------------------
    XIAO ESP32-C6      MPU6050
    3V3           ->   VCC
    GND           ->   GND
    D4            ->   SDA
    D5            ->   SCL

Mount the sensor with its X arrow pointing to the front of the bike and the chip facing up.
If it has to sit another way, change BIKE_AXES at the top of main.py, for example
("-y", "+x", "+z") if the X arrow points to the right. Keep it a real rotation: the three
entries must describe the sensor as it actually sits.


PUT IT ON THE BOARD
-------------------
1. Close the laptop server. Plug the board in and open Thonny
   (Tools > Options > Interpreter: MicroPython (ESP32), the board's COM port).
2. If Thonny says "Device is busy", hold BOOT while plugging in and reinstall MicroPython
   (as in the tilt monitor README, Part 2 step 3).
3. View > Files. In the top half (this computer) go to this folder.
4. Right-click falldetect.py > Upload to /. Do the same for fall_model.bin, then main.py
   (main.py last, because it starts running as soon as the board restarts).
5. Close Thonny completely, unplug the board and plug it back in.
6. Keep the bike (or sensor) still for about 3 seconds after power-on: it measures the gyro
   offset then.


THE LAPTOP PAGE
---------------
Use laptop\start_server.bat (or copy laptop\motorbike_server.py over the old one).
The page shows "fall detector on the board is on" once connected, and opens the red alert
box when the board confirms a fall. The old tilt alarm still works as a backup.


WHAT IT CAN AND CANNOT DO
-------------------------
- It was trained and tested only on simulated rides (Cambodian roads and the generic world).
  Before trusting it, record real riding and test real falls (for example a slow tip-over
  onto mats).
- A bike dropped while parked also lies on its side and may be reported.
- The alert goes to the laptop only. Nobody else is told.
- This is a test project. Do not rely on it as a real safety system.
