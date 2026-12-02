package com.motofall.app

import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.acos
import kotlin.math.sqrt

/**
 * The trained motorcycle fall detector (same as tools/train.py and the ESP32 C code):
 * 1 s windows of 200 samples, a decision every 20 samples (0.1 s), 32 features, a random forest,
 * then the two-step check: trigger after 3 fall decisions in a row, confirm only if the bike lies
 * on its side (tilt > 55 deg) for 1 s within 4 s.
 * Input: accelerometer in g and gyro in deg/s in bike axes (x forward, y left, z up).
 */
class Forest(stream: InputStream) {
    private val feat: ByteArray
    private val thr: FloatArray
    private val left: IntArray
    private val right: IntArray
    private val roots: IntArray

    init {
        val b = ByteBuffer.wrap(stream.readBytes()).order(ByteOrder.LITTLE_ENDIAN)
        val magic = ByteArray(4).also { b.get(it) }
        require(String(magic) == "FRF1") { "not a fall_model.bin file" }
        val nTrees = b.short.toInt() and 0xFFFF
        val nNodes = b.short.toInt() and 0xFFFF
        roots = IntArray(nTrees) { b.short.toInt() and 0xFFFF }
        feat = ByteArray(nNodes); thr = FloatArray(nNodes); left = IntArray(nNodes); right = IntArray(nNodes)
        for (i in 0 until nNodes) {
            feat[i] = b.get(); thr[i] = b.float
            left[i] = b.short.toInt() and 0xFFFF; right[i] = b.short.toInt() and 0xFFFF
        }
    }

    /** Probability (0..1) that the bike has fallen. */
    fun score(f: FloatArray): Float {
        var s = 0f
        for (r in roots) {
            var n = r
            while (feat[n] >= 0) n = if (f[feat[n].toInt()] <= thr[n]) left[n] else right[n]
            s += thr[n]
        }
        return s / roots.size
    }
}

class FallDetector(private val forest: Forest) {
    companion object {
        const val WIN = 200
        const val HOP = 20
        const val LAST = 50
        const val NFEAT = 32
    }

    private val buf = Array(6) { FloatArray(WIN) }
    private var pos = 0
    var count = 0L
        private set
    private val f = FloatArray(NFEAT)

    var score = 0f
        private set
    var tilt = 0f
        private set
    var triggered = false
        private set
    private var run = 0
    private var lying = 0
    private var since = 0f

    fun reset() {
        count = 0; pos = 0; run = 0; lying = 0; triggered = false; since = 0f
    }

    /** Adds one sample. Returns true the moment a fall is confirmed. */
    fun add(ax: Float, ay: Float, az: Float, gx: Float, gy: Float, gz: Float): Boolean {
        buf[0][pos] = ax; buf[1][pos] = ay; buf[2][pos] = az
        buf[3][pos] = gx; buf[4][pos] = gy; buf[5][pos] = gz
        pos = (pos + 1) % WIN
        count++
        if (count < WIN || (count - WIN) % HOP != 0L) return false
        return decide()
    }

    private fun tiltDeg(x: Float, y: Float, z: Float): Float {
        val n = sqrt(x * x + y * y + z * z).coerceAtLeast(1e-6f)
        return (acos((z / n).coerceIn(-1f, 1f)) * 57.2957795f)
    }

    /** The 32 features, in the order of FEATURE_NAMES in tools/train.py. */
    fun features(): FloatArray {
        for (c in 0 until 6) {
            val a = buf[c]
            var s = 0.0; var mn = a[0]; var mx = a[0]
            for (v in a) { s += v; if (v < mn) mn = v; if (v > mx) mx = v }
            val mean = s / WIN
            var vs = 0.0
            for (v in a) { val d = v - mean; vs += d * d }
            f[c * 4] = mean.toFloat(); f[c * 4 + 1] = sqrt(vs / WIN).toFloat(); f[c * 4 + 2] = mn; f[c * 4 + 3] = mx
        }
        var aSum = 0.0; var aMax = -1e9f; var aMin = 1e9f; var wSum = 0.0; var wMax = -1e9f
        val am = FloatArray(WIN)
        for (i in 0 until WIN) {
            val x = buf[0][i]; val y = buf[1][i]; val z = buf[2][i]
            val a = sqrt(x * x + y * y + z * z); am[i] = a
            aSum += a; if (a > aMax) aMax = a; if (a < aMin) aMin = a
            val gx = buf[3][i]; val gy = buf[4][i]; val gz = buf[5][i]
            val w = sqrt(gx * gx + gy * gy + gz * gz)
            wSum += w; if (w > wMax) wMax = w
        }
        val aMean = aSum / WIN
        var av = 0.0
        for (a in am) { val d = a - aMean; av += d * d }
        f[24] = aMean.toFloat(); f[25] = sqrt(av / WIN).toFloat(); f[26] = aMax; f[27] = aMin
        f[28] = (wSum / WIN).toFloat(); f[29] = wMax
        f[30] = tiltDeg(f[0], f[4], f[8])
        // the newest LAST samples end just before pos
        var mx = 0.0; var my = 0.0; var mz = 0.0
        for (k in 1..LAST) {
            val i = (pos - k + WIN) % WIN
            mx += buf[0][i]; my += buf[1][i]; mz += buf[2][i]
        }
        f[31] = tiltDeg((mx / LAST).toFloat(), (my / LAST).toFloat(), (mz / LAST).toFloat())
        return f
    }

    private fun decide(): Boolean {
        val f = features()
        tilt = f[31]
        score = forest.score(f)
        if (!triggered) {
            run = if (score > 0.5f) run + 1 else 0
            if (run >= 3) { triggered = true; since = 0f; lying = 0 } else return false
        } else since += 0.1f
        lying = if (f[31] > 55f) lying + 1 else 0
        if (lying >= 10) { triggered = false; run = 0; return true }
        if (since > 4f) { triggered = false; run = 0 }
        return false
    }
}
