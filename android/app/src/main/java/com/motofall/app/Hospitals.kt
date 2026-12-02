package com.motofall.app

import android.content.Context
import kotlin.math.asin
import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.sqrt

class Hospital(val name: String, val lat: Double, val lon: Double, val phone: String)

/** Nearest general hospitals in Cambodia, from a list inside the app (tools/make_hospitals.py), so it needs no internet. */
object Hospitals {
    /** Farther than this, the crash is probably outside the area the list covers. */
    private const val MAX_KM = 100.0

    /** Never throws: the alert must go out even if the list cannot be read. */
    fun load(c: Context): List<Hospital> = try {
        parse(c.assets.open("hospitals.csv").bufferedReader(Charsets.UTF_8).use { it.readLines() })
    } catch (_: Exception) { emptyList() }

    fun parse(lines: List<String>): List<Hospital> = lines.mapNotNull { line ->
        val p = line.split(";")
        val lat = p.getOrNull(1)?.toDoubleOrNull()
        val lon = p.getOrNull(2)?.toDoubleOrNull()
        if (line.startsWith("#") || lat == null || lon == null) null else Hospital(p[0], lat, lon, p.getOrElse(3) { "" }.trim())
    }

    /** The nearest hospitals with their straight-line distance in km. */
    fun nearest(all: List<Hospital>, lat: Double, lon: Double, n: Int = 3): List<Pair<Hospital, Double>> =
        all.map { it to km(lat, lon, it.lat, it.lon) }.filter { it.second <= MAX_KM }.sortedBy { it.second }.take(n)

    fun km(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
        val dLat = Math.toRadians(lat2 - lat1)
        val dLon = Math.toRadians(lon2 - lon1)
        val h = sin(dLat / 2) * sin(dLat / 2) + cos(Math.toRadians(lat1)) * cos(Math.toRadians(lat2)) * sin(dLon / 2) * sin(dLon / 2)
        return 2 * 6371.0 * asin(sqrt(h.coerceIn(0.0, 1.0)))
    }
}
