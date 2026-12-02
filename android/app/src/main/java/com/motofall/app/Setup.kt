package com.motofall.app

import android.Manifest
import android.app.Activity
import android.app.NotificationManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import android.widget.Toast

/** Permissions and phone settings the app needs, shared by the Home and Settings screens. */
object Setup {
    fun missingPermissions(c: Context): List<String> {
        val p = mutableListOf(Manifest.permission.ACCESS_FINE_LOCATION, Manifest.permission.ACCESS_COARSE_LOCATION)
        if (Build.VERSION.SDK_INT >= 31) { p += Manifest.permission.BLUETOOTH_SCAN; p += Manifest.permission.BLUETOOTH_CONNECT }
        if (Build.VERSION.SDK_INT >= 33) p += Manifest.permission.POST_NOTIFICATIONS
        return p.filter { c.checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
    }

    fun batteryOk(c: Context) = (c.getSystemService(Context.POWER_SERVICE) as PowerManager).isIgnoringBatteryOptimizations(c.packageName)

    fun lockScreenOk(c: Context) = Build.VERSION.SDK_INT < 34 || c.getSystemService(NotificationManager::class.java).canUseFullScreenIntent()

    fun isXiaomi() = Build.MANUFACTURER.equals("Xiaomi", true) || Build.BRAND.equals("POCO", true) ||
        Build.BRAND.equals("Redmi", true) || Build.BRAND.equals("Xiaomi", true)

    @Suppress("BatteryLife") // a crash alarm must keep running with the screen off
    fun askBattery(a: Activity) {
        if (!open(a, Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:${a.packageName}"))))
            open(a, Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS))
    }

    fun askLockScreen(a: Activity) {
        if (Build.VERSION.SDK_INT >= 34) open(a, Intent(Settings.ACTION_MANAGE_APP_USE_FULL_SCREEN_INTENT, Uri.parse("package:${a.packageName}")))
    }

    fun openAppInfo(a: Activity) = open(a, Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:${a.packageName}")))

    fun open(a: Activity, i: Intent): Boolean = try { a.startActivity(i); true } catch (_: Exception) {
        Toast.makeText(a, "Please open Settings > Apps > Moto Fall Alert on your phone.", Toast.LENGTH_LONG).show(); false
    }

    const val PERMISSION_HINT = "Moto Fall Alert needs Nearby devices (to reach the sensor), Location (to send where you are) and Notifications (for the alarm)."
}
