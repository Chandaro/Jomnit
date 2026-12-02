# XIAO ESP32-C6 + MPU6050: stream the raw sensor to the phone over Bluetooth (MicroPython).
#
# The phone app runs the fall detector, so the board only measures and sends:
#   * RAW_UUID: 200 readings a second, 10 per message (20 messages a second), exactly timed by the
#     sensor's own FIFO. Sensor set like the training data: +-16 g, +-2000 deg/s, 44 Hz filter.
#     Message (little-endian): u16 sequence, u8 count, u8 flags (bit 0 = readings were lost before
#     this message), then count x 6 int16: ax ay az gx gy gz in sensor axes.
#     Scale: accel / 2048 = g, gyro / 16.4 = deg/s. The gyro offset is already removed.
#   * DATA_UUID: "roll,pitch" about 30 times a second, as before, so the laptop page still works.
#   * INFO_UUID (read): "acc_lsb=2048,gyr_lsb=16.4,rate=200,axes=+x+y+z,fw=stream-1"
#
# Wiring as before: 3V3-VCC, GND-GND, D4-SDA, D5-SCL. Keep the sensor still for 3 s after power-on.

# Orange LED on the board (XIAO user LED):
#   blinks slowly = waiting for the phone      on = phone connected
#   blinks fast   = the sensor does not answer (check the 4 wires)
# If something goes wrong, the board writes the error to error.txt (open it in Thonny) and restarts.

from machine import I2C, Pin
from micropython import const
import bluetooth, machine, struct, time, math, sys

led = Pin(15, Pin.OUT, value=1)   # XIAO ESP32-C6 user LED, on when 0


def show_led():
    if connections:
        led.value(0)
    else:
        led.value((time.ticks_ms() // 700) % 2)

DEVICE_NAME = "XIAO-MPU6050"
SERVICE_UUID = bluetooth.UUID("8f1a0001-5b6e-4c2a-9d3f-7e2b1c4a6d10")
DATA_UUID = bluetooth.UUID("8f1a0002-5b6e-4c2a-9d3f-7e2b1c4a6d10")
RAW_UUID = bluetooth.UUID("8f1a0004-5b6e-4c2a-9d3f-7e2b1c4a6d10")
INFO_UUID = bluetooth.UUID("8f1a0005-5b6e-4c2a-9d3f-7e2b1c4a6d10")
BIKE_AXES = "+x+y+z"        # for the phone: which sensor axes point forward, left, up
PER_MSG = 10                # readings per raw message (needs a Bluetooth MTU of at least 125)
MAX_CONNECTIONS = 3
ADVERTISE_EVERY_MS = 30000
MAX_SEND_FAILURES = 300

_IRQ_CENTRAL_CONNECT = const(1)
_IRQ_CENTRAL_DISCONNECT = const(2)

name = DEVICE_NAME.encode()
adv_data = bytes([2, 1, 6, len(name) + 1, 9]) + name
connections = set()
need_advertise = True
send_failures = 0
last_advertise = 0
ble = None
data_handle = raw_handle = info_handle = None


def on_ble_event(event, data):
    global need_advertise
    if event == _IRQ_CENTRAL_CONNECT:
        connections.add(data[0])
        need_advertise = True
    elif event == _IRQ_CENTRAL_DISCONNECT:
        connections.discard(data[0])
        need_advertise = True


def start_bluetooth():
    global ble, data_handle, raw_handle, info_handle, need_advertise, send_failures
    Pin(3, Pin.OUT, value=0)    # XIAO ESP32-C6: antenna switch on
    Pin(14, Pin.OUT, value=0)   # built-in antenna
    ble = bluetooth.BLE()
    ble.active(False)
    connections.clear()
    time.sleep_ms(100)
    ble.active(True)
    ble.config(gap_name=DEVICE_NAME)
    ble.config(addr_mode=1)
    try:
        ble.config(mtu=247)     # room for 10 readings per message
    except Exception:
        pass                    # older MicroPython: the phone still asks for a bigger size
    service = (SERVICE_UUID, ((DATA_UUID, bluetooth.FLAG_READ | bluetooth.FLAG_NOTIFY),
                              (RAW_UUID, bluetooth.FLAG_READ | bluetooth.FLAG_NOTIFY),
                              (INFO_UUID, bluetooth.FLAG_READ)))
    ((data_handle, raw_handle, info_handle),) = ble.gatts_register_services((service,))
    ble.gatts_set_buffer(raw_handle, 2 + 2 + PER_MSG * 12)
    ble.gatts_write(info_handle, "acc_lsb=2048,gyr_lsb=16.4,rate=200,axes=%s,fw=stream-1" % BIKE_AXES)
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
    # Only to devices that asked for this value
    global send_failures
    try:
        ble.gatts_write(handle, message, True)
        send_failures = 0
        return True
    except OSError:
        send_failures += 1
        if send_failures >= MAX_SEND_FAILURES:
            start_bluetooth()
        return False


# ---------- MPU6050: +-16 g, +-2000 deg/s, 44 Hz filter, 200 Hz into its FIFO ----------
i2c = I2C(0, sda=Pin(22), scl=Pin(23), freq=400000)   # XIAO D4 = SDA, D5 = SCL
MPU = 0x68
SAMPLE = 12
FIFO_MAX = 1024


def reg(addr, value):
    i2c.writeto_mem(MPU, addr, bytes([value]))


def reset_fifo():
    reg(0x23, 0x00)   # FIFO off
    reg(0x6A, 0x04)   # FIFO reset
    reg(0x6A, 0x40)   # FIFO on
    reg(0x23, 0x78)   # accel + gyro into the FIFO


def setup_sensor():
    while True:   # on power-up the sensor can need a moment
        try:
            reg(0x6B, 0x80)       # reset
            time.sleep_ms(100)
            reg(0x6B, 0x01)       # wake, gyro PLL clock
            time.sleep_ms(50)
            reg(0x1A, 0x03)       # DLPF ~44 Hz
            reg(0x19, 4)          # 1 kHz / (1 + 4) = 200 Hz
            reg(0x1B, 0x18)       # +-2000 deg/s
            reg(0x1C, 0x18)       # +-16 g
            reset_fifo()
            return
        except OSError:
            for _ in range(5):        # fast blink: sensor not answering; keep Bluetooth reachable
                led.value(not led.value())
                time.sleep_ms(100)
            keep_advertising()


def fifo_bytes():
    hi, lo = i2c.readfrom_mem(MPU, 0x72, 2)
    return (hi << 8) | lo


def main():
    time.sleep_ms(2000)
    start_bluetooth()
    keep_advertising()
    setup_sensor()

    # Gyro offset, measured over 1 s while the board is really still (it may be in someone's hand
    # at power-on). Up to 10 tries; the phone app also corrects any offset left over.
    bx = by = bz = 0
    for attempt in range(10):
        s = [0, 0, 0]
        q = [0, 0, 0]
        got = 0
        reset_fifo()
        while got < 200:
            n = fifo_bytes() // SAMPLE
            if n:
                buf = i2c.readfrom_mem(MPU, 0x74, min(n, 20) * SAMPLE)
                for k in range(len(buf) // SAMPLE):
                    g = struct.unpack_from(">hhh", buf, k * SAMPLE + 6)
                    for i in range(3):
                        s[i] += g[i]
                        q[i] += g[i] * g[i]
                    got += 1
            keep_advertising()
            show_led()
            time.sleep_ms(10)
        mean = [v / got for v in s]
        spread = max(math.sqrt(max(q[i] / got - mean[i] * mean[i], 0)) for i in range(3))
        bx, by, bz = round(mean[0]), round(mean[1]), round(mean[2])
        if spread < 3 * 16.4:          # under 3 deg/s of wobble: the board is still
            break

    msg = bytearray(4 + PER_MSG * SAMPLE)
    in_msg = 0
    seq = 0
    lost = 1          # the first message follows a gap
    roll = pitch = None
    tick = 0
    reset_fifo()
    while True:
        try:
            count = fifo_bytes()
            if count >= FIFO_MAX - SAMPLE:
                reset_fifo()      # we were too slow and readings were lost
                lost = 1
                in_msg = 0
                continue
            n = count // SAMPLE
            while n:
                take = n if n < 20 else 20
                buf = i2c.readfrom_mem(MPU, 0x74, take * SAMPLE)
                n -= take
                for k in range(take):
                    ax, ay, az, gx, gy, gz = struct.unpack_from(">hhhhhh", buf, k * SAMPLE)
                    gx -= bx; gy -= by; gz -= bz
                    struct.pack_into("<hhhhhh", msg, 4 + in_msg * SAMPLE, ax, ay, az,
                                     max(-32768, min(32767, gx)), max(-32768, min(32767, gy)), max(-32768, min(32767, gz)))
                    in_msg += 1
                    if in_msg == PER_MSG:
                        struct.pack_into("<HBB", msg, 0, seq & 0xFFFF, PER_MSG, lost)
                        send(raw_handle, msg)
                        seq += 1
                        lost = 0
                        in_msg = 0

                    # roll / pitch for the laptop page (sensor axes, as in the tilt monitor)
                    fx = ax / 2048; fy = ay / 2048; fz = az / 2048
                    ar = math.degrees(math.atan2(fy, fz))
                    ap = math.degrees(math.atan2(-fx, math.sqrt(fy * fy + fz * fz)))
                    roll = ar if roll is None or abs(ar - roll) > 180 else 0.98 * (roll + gx / 16.4 * 0.005) + 0.02 * ar
                    pitch = ap if pitch is None or abs(ap - pitch) > 180 else 0.98 * (pitch + gy / 16.4 * 0.005) + 0.02 * ap
                    tick += 1
                    if tick >= 7:
                        tick = 0
                        send(data_handle, "%.1f,%.1f" % (roll, pitch))
        except OSError:
            # a loose wire or a bump: wake the sensor again and carry on
            setup_sensor()
            lost = 1
            in_msg = 0
        keep_advertising()
        show_led()
        time.sleep_ms(15)   # the FIFO holds about 0.4 s


# No print() anywhere: with no program reading the USB port, printing can freeze the board.
try:
    main()
except KeyboardInterrupt:
    raise                   # Stop in Thonny
except Exception as e:
    try:
        with open("error.txt", "w") as f:
            sys.print_exception(e, f)
    except Exception:
        pass
    time.sleep(3)
    machine.reset()
