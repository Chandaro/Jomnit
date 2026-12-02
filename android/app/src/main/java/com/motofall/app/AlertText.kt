package com.motofall.app

import java.util.Locale

/** The text of the Telegram alert. */
object AlertText {
    fun build(who: String, time: String, lat: Double?, lon: Double?, accuracyM: Float, hospitals: List<Hospital>): String {
        val head = "MOTORBIKE CRASH ALERT\n$who's motorbike fell and stayed down, and the rider did not answer the alarm (sent at $time)."
        if (lat == null || lon == null)
            return "$head\nLocation: not available yet\nPlease call or go to them now.\n\nAmbulance in Cambodia: call 119"
        val where = f("Location: https://maps.google.com/?q=%.6f,%.6f (accuracy about %.0f m)", lat, lon, accuracyM)
        val near = Hospitals.nearest(hospitals, lat, lon)
        // no hospital of ours nearby: probably another country, where 119 is not the ambulance
        if (near.isEmpty()) return "$head\n$where\nPlease call or go to them now, and call the local ambulance."
        val list = near.mapIndexed { i, (h, km) ->
            val phone = if (h.phone.isEmpty()) "" else "\n   Phone: ${h.phone}"
            f("%d. %s, about %.1f km", i + 1, h.name, km) + phone +
                f("\n   Route: https://www.google.com/maps/dir/?api=1&origin=%.6f,%.6f&destination=%.6f,%.6f", lat, lon, h.lat, h.lon)
        }.joinToString("\n")
        return "$head\n$where\nPlease call or go to them now.\n\nAmbulance: call 119 and tell them where the rider is.\n\n" +
            "Nearest hospitals (straight line, the road is longer):\n$list"
    }

    private fun f(s: String, vararg a: Any) = String.format(Locale.US, s, *a)
}
