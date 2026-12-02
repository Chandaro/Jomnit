package com.motofall.app

import kotlin.math.sqrt

/**
 * How the sensor sits on the bike. A 3x3 rotation (row-major) from sensor axes to bike axes
 * (x forward, y left, z up), measured once with the bike upright and still:
 *   up      = the measured gravity direction
 *   forward = the direction the sensor's X arrow points, flattened onto the ground plane and
 *             turned by the user's choice (arrow points forward / backward / left / right).
 */
object Mount {
    const val ARROW_FORWARD = 0
    const val ARROW_BACKWARD = 1
    const val ARROW_LEFT = 2
    const val ARROW_RIGHT = 3

    /** Returns the rotation, or null if the sensor's X arrow points almost straight up or down. */
    fun fromGravity(gx: Float, gy: Float, gz: Float, arrow: Int): FloatArray? {
        val n = sqrt(gx * gx + gy * gy + gz * gz)
        if (n < 0.5f || n > 1.5f) return null                 // not still, or not in g
        val up = floatArrayOf(gx / n, gy / n, gz / n)
        // the arrow (sensor X) flattened onto the ground plane
        var a = floatArrayOf(1f - up[0] * up[0], -up[0] * up[1], -up[0] * up[2])
        val an = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])
        if (an < 0.35f) return null                           // arrow within ~20 deg of vertical
        a = floatArrayOf(a[0] / an, a[1] / an, a[2] / an)
        val leftOfArrow = cross(up, a)                        // up x arrow = 90 deg to the left
        val fwd = when (arrow) {
            ARROW_BACKWARD -> neg(a)
            ARROW_LEFT -> neg(leftOfArrow)                    // arrow points left: forward is to its right
            ARROW_RIGHT -> leftOfArrow
            else -> a
        }
        val left = cross(up, fwd)
        return floatArrayOf(fwd[0], fwd[1], fwd[2], left[0], left[1], left[2], up[0], up[1], up[2])
    }

    /** Rotation for a board whose axes are already the bike's (or a "+x+y+z"-style mapping). */
    fun fromAxes(spec: String): FloatArray {
        val m = floatArrayOf(1f, 0f, 0f, 0f, 1f, 0f, 0f, 0f, 1f)
        val parts = Regex("([+-])([xyz])").findAll(spec).toList()
        if (parts.size != 3) return m
        m.fill(0f)
        for (k in 0 until 3) {
            m[k * 3 + "xyz".indexOf(parts[k].groupValues[2])] = if (parts[k].groupValues[1] == "-") -1f else 1f
        }
        return m
    }

    fun apply(m: FloatArray, x: Float, y: Float, z: Float, out: FloatArray, at: Int) {
        out[at] = m[0] * x + m[1] * y + m[2] * z
        out[at + 1] = m[3] * x + m[4] * y + m[5] * z
        out[at + 2] = m[6] * x + m[7] * y + m[8] * z
    }

    fun encode(m: FloatArray) = m.joinToString(",")
    fun decode(s: String): FloatArray? =
        s.split(",").mapNotNull { it.trim().toFloatOrNull() }.takeIf { it.size == 9 }?.toFloatArray()

    private fun cross(a: FloatArray, b: FloatArray) = floatArrayOf(
        a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])

    private fun neg(a: FloatArray) = floatArrayOf(-a[0], -a[1], -a[2])
}
