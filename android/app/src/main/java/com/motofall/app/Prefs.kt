package com.motofall.app

import android.content.Context

/** Settings, stored on the phone only. */
class Prefs(ctx: Context) {
    private val p = ctx.getSharedPreferences("settings", Context.MODE_PRIVATE)

    var botToken: String
        get() = p.getString("botToken", "") ?: ""
        set(v) = p.edit().putString("botToken", v.trim()).apply()
    var chatId: String
        get() = p.getString("chatId", "") ?: ""
        set(v) = p.edit().putString("chatId", v.trim()).apply()
    var riderName: String
        get() = p.getString("riderName", "") ?: ""
        set(v) = p.edit().putString("riderName", v.trim()).apply()
    var countdownS: Int
        get() = p.getInt("countdownS", 30)
        set(v) = p.edit().putInt("countdownS", v.coerceIn(5, 300)).apply()
    /** Quiet wait after a fall before the siren: standing the bike back up in this time cancels it. */
    var graceS: Int
        get() = p.getInt("graceS", 15)
        set(v) = p.edit().putInt("graceS", v.coerceIn(0, 120)).apply()
    var recordRides: Boolean
        get() = p.getBoolean("recordRides", true)
        set(v) = p.edit().putBoolean("recordRides", v).apply()
    var deviceName: String
        get() = p.getString("deviceName", "XIAO-MPU6050") ?: "XIAO-MPU6050"
        set(v) = p.edit().putString("deviceName", v.trim().ifBlank { "XIAO-MPU6050" }).apply()
    /** Which way the sensor's X arrow points on the bike (Mount.ARROW_*). */
    var arrow: Int
        get() = p.getInt("arrow", Mount.ARROW_FORWARD)
        set(v) = p.edit().putInt("arrow", v).apply()
    /** Sensor-to-bike rotation from "Calibrate", empty = not calibrated (use the board's axes). */
    var mount: String
        get() = p.getString("mount", "") ?: ""
        set(v) = p.edit().putString("mount", v).apply()

    val telegramReady get() = botToken.isNotBlank() && chatId.isNotBlank()
}
