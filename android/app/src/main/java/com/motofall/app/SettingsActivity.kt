package com.motofall.app

import android.app.Activity
import android.content.Intent
import android.content.res.ColorStateList
import android.graphics.Color
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.InputType
import android.view.View
import android.widget.Button
import android.widget.CheckBox
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import kotlin.concurrent.thread

/** Everything that is set once: emergency contact, alarm times, sensor position, phone settings. */
class SettingsActivity : Activity() {
    private val h = Handler(Looper.getMainLooper())
    private lateinit var prefs: Prefs
    private lateinit var ui: Ui
    private lateinit var scroll: ScrollView
    private val sections = mutableMapOf<String, View>()
    private var qa: android.content.BroadcastReceiver? = null

    private lateinit var testBtn: Button
    private lateinit var testInfo: TextView
    private val arrowBtns = mutableListOf<Button>()
    private lateinit var calibBtn: Button
    private lateinit var calibInfo: TextView
    private lateinit var phoneCard: LinearLayout

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefs = Prefs(this)
        ui = Ui(this)
        @Suppress("DEPRECATION") window.statusBarColor = ui.bg
        @Suppress("DEPRECATION") if (!ui.dark) window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR

        val page = ui.col(18, 12)
        val head = ui.row()
        head.addView(ui.button("‹  Home", ui.blue, size = 15f, outline = true) { finish() })
        head.addView(ui.text("Settings", 22f, bold = true).apply { setPadding(ui.dp(14), 0, 0, 0) })
        page.addView(head)

        add(page, "contact", "Emergency contact", contactCard())
        add(page, "alarm", "Alarm", alarmCard())
        add(page, "sensor", "Sensor position", sensorCard())
        phoneCard = ui.card()
        add(page, "phone", "Phone settings", phoneCard)
        add(page, "advanced", "Advanced", advancedCard())
        page.addView(ui.text("Changes are saved automatically.", 12f, ui.sub).apply { gravity = android.view.Gravity.CENTER }, ui.lp(18))

        scroll = ScrollView(this).apply { setBackgroundColor(ui.bg); addView(page); isFillViewport = true }
        ui.fitSystemBars(scroll)
        setContentView(scroll)
        qa = QaHook.register(this, scroll)
        intent.getStringExtra("section")?.let { s -> scroll.post { sections[s]?.let { scroll.scrollTo(0, it.top - ui.dp(8)) } } }
    }

    private fun add(page: LinearLayout, key: String, title: String, card: View) {
        val label = ui.section(title)
        sections[key] = label
        page.addView(label, ui.lp(24))
        page.addView(card, ui.lp(8))
    }

    override fun onResume() {
        super.onResume()
        refreshPhone()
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

    // ------------------------------------------------------------------ emergency contact

    private fun contactCard(): LinearLayout {
        val c = ui.card()
        c.addView(ui.text("If you fall and do not answer the alarm, the app sends your location to this Telegram chat.", 14f, ui.sub))
        fun field(label: String, value: String, hint: String, kind: Int, save: (String) -> Unit) {
            c.addView(ui.text(label, 14f, bold = true), ui.lp(14))
            c.addView(ui.input(value, hint, kind) { save(it); testInfo.text = "" }, ui.lp(6))
        }
        testInfo = ui.text("", 14f, ui.sub)
        field("Your name", prefs.riderName, "Shown in the message", InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_WORDS) { prefs.riderName = it }
        field("Telegram bot token", prefs.botToken, "123456789:ABC...", InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD) { prefs.botToken = it }
        field("Chat or group ID", prefs.chatId, "-1001234567890", InputType.TYPE_CLASS_TEXT) { prefs.chatId = it }
        testBtn = ui.button("Send a test message", ui.blue) { sendTest() }
        c.addView(testBtn, ui.lp(16))
        c.addView(testInfo, ui.lp(8))

        val help = ui.text("1. In Telegram, open @BotFather and send /newbot. It gives you the bot token.\n" +
                "2. Add your bot to your family group and write one message there.\n" +
                "3. Open api.telegram.org/bot<token>/getUpdates in a browser. The chat ID is the number after \"chat\":{\"id\":",
            13f, ui.sub).apply { visibility = View.GONE }
        c.addView(ui.button("How do I get these?", ui.grey, size = 14f, outline = true) {
            help.visibility = if (help.visibility == View.GONE) View.VISIBLE else View.GONE
        }, ui.lp(10))
        c.addView(help, ui.lp(8))
        return c
    }

    private fun sendTest() {
        if (!prefs.telegramReady) { show(testInfo, ui.red, "Enter the bot token and the chat ID first."); return }
        testBtn.isEnabled = false; testBtn.text = "Sending..."
        show(testInfo, ui.sub, "")
        thread {
            val r = Telegram.sendText(prefs.botToken, prefs.chatId,
                "Test from Moto Fall Alert: this chat will get a message if ${prefs.riderName.ifBlank { "the rider" }} falls and does not answer.")
            h.post {
                testBtn.isEnabled = true; testBtn.text = "Send a test message"
                when {
                    r.ok -> show(testInfo, ui.green, "✓ Sent. Check the Telegram chat.")
                    r.info.contains("401") -> show(testInfo, ui.red, "The bot token is not right.")
                    r.info.contains("400") || r.info.contains("403") -> show(testInfo, ui.red, "Telegram refused. Check the chat ID, and that the bot is in the group.")
                    else -> show(testInfo, ui.red, "No internet connection. Try again.")
                }
            }
        }
    }

    private fun show(t: TextView, color: Int, s: String) { t.setTextColor(color); t.text = s }

    // ------------------------------------------------------------------ alarm

    private fun alarmCard(): LinearLayout {
        val c = ui.card()
        c.addView(ui.item("Quiet time after a fall", "The phone only vibrates. Stand the bike back up in this time and nothing rings."))
        c.addView(ui.stepper(prefs.graceS, 0, 120, 5, "s") { prefs.graceS = it }, ui.lp(10))
        c.addView(ui.divider())
        c.addView(ui.item("Time to answer the alarm", "If you do not tap I'm OK in this time, your location is sent."))
        c.addView(ui.stepper(prefs.countdownS, 5, 300, 5, "s") { prefs.countdownS = it }, ui.lp(10))
        c.addView(ui.divider())
        c.addView(ui.item("Try the alarm", "Loud siren, vibration and flashlight. No message is sent."))
        c.addView(ui.button("Try the alarm", ui.amber) { tryAlarm() }, ui.lp(10))
        return c
    }

    private fun tryAlarm() {
        val missing = Setup.missingPermissions(this)
        if (missing.isNotEmpty()) { requestPermissions(missing.toTypedArray(), 2); return }
        startForegroundService(Intent(this, MonitorService::class.java).setAction(MonitorService.ACTION_TEST_ALARM))
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (Setup.missingPermissions(this).isEmpty()) { if (requestCode == 2) tryAlarm() }
        else Toast.makeText(this, Setup.PERMISSION_HINT, Toast.LENGTH_LONG).show()
    }

    // ------------------------------------------------------------------ sensor position

    private fun sensorCard(): LinearLayout {
        val c = ui.card()
        c.addView(ui.text("1. Which way does the arrow printed on the sensor point?", 15f, bold = true))
        val r = ui.row()
        listOf("Forward", "Back", "Left", "Right").forEachIndexed { i, name ->
            val b = ui.button(name, ui.blue, size = 14f) { chooseArrow(i) }.apply { setPadding(ui.dp(4), ui.dp(10), ui.dp(4), ui.dp(10)); maxLines = 1 }
            arrowBtns += b
            r.addView(b, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { if (i < 3) rightMargin = ui.dp(6) })
        }
        c.addView(r, ui.lp(10))
        c.addView(ui.text("2. Stand the bike upright and still (the stand is fine), with Start ride on. Then tap:", 15f, bold = true), ui.lp(18))
        calibBtn = ui.button("Save this as upright", ui.blue) { calibrate() }
        c.addView(calibBtn, ui.lp(10))
        calibInfo = ui.text("", 14f, ui.sub)
        c.addView(calibInfo, ui.lp(8))
        c.addView(ui.button("Forget saved position", ui.grey, size = 14f, outline = true) {
            prefs.mount = ""
            MonitorState.calibInfo = ""
            mountChanged()
        }, ui.lp(12))
        showArrow()
        return c
    }

    private fun chooseArrow(i: Int) {
        if (prefs.arrow == i) return
        prefs.arrow = i
        if (prefs.mount.isNotEmpty()) { prefs.mount = ""; MonitorState.calibInfo = "Arrow changed: please save the upright position again."; mountChanged() }
        showArrow()
    }

    private fun showArrow() = arrowBtns.forEachIndexed { i, b ->
        ui.setColor(b, ui.blue, outline = i != prefs.arrow)
        if (i == prefs.arrow) b.setTextColor(Color.WHITE)
    }

    private fun calibrate() {
        if (!MonitorState.connected) { MonitorState.calibInfo = "Tap Start ride on the home screen first, so the phone is connected to the sensor."; return }
        startService(Intent(this, MonitorService::class.java).setAction(MonitorService.ACTION_CALIBRATE))
    }

    private fun mountChanged() {
        if (MonitorState.running) startService(Intent(this, MonitorService::class.java).setAction(MonitorService.ACTION_MOUNT_CHANGED))
    }

    // ------------------------------------------------------------------ phone settings

    private var phoneSig = ""

    private fun refreshPhone() {
        val battery = Setup.batteryOk(this)
        val lock = Setup.lockScreenOk(this)
        val s = "$battery$lock"
        if (s == phoneSig) return
        phoneSig = s
        phoneCard.removeAllViews()
        fun status(ok: Boolean, title: String, help: String, go: () -> Unit) {
            if (phoneCard.childCount > 0) phoneCard.addView(ui.divider())
            phoneCard.addView(ui.item(title, if (ok) "✓ Done" else help,
                if (ok) null else ui.button("Allow", ui.blue, size = 14f) { go() }))
        }
        status(battery, "Keep running in the background", "Needed so protection works with the screen off.") { Setup.askBattery(this) }
        if (android.os.Build.VERSION.SDK_INT >= 34)
            status(lock, "Alarm on the lock screen", "Needed so the alarm shows when the phone is locked.") { Setup.askLockScreen(this) }
        if (Setup.isXiaomi()) {
            phoneCard.addView(ui.divider())
            phoneCard.addView(ui.item("Autostart (Xiaomi, POCO, Redmi)", "In App info, turn Autostart on. The app cannot check this one for you.",
                ui.button("Open", ui.blue, size = 14f) { Setup.openAppInfo(this) }))
        }
    }

    // ------------------------------------------------------------------ advanced

    private fun advancedCard(): LinearLayout {
        val c = ui.card()
        c.addView(ui.text("Sensor name", 14f, bold = true))
        c.addView(ui.input(prefs.deviceName, "XIAO-MPU6050") { prefs.deviceName = it }, ui.lp(6))
        c.addView(ui.text("Do not pair the sensor in the phone's Bluetooth settings. The app connects by itself.", 13f, ui.sub), ui.lp(6))
        c.addView(ui.divider())
        c.addView(CheckBox(this).apply {
            text = "Save ride recordings"
            setTextColor(ui.text); textSize = 15f; isChecked = prefs.recordRides
            buttonTintList = ColorStateList.valueOf(ui.blue)
            setOnCheckedChangeListener { _, on -> prefs.recordRides = on }
        })
        c.addView(ui.text("Real rides help make the fall detection better. Files are in Android/data/com.motofall.app/files/rides.", 13f, ui.sub), ui.lp(2))
        return c
    }

    // ------------------------------------------------------------------ live bits

    private var tick = 0

    private val refresh = object : Runnable {
        override fun run() {
            val s = MonitorState
            calibInfo.text = s.calibInfo.ifEmpty { if (prefs.mount.isNotEmpty()) "✓ Position saved." else "Not saved yet." }
            calibBtn.isEnabled = !s.calibrating
            calibBtn.text = if (s.calibrating) "Measuring..." else "Save this as upright"
            if (tick++ % 6 == 0) refreshPhone()
            h.postDelayed(this, 500)
        }
    }
}
