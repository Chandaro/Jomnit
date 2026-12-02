package com.motofall.app

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** The real list that ships in the app, and the alert text built from it. */
class HospitalsTest {
    private val all = Hospitals.parse(File("src/main/assets/hospitals.csv").readLines())

    @Test fun listIsComplete() {
        assertTrue("${all.size} hospitals", all.size > 80)
        for (h in all) {
            assertTrue(h.name, h.name.length > 5 && h.lat in 10.0..14.8 && h.lon in 102.3..107.7)
            assertTrue(h.name + h.phone, h.phone.isEmpty() || Regex("0\\d{2} \\d{3} \\d{3}").matches(h.phone))
        }
        assertEquals(all.size, all.map { it.name }.toSet().size)
    }

    @Test fun nearestInKnownPlaces() {
        fun first(lat: Double, lon: Double) = Hospitals.nearest(all, lat, lon).first()
        assertEquals("Calmette Hospital, Phnom Penh", first(11.5815, 104.9170).first.name)       // beside Calmette
        assertEquals("Battambang Provincial Hospital", first(13.1027, 103.1990).first.name)      // Battambang market
        assertEquals("Stung Treng Provincial Hospital", first(13.5259, 105.9683).first.name)
        assertEquals("Preah Ket Mealea Hospital, Phnom Penh", first(11.5763, 104.9230).first.name)   // Wat Phnom
        assertEquals(111.19, Hospitals.km(11.0, 105.0, 12.0, 105.0), 0.05)                       // one degree of latitude
        val three = Hospitals.nearest(all, 12.5, 104.5)
        assertEquals(3, three.size)
        assertTrue(three[0].second <= three[1].second && three[1].second <= three[2].second)
    }

    @Test fun everyPlaceInCambodiaHasOne() {   // a coarse check along the main roads
        for ((lat, lon) in listOf(10.62 to 103.53, 11.45 to 104.52, 12.0 to 105.46, 13.36 to 103.86, 12.45 to 107.19, 13.74 to 106.98, 12.85 to 102.61))
            assertTrue("$lat,$lon", Hospitals.nearest(all, lat, lon).first().second < 25)
    }

    @Test fun messageWithAndWithoutLocation() {
        val m = AlertText.build("Dara", "14:05", 11.5815, 104.9170, 12f, all)
        println(m)
        assertTrue(m.contains("119") && m.contains("1. Calmette Hospital") && m.contains("Phone: 023 426 948") && m.contains("\n3. "))
        assertTrue(m.contains("https://maps.google.com/?q=11.581500,104.917000"))
        assertTrue("Telegram's limit is 4096", m.length < 2000)
        val none = AlertText.build("Dara", "14:05", null, null, 0f, all)
        assertTrue(none.contains("not available yet") && none.contains("119") && !none.contains("Nearest"))
        val bangkok = AlertText.build("Dara", "14:05", 13.7563, 100.5018, 12f, all)
        assertFalse(bangkok.contains("119") || bangkok.contains("Nearest"))
        assertTrue("works without the list", AlertText.build("Dara", "14:05", 11.5, 104.9, 12f, emptyList()).contains("maps.google.com"))
    }
}
