package com.motofall.app

import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.graphics.drawable.Icon
import android.content.Intent
import android.content.pm.ServiceInfo
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.AudioAttributes
import android.media.AudioManager
import android.media.MediaPlayer
import android.media.RingtoneManager
import android.os.Build
import android.os.CancellationSignal
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import java.io.BufferedWriter
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.UUID
import kotlin.concurrent.thread
import kotlin.math.sqrt

/** Live state shown by the screens. Written by the service, read by the activities. */
object MonitorState {
    /** PENDING = fall detected, quiet wait: standing the bike back up cancels it before any siren. */
    enum class Alarm { IDLE, PENDING, COUNTDOWN, SENDING, SENT, FAILED, CANCELLED }
    @Volatile var pendingLeft = 0

    @Volatile var running = false
    @Volatile var status = "Not started"
    @Volatile var connected = false
    @Volatile var rate = 0
    @Volatile var lost = 0
    @Volatile var score = 0f
    @Volatile var tilt = 0f
    @Volatile var alarm = Alarm.IDLE
    @Volatile var countdownLeft = 0
    @Volatile var alarmInfo = ""
    @Volatile var recording = ""
    @Volatile var sirenOn = false
    /** Crash detection is armed only after the bike has been upright for 0.5 s (not lying on a desk or the ground). */
    @Volatile var armed = false
    @Volatile var calibrating = false
    @Volatile var calibInfo = ""
    @Volatile var gyroBias = ""
}

@SuppressLint("MissingPermission") // permissions are requested by MainActivity before the service starts
class MonitorService : Service() {
    companion object {
        const val ACTION_START = "start"
        const val ACTION_STOP = "stop"
        const val ACTION_IM_OK = "im_ok"
        const val ACTION_SEND_NOW = "send_now"
        const val ACTION_SILENCE = "silence"
        const val ACTION_TEST_ALARM = "test_alarm"
        const val ACTION_CALIBRATE = "calibrate"
        const val ACTION_MOUNT_CHANGED = "mount_changed"

        val SERVICE: UUID = UUID.fromString("8f1a0001-5b6e-4c2a-9d3f-7e2b1c4a6d10")
        val RAW: UUID = UUID.fromString("8f1a0004-5b6e-4c2a-9d3f-7e2b1c4a6d10")
        val INFO: UUID = UUID.fromString("8f1a0005-5b6e-4c2a-9d3f-7e2b1c4a6d10")
        val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
        private const val ARM_DEG = 40f          // "upright" = leaning less than this
        private const val ARM_TICKS = 5          // 0.5 s upright switches protection on
        private const val STOOD_UP_TICKS = 20    // 2 s upright cancels a fall ("stood back up")
        private const val NOTE_MONITOR = 1
        private const val NOTE_ALARM = 2
    }

    private val main = Handler(Looper.getMainLooper())
    private lateinit var prefs: Prefs
    private lateinit var detector: FallDetector
    private var gatt: BluetoothGatt? = null
    private var scanning = false
    private var stopping = false
    private var wakeLock: PowerManager.WakeLock? = null

    // sensor -> bike axes
    private var rot = Mount.fromAxes("+x+y+z")
    private var boardAxes = "+x+y+z"
    private var uprightTicks = 0
    private var calN = 0
    private val calSum = DoubleArray(3)
    private val calSq = DoubleArray(3)
    private var accLsb = 2048f
    private var gyrLsb = 16.4f
    private var lastSeq = -1
    private var samplesThisSecond = 0

    // ride recording (real data for training later)
    private var rec: BufferedWriter? = null
    private var recT = 0L

    // alarm
    private var player: MediaPlayer? = null
    private var savedAlarmVolume = -1
    private var testAlarm = false
    private var torchOn = false
    private var location: Location? = null
    private var locCancel: CancellationSignal? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        prefs = Prefs(this)
        detector = FallDetector(Forest(assets.open("fall_model.bin")))
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel("monitor", "Ride monitoring", NotificationManager.IMPORTANCE_LOW))
        nm.createNotificationChannel(NotificationChannel("alarm", "Crash alarm", NotificationManager.IMPORTANCE_HIGH).apply {
            setBypassDnd(true); enableVibration(true)
        })
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> { shutdown(); return START_NOT_STICKY }
            ACTION_IM_OK -> { cancelAlarm(); return START_STICKY }
            ACTION_SEND_NOW -> { if (MonitorState.alarm == MonitorState.Alarm.COUNTDOWN) MonitorState.countdownLeft = 0; return START_STICKY }
            ACTION_SILENCE -> { stopSiren(); return START_STICKY }
            ACTION_TEST_ALARM -> { goForeground(); startAlarm(test = true); return START_STICKY }
            ACTION_CALIBRATE -> { startCalibration(); return START_STICKY }
            ACTION_MOUNT_CHANGED -> { loadMount(); return START_STICKY }
        }
        goForeground()
        if (!MonitorState.running) {
            MonitorState.running = true
            stopping = false
            wakeLock = (getSystemService(POWER_SERVICE) as PowerManager)
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "motofall:monitor").apply { acquire() }
            startScan()
            main.post(rateTick)
        }
        return START_STICKY
    }

    private fun goForeground() {
        val n = monitorNotification("Ride protection is on")
        if (Build.VERSION.SDK_INT >= 29)
            startForeground(NOTE_MONITOR, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE or ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION)
        else startForeground(NOTE_MONITOR, n)
    }

    private fun monitorNotification(text: String): Notification {
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        return Notification.Builder(this, "monitor")
            .setSmallIcon(R.drawable.ic_stat)
            .setContentTitle("Moto Fall Alert")
            .setContentText(text)
            .setContentIntent(open)
            .setOngoing(true)
            .build()
    }

    private fun setStatus(s: String) {
        MonitorState.status = s
        getSystemService(NotificationManager::class.java).notify(NOTE_MONITOR, monitorNotification(s))
    }

    // ------------------------------------------------------------------ Bluetooth

    // Scanning alternates: with a name filter (works with the screen off), then without a filter
    // (some phones' name filter never matches), which also lists what the phone can see.
    private var scanTry = 0
    private val seenNames = linkedSetOf<String>()
    private var seenCount = 0
    private val seenAddrs = hashSetOf<String>()
    private var connectTry = 0
    private var gattStep = ""

    private fun startScan() {
        if (stopping || gatt != null) return
        val adapter = (getSystemService(BLUETOOTH_SERVICE) as BluetoothManager).adapter
        if (adapter == null || !adapter.isEnabled) {
            setStatus("Bluetooth is off. Please turn it on.")
            main.postDelayed({ startScan() }, 3000)
            return
        }
        if (Build.VERSION.SDK_INT < 31) {
            // Android 11 and older only find Bluetooth devices while Location is switched on
            val lm = getSystemService(LOCATION_SERVICE) as LocationManager
            val on = if (Build.VERSION.SDK_INT >= 28) lm.isLocationEnabled
                     else lm.isProviderEnabled(LocationManager.GPS_PROVIDER) || lm.isProviderEnabled(LocationManager.NETWORK_PROVIDER)
            if (!on) {
                setStatus("Please turn on Location. This phone needs it to find the sensor.")
                main.postDelayed({ startScan() }, 3000)
                return
            }
        }
        val scanner = adapter.bluetoothLeScanner ?: run { main.postDelayed({ startScan() }, 3000); return }
        val filtered = scanTry % 2 == 0
        scanTry++
        seenNames.clear(); seenAddrs.clear(); seenCount = 0
        setStatus("Looking for the sensor...")
        val filters = if (filtered) listOf(ScanFilter.Builder().setDeviceName(prefs.deviceName).build()) else emptyList()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        scanning = true
        try {
            scanner.startScan(filters, settings, scanCallback)
        } catch (e: Exception) {
            scanning = false
            setStatus("Cannot search for the sensor. Check that the app is allowed to use Bluetooth.")
            main.postDelayed({ startScan() }, 5000)
            return
        }
        main.postDelayed(scanTimeout, 12000)
    }

    private val scanTimeout = Runnable {
        if (!scanning) return@Runnable
        stopScan()
        val near = seenNames.filter { it.contains("XIAO", true) || it.contains("MPU", true) || it.contains("ESP", true) || it.contains("MPY", true) }
        val msg = when {
            near.isNotEmpty() -> "Sensor not found. Nearby: ${near.joinToString()}. If one of these is yours, enter its name in Settings > Advanced."
            seenCount > 0 -> "Sensor not found. Is it switched on? If the laptop tilt page is open, close it."
            else -> "Sensor not found. Is it switched on and nearby?"
        }
        setStatus("$msg Still looking...")
        main.postDelayed({ startScan() }, 2000)
    }

    private fun stopScan() {
        main.removeCallbacks(scanTimeout)
        if (!scanning) return
        scanning = false
        try {
            (getSystemService(BLUETOOTH_SERVICE) as BluetoothManager).adapter?.bluetoothLeScanner?.stopScan(scanCallback)
        } catch (_: Exception) {}
    }

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val name = result.scanRecord?.deviceName ?: result.device.name
            if (seenAddrs.add(result.device.address)) {
                seenCount++
                if (!name.isNullOrBlank()) seenNames += name
            }
            if (!scanning || name == null || !name.equals(prefs.deviceName, ignoreCase = true)) return
            main.post {
                if (!scanning) return@post
                stopScan()
                connect(result.device)
            }
        }

        override fun onScanFailed(errorCode: Int) {
            main.post {
                scanning = false
                main.removeCallbacks(scanTimeout)
                setStatus("Bluetooth had a problem (code $errorCode). Trying again. If this keeps happening, turn Bluetooth off and on.")
                main.postDelayed({ startScan() }, 5000)
            }
        }
    }

    private fun step(s: String) {
        gattStep = s
        main.post { setStatus(s) }
    }

    private fun connect(device: BluetoothDevice) {
        connectTry++
        step("Sensor found. Connecting...")
        gatt = if (Build.VERSION.SDK_INT >= 26)
            device.connectGatt(this, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
        else device.connectGatt(this, false, gattCallback)
        main.removeCallbacks(connectTimeout)
        main.postDelayed(connectTimeout, 20000)
    }

    // If any step hangs (some phones never answer an MTU request), start again
    private val connectTimeout = Runnable {
        if (MonitorState.connected || gatt == null) return@Runnable
        setStatus("The sensor stopped answering. Trying again...")
        try { gatt?.disconnect() } catch (_: Exception) {}
        reconnectLater()
    }

    private fun reconnectLater() {
        main.removeCallbacks(connectTimeout)
        MonitorState.connected = false
        try { gatt?.close() } catch (_: Exception) {}
        gatt = null
        closeRecording()
        if (!stopping) main.postDelayed({ startScan() }, 2000)
    }

    /** Android keeps a copy of the board's services from earlier connections (e.g. the old tilt firmware). Clear it. */
    private fun refreshCache(g: BluetoothGatt) {
        try { g.javaClass.getMethod("refresh").invoke(g) } catch (_: Exception) {}
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                connectTry = 0
                refreshCache(g)
                step("Connecting...")
                // MTU first, alone: other requests at the same time make it fail on many phones
                main.postDelayed({
                    if (gatt !== g) return@postDelayed
                    if (!g.requestMtu(247)) { step("Connecting..."); g.discoverServices() }
                }, 300)
            } else {
                val why = when (status) {
                    0 -> ""
                    8 -> " (out of range or switched off)"
                    19 -> ""
                    22 -> ""
                    62 -> ""
                    133 -> ""
                    else -> ""
                }
                main.post {
                    if (gatt !== g) { try { g.close() } catch (_: Exception) {}; return@post }
                    val hint = if (connectTry >= 3) " If this keeps happening, turn Bluetooth off and on and restart the sensor." else ""
                    setStatus((if (MonitorState.connected) "Lost the sensor$why." else "Could not connect$why.") + " Trying again...$hint")
                    reconnectLater()
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            if (mtu < 4 + 10 * 12 + 3)
                step("Connecting...")
            else step("Connecting...")
            main.postDelayed({ if (gatt === g) g.discoverServices() }, 100)
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (g.getService(SERVICE) == null) {
                main.post { setStatus("This device is not a fall sensor, or its software is old. Install firmware/esp32_stream/main.py on it.") }
                return
            }
            step("Connecting...")
            val info = g.getService(SERVICE)?.getCharacteristic(INFO)
            if (info == null || !g.readCharacteristic(info)) subscribe(g)
        }

        @Deprecated("Android 12 and older")
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            @Suppress("DEPRECATION") onInfo(g, c.value ?: ByteArray(0))
        }

        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
            onInfo(g, value)
        }

        @Deprecated("Android 12 and older")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            @Suppress("DEPRECATION") if (c.uuid == RAW) onRaw(c.value ?: return)
        }

        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            if (c.uuid == RAW) onRaw(value)
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            if (d.uuid != CCCD) return
            if (status != BluetoothGatt.GATT_SUCCESS) {
                main.post { setStatus("The sensor did not start sending. Trying again..."); try { g.disconnect() } catch (_: Exception) {}; reconnectLater() }
                return
            }
            main.post {
                main.removeCallbacks(connectTimeout)
                MonitorState.connected = true
                MonitorState.armed = false; uprightTicks = 0
                gyroBias.fill(0f); stillN = 0; stillSum.fill(0.0); stillSq.fill(0.0); MonitorState.gyroBias = ""
                detector.reset(); lastSeq = -1
                openRecording()
                setStatus("Connected.")
                main.removeCallbacks(noDataCheck)
                main.postDelayed(noDataCheck, 5000)
            }
            g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
        }
    }

    private fun onInfo(g: BluetoothGatt, value: ByteArray) {
        // e.g. "acc_lsb=2048,gyr_lsb=16.4,rate=200,axes=+x+y+z,fw=stream-1"
        val kv = String(value).split(",").mapNotNull { it.split("=").takeIf { p -> p.size == 2 }?.let { p -> p[0] to p[1] } }.toMap()
        kv["acc_lsb"]?.toFloatOrNull()?.let { accLsb = it }
        kv["gyr_lsb"]?.toFloatOrNull()?.let { gyrLsb = it }
        boardAxes = kv["axes"] ?: "+x+y+z"
        main.post { loadMount() }
        subscribe(g)
    }

    /** The calibrated mounting if there is one, otherwise the axes the board reports. */
    private fun loadMount() {
        rot = Mount.decode(prefs.mount) ?: Mount.fromAxes(boardAxes)
        detector.reset()
        MonitorState.armed = false; uprightTicks = 0
    }

    // ------------------------------------------------------------------ mounting calibration

    private fun startCalibration() {
        if (!MonitorState.connected) {
            MonitorState.calibInfo = "Tap Start ride on the home screen first, so the phone is connected to the sensor."
            return
        }
        calN = 0; calSum.fill(0.0); calSq.fill(0.0)
        MonitorState.calibrating = true
        MonitorState.calibInfo = "Measuring... keep the bike upright and still."
    }

    /** Called with each reading in sensor axes (g) while calibrating. */
    private fun calibrationSample(x: Float, y: Float, z: Float) {
        val v = floatArrayOf(x, y, z)
        for (i in 0 until 3) { calSum[i] += v[i]; calSq[i] += v[i] * v[i] }
        if (++calN < 400) return
        MonitorState.calibrating = false
        val m = FloatArray(3) { (calSum[it] / calN).toFloat() }
        val sd = (0 until 3).maxOf { sqrt((calSq[it] / calN - m[it] * m[it]).coerceAtLeast(0.0)) }
        if (sd > 0.05) {
            MonitorState.calibInfo = "The bike moved during calibration. Hold it still and try again."
            return
        }
        val r = Mount.fromGravity(m[0], m[1], m[2], prefs.arrow)
        if (r == null) {
            MonitorState.calibInfo = "The arrow on the sensor points up or down. Turn the sensor so the arrow points along the bike, then try again."
            return
        }
        prefs.mount = Mount.encode(r)
        main.post { loadMount() }
        MonitorState.calibInfo = "Calibrated at " + SimpleDateFormat("HH:mm", Locale.US).format(Date()) +
            ". This is now \"upright\"."
    }

    private fun subscribe(g: BluetoothGatt) {
        val raw = g.getService(SERVICE)?.getCharacteristic(RAW)
        if (raw == null) {
            main.post { setStatus("The sensor has old software. Install firmware/esp32_stream/main.py on it.") }
            return
        }
        step("Connecting...")
        g.setCharacteristicNotification(raw, true)
        val d = raw.getDescriptor(CCCD) ?: run {
            main.post { setStatus("The sensor software looks damaged. Install firmware/esp32_stream/main.py on it again.") }
            return
        }
        if (Build.VERSION.SDK_INT >= 33) g.writeDescriptor(d, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
        else {
            @Suppress("DEPRECATION") d.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            @Suppress("DEPRECATION") g.writeDescriptor(d)
        }
    }

    // ------------------------------------------------------------------ data

    private fun onRaw(value: ByteArray) {
        if (value.size < 4) return
        val b = ByteBuffer.wrap(value).order(ByteOrder.LITTLE_ENDIAN)
        val seq = b.short.toInt() and 0xFFFF
        val n = b.get().toInt() and 0xFF
        val flags = b.get().toInt()
        if (value.size < 4 + n * 12) return
        // lost readings (board too slow, or radio dropped messages): start the windows again
        val gap = lastSeq >= 0 && ((seq - lastSeq) and 0xFFFF) != 1
        if (gap || (flags and 1) != 0) {
            if (lastSeq >= 0) MonitorState.lost++
            if (gap && ((seq - lastSeq) and 0xFFFF) > 5) detector.reset()
        }
        lastSeq = seq
        val s = FloatArray(6)
        val v = FloatArray(6)
        val r = rot
        for (k in 0 until n) {
            for (c in 0 until 6) s[c] = b.short.toFloat()
            val a0 = s[0] / accLsb; val a1 = s[1] / accLsb; val a2 = s[2] / accLsb
            val g0 = s[3] / gyrLsb; val g1 = s[4] / gyrLsb; val g2 = s[5] / gyrLsb
            if (MonitorState.calibrating) calibrationSample(a0, a1, a2)
            stillSample(a0, a1, a2, g0, g1, g2)
            Mount.apply(r, a0, a1, a2, v, 0)
            Mount.apply(r, g0 - gyroBias[0], g1 - gyroBias[1], g2 - gyroBias[2], v, 3)
            record(v[0], v[1], v[2], v[3], v[4], v[5])
            samplesThisSecond++
            val fell = detector.add(v[0], v[1], v[2], v[3], v[4], v[5])
            if (detector.count >= FallDetector.WIN && detector.count % FallDetector.HOP == 0L) checkArmed()
            if (fell && MonitorState.armed) {
                MonitorState.armed = false; uprightTicks = 0   // no second alarm until the bike is upright again
                main.post { startPending() }
            }
        }
        MonitorState.score = detector.score
        MonitorState.tilt = detector.tilt
    }

    // Gyro offset: the board removes it at power-on, but if the board was moving then (held in the
    // hand), every reading stays off by a constant. Whenever the sensor is completely still for 1 s,
    // the average gyro reading is that offset: measure it and subtract it.
    private val gyroBias = FloatArray(3)
    private val stillSum = DoubleArray(6)
    private val stillSq = DoubleArray(6)
    private var stillN = 0

    private fun stillSample(a0: Float, a1: Float, a2: Float, g0: Float, g1: Float, g2: Float) {
        val x = floatArrayOf(a0, a1, a2, g0, g1, g2)
        for (i in 0 until 6) { stillSum[i] += x[i]; stillSq[i] += x[i] * x[i] }
        if (++stillN < 200) return
        val sd = DoubleArray(6) { sqrt((stillSq[it] / stillN - (stillSum[it] / stillN).let { m -> m * m }).coerceAtLeast(0.0)) }
        if (sd[0] < 0.03 && sd[1] < 0.03 && sd[2] < 0.03 && sd[3] < 3.0 && sd[4] < 3.0 && sd[5] < 3.0) {
            for (i in 0 until 3) gyroBias[i] = (stillSum[3 + i] / stillN).toFloat()
            MonitorState.gyroBias = "%.1f, %.1f, %.1f".format(gyroBias[0], gyroBias[1], gyroBias[2])
        }
        stillN = 0; stillSum.fill(0.0); stillSq.fill(0.0)
    }

    /** Arm after 0.5 s upright (checked every 0.1 s), so a board lying on a table or a bike already on the ground does not alarm. */
    private fun checkArmed() {
        // Counted every 0.1 s. Protection switches on after 0.5 s upright (a sensor lying on a table is
        // never upright, so it still never alarms). Cancelling a fall needs 2 s upright (see startPending),
        // so a bounce during the fall cannot cancel it.
        uprightTicks = if (detector.tilt < ARM_DEG) uprightTicks + 1 else 0
        if (!MonitorState.armed && uprightTicks >= ARM_TICKS) MonitorState.armed = true
    }

    private val noDataCheck = Runnable {
        if (MonitorState.connected && MonitorState.rate == 0 && lastSeq < 0)
            setStatus("Connected, but no readings arrive. Check the 4 sensor wires, then restart the sensor.")
    }

    private val rateTick = object : Runnable {
        override fun run() {
            MonitorState.rate = samplesThisSecond
            samplesThisSecond = 0
            if (MonitorState.running) main.postDelayed(this, 1000)
        }
    }

    // ------------------------------------------------------------------ ride recording

    private fun openRecording() {
        if (!prefs.recordRides) return
        closeRecording()
        val dir = File(getExternalFilesDir(null), "rides").apply { mkdirs() }
        val f = File(dir, "ride_" + SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date()) + ".csv")
        rec = f.bufferedWriter().apply { write("t_s,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps\n") }
        recT = 0
        MonitorState.recording = f.name
    }

    private fun record(ax: Float, ay: Float, az: Float, gx: Float, gy: Float, gz: Float) {
        val w = rec ?: return
        recT++
        w.write(String.format(Locale.US, "%.3f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f\n", recT / 200.0, ax, ay, az, gx, gy, gz))
    }

    private fun closeRecording() {
        try { rec?.close() } catch (_: Exception) {}
        rec = null
        MonitorState.recording = ""
    }

    // ------------------------------------------------------------------ alarm

    /**
     * A fall was detected. Wait quietly (vibrate once, notification): many falls are a small drop
     * where the rider stands the bike straight back up. If the bike is upright again for 2 s
     * within the waiting time, nothing rings. Otherwise the siren and the I'M OK countdown start.
     */
    private fun startPending() {
        val a = MonitorState.alarm
        if (a == MonitorState.Alarm.PENDING || a == MonitorState.Alarm.COUNTDOWN || a == MonitorState.Alarm.SENDING) return
        val wait = prefs.graceS
        if (wait <= 0) { startAlarm(test = false); return }
        rec?.flush()
        MonitorState.alarm = MonitorState.Alarm.PENDING
        MonitorState.pendingLeft = wait
        MonitorState.alarmInfo = "Fall detected"
        testAlarm = false
        fetchLocation()       // start early, so the position is ready if the alert is sent
        vibrateOnce()
        val ok = PendingIntent.getService(this, 2, Intent(this, MonitorService::class.java).setAction(ACTION_IM_OK), PendingIntent.FLAG_IMMUTABLE)
        fun note(left: Int) = Notification.Builder(this, "alarm")
            .setSmallIcon(R.drawable.ic_stat)
            .setContentTitle("Fall detected")
            .setContentText("Alarm in $left s unless the bike is stood back up")
            .setCategory(Notification.CATEGORY_ALARM)
            .setOnlyAlertOnce(true)
            .addAction(Notification.Action.Builder(Icon.createWithResource(this, R.drawable.ic_stat), "I'm OK", ok).build())
            .setOngoing(true)
            .build()
        val nm = getSystemService(NotificationManager::class.java)
        nm.notify(NOTE_ALARM, note(wait))
        main.post(object : Runnable {
            override fun run() {
                if (MonitorState.alarm != MonitorState.Alarm.PENDING) return
                if (uprightTicks >= STOOD_UP_TICKS) {   // upright for 2 s again: the rider picked the bike up
                    MonitorState.alarm = MonitorState.Alarm.CANCELLED
                    MonitorState.alarmInfo = "Fall at " + SimpleDateFormat("HH:mm", Locale.US).format(Date()) +
                        ", bike stood back up: no alarm"
                    locCancel?.cancel()
                    nm.cancel(NOTE_ALARM)
                    return
                }
                if (MonitorState.pendingLeft <= 0) { startAlarm(test = false); return }
                nm.notify(NOTE_ALARM, note(MonitorState.pendingLeft))
                MonitorState.pendingLeft--
                main.postDelayed(this, 1000)
            }
        })
    }

    private fun vibrateOnce() {
        val vib = if (Build.VERSION.SDK_INT >= 31) (getSystemService(VIBRATOR_MANAGER_SERVICE) as VibratorManager).defaultVibrator
                  else @Suppress("DEPRECATION") (getSystemService(VIBRATOR_SERVICE) as Vibrator)
        vib.vibrate(VibrationEffect.createWaveform(longArrayOf(0, 400, 200, 400), -1))
    }

    private fun startAlarm(test: Boolean) {
        if (MonitorState.alarm == MonitorState.Alarm.COUNTDOWN || MonitorState.alarm == MonitorState.Alarm.SENDING) return
        val wasPending = MonitorState.alarm == MonitorState.Alarm.PENDING
        MonitorState.alarm = MonitorState.Alarm.COUNTDOWN
        testAlarm = test
        MonitorState.countdownLeft = if (test) 10 else prefs.countdownS
        MonitorState.alarmInfo = if (test) "TEST: no message will be sent" else "Tap I'm OK if you are fine."
        rec?.flush()
        startSiren()
        if (!wasPending) fetchLocation()
        val full = PendingIntent.getActivity(this, 1, Intent(this, AlertActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE)
        val ok = PendingIntent.getService(this, 2, Intent(this, MonitorService::class.java).setAction(ACTION_IM_OK), PendingIntent.FLAG_IMMUTABLE)
        val note = Notification.Builder(this, "alarm")
            .setSmallIcon(R.drawable.ic_stat)
            .setContentTitle(if (test) "Test alarm" else "Are you OK?")
            .setContentText(if (test) "No message is sent. Tap I'm OK to stop." else "A fall was detected. Tap I'm OK if you are fine.")
            .setCategory(Notification.CATEGORY_ALARM)
            .setFullScreenIntent(full, true)
            .setContentIntent(full)
            .addAction(Notification.Action.Builder(Icon.createWithResource(this, R.drawable.ic_stat), "I'm OK", ok).build())
            .setOngoing(true)
            .build()
        getSystemService(NotificationManager::class.java).notify(NOTE_ALARM, note)
        try { startActivity(Intent(this, AlertActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) } catch (_: Exception) {}
        main.post(object : Runnable {
            override fun run() {
                if (MonitorState.alarm != MonitorState.Alarm.COUNTDOWN) return
                if (MonitorState.countdownLeft <= 0) { if (test) testDone() else sendAlert(); return }
                MonitorState.countdownLeft--
                main.postDelayed(this, 1000)
            }
        })
    }

    private fun testDone() {
        MonitorState.alarm = MonitorState.Alarm.SENT
        MonitorState.alarmInfo = "Test finished. Tap Silence to stop the siren."
        // the notification's I'M OK no longer applies
        getSystemService(NotificationManager::class.java).cancel(NOTE_ALARM)
    }

    private fun cancelAlarm() {
        MonitorState.alarm = if (testAlarm) MonitorState.Alarm.IDLE else MonitorState.Alarm.CANCELLED
        MonitorState.alarmInfo = if (testAlarm) "" else "Cancelled: rider is OK"
        stopSiren()
        locCancel?.cancel()
        getSystemService(NotificationManager::class.java).cancel(NOTE_ALARM)
        detector.reset()
    }

    private fun sendAlert() {
        MonitorState.alarm = MonitorState.Alarm.SENDING
        MonitorState.alarmInfo = "Sending your location to your emergency contact..."
        val token = prefs.botToken; val chat = prefs.chatId
        val who = prefs.riderName.ifBlank { "The rider" }
        if (!prefs.telegramReady) {
            MonitorState.alarm = MonitorState.Alarm.FAILED
            MonitorState.alarmInfo = "No message sent: no emergency contact is set up. Call for help."
            return
        }
        thread {
            var tries = 0
            while (tries < 23 && MonitorState.alarm == MonitorState.Alarm.SENDING) {
                tries++
                val loc = location ?: lastKnown()
                val time = SimpleDateFormat("HH:mm", Locale.US).format(Date())
                val where = if (loc != null)
                    String.format(Locale.US, "Location: https://maps.google.com/?q=%.6f,%.6f (accuracy about %.0f m)", loc.latitude, loc.longitude, loc.accuracy)
                else "Location: not available yet"
                val text = "MOTORBIKE CRASH ALERT\n$who's motorbike fell and stayed down, and the rider did not answer the alarm " +
                    "(sent at $time).\n$where\nPlease call or go to them now."
                val r = Telegram.sendText(token, chat, text)
                if (r.ok) {
                    if (loc != null) Telegram.sendLocation(token, chat, loc.latitude, loc.longitude)
                    MonitorState.alarm = MonitorState.Alarm.SENT
                    MonitorState.alarmInfo = "Your location was sent at $time"
                    return@thread
                }
                MonitorState.alarmInfo = "No internet yet. Still trying to send... ($tries)"
                if (r.info.startsWith("Telegram error 4")) {   // wrong token or chat id: retrying will not help
                    MonitorState.alarm = MonitorState.Alarm.FAILED
                    MonitorState.alarmInfo = "Telegram refused the message (check the emergency contact settings). Call for help."
                    return@thread
                }
                Thread.sleep(if (tries <= 3) 3000L else 15000L)   // quick retries first: most failures are a brief network gap
            }
            if (MonitorState.alarm == MonitorState.Alarm.SENDING) {
                MonitorState.alarm = MonitorState.Alarm.FAILED
                MonitorState.alarmInfo = "Could not send the message. Call for help."
            }
        }
    }

    private fun startSiren() {
        if (player != null) return
        MonitorState.sirenOn = true
        val am = getSystemService(AUDIO_SERVICE) as AudioManager
        savedAlarmVolume = am.getStreamVolume(AudioManager.STREAM_ALARM)
        am.setStreamVolume(AudioManager.STREAM_ALARM, am.getStreamMaxVolume(AudioManager.STREAM_ALARM), 0)
        val uri = RingtoneManager.getDefaultUri(RingtoneManager.TYPE_ALARM) ?: RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE)
        player = try {
            MediaPlayer().apply {
                setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                setDataSource(this@MonitorService, uri)
                isLooping = true
                prepare(); start()
            }
        } catch (_: Exception) { null }
        val pattern = longArrayOf(0, 800, 400)
        val vib = if (Build.VERSION.SDK_INT >= 31) (getSystemService(VIBRATOR_MANAGER_SERVICE) as VibratorManager).defaultVibrator
                  else @Suppress("DEPRECATION") (getSystemService(VIBRATOR_SERVICE) as Vibrator)
        vib.vibrate(VibrationEffect.createWaveform(pattern, 0))
        main.post(torchBlink)
    }

    private val torchBlink = object : Runnable {
        override fun run() {
            if (!MonitorState.sirenOn) { setTorch(false); return }
            torchOn = !torchOn
            setTorch(torchOn)
            main.postDelayed(this, 300)
        }
    }

    private fun setTorch(on: Boolean) {
        try {
            val cm = getSystemService(CAMERA_SERVICE) as CameraManager
            val id = cm.cameraIdList.firstOrNull { cm.getCameraCharacteristics(it).get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true } ?: return
            cm.setTorchMode(id, on)
        } catch (_: Exception) {}
    }

    private fun stopSiren() {
        MonitorState.sirenOn = false
        try { player?.stop(); player?.release() } catch (_: Exception) {}
        player = null
        if (savedAlarmVolume >= 0) {
            (getSystemService(AUDIO_SERVICE) as AudioManager).setStreamVolume(AudioManager.STREAM_ALARM, savedAlarmVolume, 0)
            savedAlarmVolume = -1
        }
        val vib = if (Build.VERSION.SDK_INT >= 31) (getSystemService(VIBRATOR_MANAGER_SERVICE) as VibratorManager).defaultVibrator
                  else @Suppress("DEPRECATION") (getSystemService(VIBRATOR_SERVICE) as Vibrator)
        vib.cancel()
        setTorch(false)
        if (MonitorState.alarm != MonitorState.Alarm.COUNTDOWN && MonitorState.alarm != MonitorState.Alarm.SENDING) {
            getSystemService(NotificationManager::class.java).cancel(NOTE_ALARM)
            // a finished test is not a "last alarm" worth showing on the main screen
            if (testAlarm) { MonitorState.alarm = MonitorState.Alarm.IDLE; MonitorState.alarmInfo = ""; testAlarm = false }
            // a test alarm started the service without monitoring: stop it again
            if (!MonitorState.running) { stopForeground(STOP_FOREGROUND_REMOVE); stopSelf() }
        }
    }

    // ------------------------------------------------------------------ location

    private fun fetchLocation() {
        location = null
        val lm = getSystemService(LOCATION_SERVICE) as LocationManager
        location = lastKnown()
        val provider = if (lm.isProviderEnabled(LocationManager.GPS_PROVIDER)) LocationManager.GPS_PROVIDER else LocationManager.NETWORK_PROVIDER
        try {
            if (Build.VERSION.SDK_INT >= 30) {
                locCancel = CancellationSignal()
                lm.getCurrentLocation(provider, locCancel, mainExecutor) { l -> if (l != null) location = l }
            } else {
                val listener = object : LocationListener {
                    override fun onLocationChanged(l: Location) { location = l; lm.removeUpdates(this) }
                }
                lm.requestLocationUpdates(provider, 0L, 0f, listener, Looper.getMainLooper())
                main.postDelayed({ lm.removeUpdates(listener) }, 60000)
            }
        } catch (_: Exception) {}
    }

    private fun lastKnown(): Location? {
        val lm = getSystemService(LOCATION_SERVICE) as LocationManager
        return try {
            listOf(LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER, LocationManager.PASSIVE_PROVIDER)
                .mapNotNull { lm.getLastKnownLocation(it) }.maxByOrNull { it.time }
        } catch (_: Exception) { null }
    }

    // ------------------------------------------------------------------ stop

    private fun shutdown() {
        stopping = true
        MonitorState.running = false
        MonitorState.connected = false
        MonitorState.armed = false
        MonitorState.calibrating = false
        MonitorState.status = "Stopped"
        stopScan()
        main.removeCallbacks(connectTimeout); main.removeCallbacks(noDataCheck)
        try { gatt?.disconnect(); gatt?.close() } catch (_: Exception) {}
        gatt = null
        closeRecording()
        stopSiren()
        wakeLock?.let { if (it.isHeld) it.release() }
        main.removeCallbacksAndMessages(null)
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()
    }

    override fun onDestroy() {
        if (!stopping) shutdown()
        super.onDestroy()
    }
}
