package com.motofall.app

import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast

/** Home: one status, one button, and what is left to set up. Everything else is in Settings. */
class MainActivity : Activity() {
    private val h = Handler(Looper.getMainLooper())
    private lateinit var prefs: Prefs
    private lateinit var ui: Ui

    private lateinit var badge: TextView
    private lateinit var title: TextView
    private lateinit var detail: TextView
    private lateinit var live: TextView
    private lateinit var okBtn: Button
    private lateinit var startBtn: Button
    private lateinit var setupCard: LinearLayout
    private lateinit var setupList: LinearLayout
    private lateinit var last: TextView
    private var qa: android.content.BroadcastReceiver? = null
    private var afterPermissions: (() -> Unit)? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = Prefs(this)
        ui = Ui(this)
        @Suppress("DEPRECATION") window.statusBarColor = ui.bg
        @Suppress("DEPRECATION") if (!ui.dark) window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR

        val page = ui.col(18, 16)

        // header
        val head = ui.row()
        head.addView(ui.text("Moto Fall Alert", 24f, bold = true), LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        head.addView(ui.button("Settings", ui.blue, size = 15f, outline = true) { openSettings(null) })
        page.addView(head)

        // status
        val card = ui.card().apply { gravity = Gravity.CENTER_HORIZONTAL; setPadding(ui.dp(20), ui.dp(26), ui.dp(20), ui.dp(22)) }
        badge = ui.text("", 34f, Color.WHITE, bold = true).apply { gravity = Gravity.CENTER }
        card.addView(badge, LinearLayout.LayoutParams(ui.dp(84), ui.dp(84)))
        title = ui.text("", 24f, bold = true).apply { gravity = Gravity.CENTER }
        card.addView(title, ui.lp(16))
        detail = ui.text("", 15f, ui.sub).apply { gravity = Gravity.CENTER }
        card.addView(detail, ui.lp(6))
        live = ui.text("", 13f, ui.sub).apply { gravity = Gravity.CENTER }
        card.addView(live, ui.lp(12))
        okBtn = ui.button("I'm OK", ui.green, size = 20f) {
            startService(Intent(this, MonitorService::class.java).setAction(MonitorService.ACTION_IM_OK))
        }.apply { minHeight = ui.dp(60); visibility = View.GONE }
        card.addView(okBtn, ui.lp(16))
        page.addView(card, ui.lp(18))

        // the one big button
        startBtn = ui.button("Start ride", ui.green, size = 20f) { toggle() }.apply { minHeight = ui.dp(64) }
        page.addView(startBtn, ui.lp(14))

        // setup still to do (hidden when everything is done)
        setupCard = ui.card()
        setupCard.addView(ui.text("Finish setup", 17f, bold = true))
        setupList = ui.col()
        setupCard.addView(setupList, ui.lp(6))
        page.addView(setupCard, ui.lp(22))

        last = ui.text("", 13f, ui.sub).apply { gravity = Gravity.CENTER }
        page.addView(last, ui.lp(18))
        page.addView(ui.text("Test project, not a certified safety device.", 12f, ui.sub).apply { gravity = Gravity.CENTER }, ui.lp(10))

        val scroll = ScrollView(this).apply { setBackgroundColor(ui.bg); addView(page); isFillViewport = true }
        ui.fitSystemBars(scroll)
        setContentView(scroll)
        qa = QaHook.register(this, scroll)
    }

    override fun onResume() {
        super.onResume()
        sig = ""
        h.removeCallbacks(refresh)
        h.post(refresh)
    }

    override fun onPause() {
        h.removeCallbacks(refresh)
        super.onPause()
    }

    override fun onDestroy() {
        h.removeCallbacks(refresh)
        qa?.let { unregisterReceiver(it) }
        super.onDestroy()
    }

    private fun openSettings(section: String?) =
        startActivity(Intent(this, SettingsActivity::class.java).apply { if (section != null) putExtra("section", section) })

    private fun toggle() {
        if (MonitorState.running) startService(Intent(this, MonitorService::class.java).setAction(MonitorService.ACTION_STOP))
        else withPermissions { startForegroundService(Intent(this, MonitorService::class.java).setAction(MonitorService.ACTION_START)) }
    }

    // ------------------------------------------------------------------ setup still to do

    private var sig = ""

    private fun refreshSetup() {
        val perms = Setup.missingPermissions(this).isEmpty()
        val battery = Setup.batteryOk(this)
        val lock = Setup.lockScreenOk(this)
        val s = "${prefs.telegramReady}${prefs.mount.isNotEmpty()}$perms$battery$lock"
        if (s == sig) return
        sig = s
        setupList.removeAllViews()
        fun add(title: String, help: String, label: String, go: () -> Unit) {
            if (setupList.childCount > 0) setupList.addView(ui.divider())
            setupList.addView(ui.item(title, help, ui.button(label, ui.blue, size = 14f) { go() }), if (setupList.childCount == 0) ui.lp(8) else ui.lp())
        }
        if (!perms) add("Allow access", "Nearby devices, location and notifications.", "Allow") { withPermissions { sig = ""; refreshSetup() } }
        if (!prefs.telegramReady) add("Emergency contact", "Who gets your location after a fall.", "Set up") { openSettings("contact") }
        if (!prefs.mount.isNotEmpty()) add("Sensor position", "Tell the app how the sensor sits on the bike.", "Set up") { openSettings("sensor") }
        if (!battery) add("Keep running in the background", "So protection works with the screen off.", "Allow") { Setup.askBattery(this) }
        if (!lock) add("Alarm on the lock screen", "So the alarm shows even when the phone is locked.", "Allow") { Setup.askLockScreen(this) }
        setupCard.visibility = if (setupList.childCount == 0) View.GONE else View.VISIBLE
    }

    private fun withPermissions(action: () -> Unit) {
        val missing = Setup.missingPermissions(this)
        if (missing.isEmpty()) { action(); return }
        afterPermissions = action
        requestPermissions(missing.toTypedArray(), 1)
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        val action = afterPermissions
        afterPermissions = null
        sig = ""; refreshSetup()
        if (Setup.missingPermissions(this).isEmpty()) action?.invoke()
        else Toast.makeText(this, Setup.PERMISSION_HINT, Toast.LENGTH_LONG).show()
    }

    // ------------------------------------------------------------------ live status

    private var tick = 0

    private val refresh = object : Runnable {
        override fun run() {
            val s = MonitorState
            val ringing = s.alarm == MonitorState.Alarm.COUNTDOWN || s.alarm == MonitorState.Alarm.SENDING
            val pending = s.alarm == MonitorState.Alarm.PENDING
            data class St(val color: Int, val mark: String, val title: String, val detail: String)
            val st = when {
                ringing -> St(ui.red, "!", "Alarm is ringing", s.alarmInfo)
                pending -> St(ui.amber, "!", "Fall detected", "Alarm in ${s.pendingLeft} s. Stand the bike up, or tap I'm OK.")
                !s.running -> St(ui.grey, "–", "Protection is off", "Switch on the sensor, then tap Start ride.")
                !s.connected -> St(ui.amber, "…", "Connecting to the sensor", s.status)
                s.calibrating -> St(ui.blue, "…", "Measuring the sensor position", "Keep the bike upright and still.")
                !s.armed -> St(ui.amber, "↑", "Stand the bike up", "Not protected yet. Falls are only detected once the bike has been upright.")
                else -> St(ui.green, "✓", "You're protected", "Lock the phone and ride safely.")
            }
            badge.text = st.mark
            badge.background = GradientDrawable().apply { shape = GradientDrawable.OVAL; setColor(st.color) }
            title.text = st.title
            detail.text = st.detail
            okBtn.visibility = if (pending) View.VISIBLE else View.GONE

            live.text = if (s.connected && !ringing && !pending) "Sensor connected  ·  lean ${"%.0f".format(s.tilt)}°" else ""
            live.visibility = if (live.text.isEmpty()) View.GONE else View.VISIBLE

            startBtn.text = if (s.running) "End ride" else "Start ride"
            ui.setColor(startBtn, if (s.running) ui.grey else ui.green)

            last.text = when (s.alarm) {
                MonitorState.Alarm.CANCELLED, MonitorState.Alarm.SENT, MonitorState.Alarm.FAILED -> "Last alarm: ${s.alarmInfo}"
                else -> ""
            }
            last.visibility = if (last.text.isEmpty()) View.GONE else View.VISIBLE

            if (tick++ % 6 == 0) refreshSetup()   // every 3 s, e.g. after changing a phone setting
            h.postDelayed(this, 500)
        }
    }
}
