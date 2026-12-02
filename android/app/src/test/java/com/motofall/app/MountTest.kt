package com.motofall.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import kotlin.math.cos
import kotlin.math.sin

class MountTest {
    private fun bike(m: FloatArray, x: Float, y: Float, z: Float): FloatArray {
        val o = FloatArray(3); Mount.apply(m, x, y, z, o, 0); return o
    }

    private fun near(e: FloatArray, a: FloatArray) {
        for (i in 0 until 3) assertEquals("axis $i: ${e.toList()} vs ${a.toList()}", e[i], a[i], 1e-4f)
    }

    @Test fun flatMountIsIdentity() {
        val m = Mount.fromGravity(0f, 0f, 1f, Mount.ARROW_FORWARD)!!
        near(floatArrayOf(1f, 0f, 0f), bike(m, 1f, 0f, 0f))
        near(floatArrayOf(0f, 1f, 0f), bike(m, 0f, 1f, 0f))
        near(floatArrayOf(0f, 0f, 1f), bike(m, 0f, 0f, 1f))
    }

    @Test fun gravityAlwaysBecomesUp() {
        // the board on its side, as on the desk (gravity mostly along -Y)
        val g = floatArrayOf(0.21f, -0.92f, -0.30f)
        val m = Mount.fromGravity(g[0], g[1], g[2], Mount.ARROW_FORWARD)!!
        val n = kotlin.math.sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2])
        near(floatArrayOf(0f, 0f, n), bike(m, g[0], g[1], g[2]))
    }

    @Test fun arrowDirections() {
        // sensor flat, chip up; arrow points left on the bike -> bike forward is sensor -Y
        val left = Mount.fromGravity(0f, 0f, 1f, Mount.ARROW_LEFT)!!
        near(floatArrayOf(1f, 0f, 0f), bike(left, 0f, -1f, 0f))
        near(floatArrayOf(0f, 1f, 0f), bike(left, 1f, 0f, 0f))
        val back = Mount.fromGravity(0f, 0f, 1f, Mount.ARROW_BACKWARD)!!
        near(floatArrayOf(-1f, 0f, 0f), bike(back, 1f, 0f, 0f))
        val right = Mount.fromGravity(0f, 0f, 1f, Mount.ARROW_RIGHT)!!
        near(floatArrayOf(1f, 0f, 0f), bike(right, 0f, 1f, 0f))
    }

    @Test fun tiltedMountKeepsForwardHorizontal() {
        // sensor pitched 30 deg nose-up on the bike: "up" seen in sensor axes is (sin a, 0, cos a)
        val a = Math.toRadians(30.0)
        val m = Mount.fromGravity(sin(a).toFloat(), 0f, cos(a).toFloat(), Mount.ARROW_FORWARD)!!
        val arrow = bike(m, 1f, 0f, 0f)       // the sensor's X arrow in bike axes: forward and 30 deg up
        near(floatArrayOf(cos(a).toFloat(), 0f, sin(a).toFloat()), arrow)
    }

    @Test fun arrowVerticalIsRejected() {
        assertNull(Mount.fromGravity(1f, 0f, 0.05f, Mount.ARROW_FORWARD))
    }

    @Test fun axesSpec() {
        val m = Mount.fromAxes("-y+x+z")
        near(floatArrayOf(-2f, 1f, 3f), bike(m, 1f, 2f, 3f))
    }
}
