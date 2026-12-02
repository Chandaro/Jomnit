package com.motofall.app

import org.junit.Assert.assertEquals
import org.junit.Test

/** The phone detector must give the same scores as the Python model (models/check_windows.csv:
 *  200 x 6 raw values per row + the Python score). */
class FallDetectorTest {
    @Test
    fun scoresMatchPython() {
        val forest = Forest(javaClass.classLoader!!.getResourceAsStream("fall_model.bin"))
        val rows = javaClass.classLoader!!.getResourceAsStream("check_windows.csv")!!.bufferedReader().readLines().filter { it.isNotBlank() }
        var worst = 0f
        for (line in rows) {
            val v = line.split(",").map { it.toFloat() }
            val det = FallDetector(forest)
            for (i in 0 until 200) det.add(v[i * 6], v[i * 6 + 1], v[i * 6 + 2], v[i * 6 + 3], v[i * 6 + 4], v[i * 6 + 5])
            val expected = v[1200]
            println("phone %.4f  python %.4f".format(det.score, expected))
            worst = maxOf(worst, kotlin.math.abs(det.score - expected))
        }
        assertEquals(0f, worst, 0.002f)
    }
}
