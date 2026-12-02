# Motorbike fall detector for XIAO ESP32-C6 + MPU6050 (MicroPython).
#
# Same wiring, Bluetooth name and roll/pitch messages as the tilt monitor, so the laptop page still
# works. New:
#   * the sensor is set like the simulated one the model was trained on: +-16 g, +-2000 deg/s,
#     44 Hz filter, and exactly 200 readings a second (the sensor times them into its own FIFO buffer)
#   * falldetect.py + fall_model.bin decide on the board: trigger, then "lying on its side for 1 s"
#   * a second Bluetooth value (ALERT_UUID) sends "FALL,<score>,<tilt>" when a fall is confirmed,
#     "UPRIGHT" when the bike is picked up again, and "READY" at start
#
# Mount the sensor with its X axis pointing forward and Z up (as for the tilt monitor). If it sits
# differently, change BIKE_AXES below.

from machine import I2C, Pin
from micropython import const
import bluetooth, machine, struct, time, math, gc

from falldetect import Detector

# ---------- Settings ----------
DEVICE_NAME = "XIAO-MPU6050"
SERVICE_UUID = bluetooth.UUID("8f1a0001-5b6e-4c2a-9d3f-7e2b1c4a6d10")
DATA_UUID = bluetooth.UUID("8f1a0002-5b6e-4c2a-9d3f-7e2b1c4a6d10")    # "roll,pitch" about 30 times a second
ALERT_UUID = bluetooth.UUID("8f1a0003-5b6e-4c2a-9d3f-7e2b1c4a6d10")   # "READY" / "FALL,score,tilt" / "UPRIGHT"
# Which sensor axis points forward, left and up on the bike: "+x", "-x", "+y", "-y", "+z", "-z"
BIKE_AXES = ("+x", "+y", "+z")
MAX_CONNECTIONS = 3
ADVERTISE_EVERY_MS = 30000
MAX_SEND_FAILURES = 300
FALL_REPEAT_MS = 5000       # repeat the FALL message while the bike stays down
UPRIGHT_DEG = 30            # the bike counts as picked up below this tilt...
UPRIGHT_MS = 3000           # ...for this long

_IRQ_CENTRAL_CONNECT = const(1)
_IRQ_CENTRAL_DISCONNECT = const(2)

# ---------- Bluetooth (as in the tilt monitor) ----------
name = DEVICE_NAME.encode()
adv_data = bytes([2, 1, 6, len(name) + 1, 9]) + name
connections = set()
need_advertise = True
send_failures = 0
last_advertise = 0
ble = None
data_handle = None
alert_handle = None


def on_ble_event(event, data):
    global need_advertise
    if event == _IRQ_CENTRAL_CONNECT:
        connections.add(data[0])
        need_advertise = True
    elif event == _IRQ_CENTRAL_DISCONNECT:
        connections.discard(data[0])
        need_advertise = True


def start_bluetooth():
    global ble, data_handle, alert_handle, need_advertise, send_failures
    Pin(3, Pin.OUT, value=0)    # XIAO ESP32-C6: antenna switch on
    Pin(14, Pin.OUT, value=0)   # built-in antenna
    ble = bluetooth.BLE()
    ble.active(False)
    connections.clear()
    time.sleep_ms(100)
    ble.active(True)
    ble.config(gap_name=DEVICE_NAME)
    ble.config(addr_mode=1)
    service = (SERVICE_UUID, ((DATA_UUID, bluetooth.FLAG_READ | bluetooth.FLAG_NOTIFY),
                              (ALERT_UUID, bluetooth.FLAG_READ | bluetooth.FLAG_NOTIFY)))
    ((data_handle, alert_handle),) = ble.gatts_register_services((service,))
    ble.irq(on_ble_event)
    need_advertise = True
    send_failures = 0


def keep_advertising():
    global need_advertise, last_advertise
    now = time.ticks_ms()
    if not need_advertise and time.ticks_diff(now, last_advertise) < ADVERTISE_EVERY_MS:
        return
    last_advertise = now
    if len(connections) >= MAX_CONNECTIONS:
        need_advertise = False
        return
    try:
        ble.gap_advertise(100_000, adv_data)
        need_advertise = False
    except OSError:
        pass


def send(handle, message):
    global send_failures
    try:
        ble.gatts_write(handle, message, True)
        send_failures = 0
    except OSError:
        send_failures += 1
        if send_failures >= MAX_SEND_FAILURES:
            start_bluetooth()


# ---------- MPU6050: +-16 g, +-2000 deg/s, 44 Hz filter, 200 Hz into its FIFO ----------
i2c = I2C(0, sda=Pin(22), scl=Pin(23), freq=400000)   # XIAO D4 = SDA, D5 = SCL
MPU = 0x68
ACC_LSB = 2048.0    # LSB per g at +-16 g
GYR_LSB = 16.4      # LSB per deg/s at +-2000 deg/s
SAMPLE = 12         # bytes per sample in the FIFO: ax ay az gx gy gz
FIFO_MAX = 1024


def reg(addr, value):
    i2c.writeto_mem(MPU, addr, bytes([value]))


def setup_sensor():
    # On power-up the sensor can need a moment, so keep trying until it answers
    while True:
        try:
            reg(0x6B, 0x80)        # reset
            time.sleep_ms(100)
            reg(0x6B, 0x01)        # wake, clock from the gyro PLL (more stable)
            time.sleep_ms(50)
            reg(0x1A, 0x03)        # DLPF ~44 Hz -> internal rate 1 kHz
            reg(0x19, 4)           # sample rate = 1 kHz / (1 + 4) = 200 Hz
            reg(0x1B, 0x18)        # gyro +-2000 deg/s
            reg(0x1C, 0x18)        # accel +-16 g
            reset_fifo()
            return
        except OSError:
            time.sleep_ms(500)


def reset_fifo():
    reg(0x23, 0x00)                # FIFO off
    reg(0x6A, 0x04)                # FIFO reset
    reg(0x6A, 0x40)                # FIFO on
    reg(0x23, 0x78)                # accel + gyro into the FIFO


def fifo_bytes():
    hi, lo = i2c.readfrom_mem(MPU, 0x72, 2)
    return (hi << 8) | lo


def read_fifo(n):
    return i2c.readfrom_mem(MPU, 0x74, n * SAMPLE)


# ---------- Sensor axes -> bike axes ----------
_AX = {"x": 0, "y": 1, "z": 2}
MAP_I = tuple(_AX[a[1]] for a in BIKE_AXES)
MAP_S = tuple(-1.0 if a[0] == "-" else 1.0 for a in BIKE_AXES)


def main():
    time.sleep_ms(2000)   # a short window to stop the code over USB, and for power to settle
    start_bluetooth()
    keep_advertising()
    setup_sensor()
    det = Detector("fall_model.bin")
    gc.collect()

    # Gyro bias while the bike stands still (about 1 s)
    bias = [0.0, 0.0, 0.0]
    got = 0
    reset_fifo()
    while got < 200:
        n = fifo_bytes() // SAMPLE
        if n:
            buf = read_fifo(min(n, 20))
            for k in range(len(buf) // SAMPLE):
                v = struct.unpack_from(">hhhhhh", buf, k * SAMPLE)
                bias[0] += v[3]; bias[1] += v[4]; bias[2] += v[5]
                got += 1
        keep_advertising()
        time.sleep_ms(10)
    bx, by, bz = bias[0] / got, bias[1] / got, bias[2] / got

    send(alert_handle, "READY")
    i0, i1, i2 = MAP_I
    s0, s1, s2 = MAP_S
    roll = pitch = None
    dt = 0.005
    tick = 0
    fallen = False
    last_fall_msg = 0
    upright_since = None
    reset_fifo()

    while True:
        count = fifo_bytes()
        if count >= FIFO_MAX - SAMPLE:
            # Overflow (the loop was too slow): start again from a clean FIFO
            reset_fifo()
            continue
        n = count // SAMPLE
        while n:
            take = n if n < 20 else 20
            buf = read_fifo(take)
            n -= take
            for k in range(take):
                rax, ray, raz, rgx, rgy, rgz = struct.unpack_from(">hhhhhh", buf, k * SAMPLE)
                ax = rax / ACC_LSB; ay = ray / ACC_LSB; az = raz / ACC_LSB
                gx = (rgx - bx) / GYR_LSB; gy = (rgy - by) / GYR_LSB; gz = (rgz - bz) / GYR_LSB

                # roll / pitch for the laptop page, in sensor axes exactly as before
                ar = math.degrees(math.atan2(ay, az))
                ap = math.degrees(math.atan2(-ax, math.sqrt(ay * ay + az * az)))
                if roll is None or abs(ar - roll) > 180:
                    roll = ar
                else:
                    roll = 0.98 * (roll + gx * dt) + 0.02 * ar
                if pitch is None or abs(ap - pitch) > 180:
                    pitch = ap
                else:
                    pitch = 0.98 * (pitch + gy * dt) + 0.02 * ap
                tick += 1
                if tick >= 7:          # about 29 messages a second
                    tick = 0
                    send(data_handle, "%.1f,%.1f" % (roll, pitch))

                # fall detector in bike axes
                a = (ax, ay, az)
                w = (gx, gy, gz)
                if det.add(s0 * a[i0], s1 * a[i1], s2 * a[i2], s0 * w[i0], s1 * w[i1], s2 * w[i2]):
                    fallen = True
                    upright_since = None
                    last_fall_msg = time.ticks_ms()
                    send(alert_handle, "FALL,%.2f,%.0f" % (det.score, det.tilt))

        # while down: repeat the alert; once picked up for 3 s: UPRIGHT
        if fallen:
            now = time.ticks_ms()
            if det.tilt < UPRIGHT_DEG:
                if upright_since is None:
                    upright_since = now
                elif time.ticks_diff(now, upright_since) > UPRIGHT_MS:
                    fallen = False
                    send(alert_handle, "UPRIGHT")
            else:
                upright_since = None
                if time.ticks_diff(now, last_fall_msg) > FALL_REPEAT_MS:
                    last_fall_msg = now
                    send(alert_handle, "FALL,%.2f,%.0f" % (det.score, det.tilt))

        keep_advertising()
        time.sleep_ms(15)   # the FIFO holds about 0.4 s, so this is safe


# No print() anywhere: with no program reading the USB port, printing can freeze the board.
# Any unexpected error restarts the board. Stop in Thonny still works.
try:
    main()
except Exception:
    time.sleep(3)
    machine.reset()
