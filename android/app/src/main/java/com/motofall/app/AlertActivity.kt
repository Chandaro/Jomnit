package com.motofall.app

import android.app.Activity
import android.app.KeyguardManager
import android.content.Intent
import android.graphics.Color
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

/** Full-screen crash alarm: big countdown and I'M OK button, then the alert is sent. */
class AlertActivity : Activity() {
    private val h = Handler(Looper.getMainLooper())
    private lateinit var ui: Ui
    private lateinit var root: LinearLayout
    private lateinit var title: TextView
    private lateinit var count: TextView
    private lateinit var info: TextView
    private lateinit var ok: Button
    private lateinit var sendNow: Button
    private lateinit var silence: Button

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        ui = Ui(this)
        // show over the lock screen and switch the screen on
        if (Build.VERSION.SDK_INT >= 27) {
            setShowWhenLocked(true); setTurnScreenOn(true)
            (getSystemService(KEYGUARD_SERVICE) as KeyguardManager).requestDismissKeyguard(this, null)
        } else {
            @Suppress("DEPRECATION")
            window.addFlags(WindowManager.LayoutParams.FLAG_SHOW_WHEN_LOCKED or WindowManager.LayoutParams.FLAG_TURN_SCREEN_ON)
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        root = ui.col(24, 32).apply { gravity = Gravity.CENTER }
        title = ui.text("", 32f, Color.WHITE, bold = true).apply { gravity = Gravity.CENTER }
        count = ui.text("", 96f, Color.WHITE, bold = true).apply { gravity = Gravity.CENTER }
        info = ui.text("", 17f, Color.WHITE).apply { gravity = Gravity.CENTER }
        ok = ui.button("I'm OK", Color.WHITE, size = 40f) { onOk() }.apply { minHeight = ui.dp(140) }
        sendNow = ui.button("I need help, send now", Color.WHITE, outline = true, size = 17f) { service(MonitorService.ACTION_SEND_NOW) }
        silence = ui.button("Silence", Color.WHITE, outline = true, size = 17f) { service(MonitorService.ACTION_SILENCE) }
        root.addView(title)
        root.addView(count, ui.lp(4))
        root.addView(info, ui.lp(8))
        root.addView(ok, ui.lp(28))
        root.addView(sendNow, ui.lp(16))
        root.addView(silence, ui.lp(10))
        ui.fitSystemBars(root)
        setContentView(root)
        qa = QaHook.register(this, root)
        h.post(update)
    }

    private var qa: android.content.BroadcastReceiver? = null

    private fun service(action: String) = startService(Intent(this, MonitorService::class.java).setAction(action))

    private fun onOk() {
        if (MonitorState.alarm == MonitorState.Alarm.COUNTDOWN) service(MonitorService.ACTION_IM_OK)
        else service(MonitorService.ACTION_SILENCE)
        finish()
    }

    private val update = object : Runnable {
        override fun run() {
            val s = MonitorState
            val bg: Int
            when (s.alarm) {
                MonitorState.Alarm.COUNTDOWN -> {
                    bg = Color.rgb(185, 28, 28)
                    val test = s.alarmInfo.startsWith("TEST")
                    title.text = if (test) "Test alarm" else "Are you OK?"
                    count.text = s.countdownLeft.toString()
                    info.text = if (test) "This is only a test. No message is sent."
                                else "A fall was detected. If you don't answer, your location is sent to your emergency contact."
                }
                MonitorState.Alarm.SENDING -> { bg = Color.rgb(185, 28, 28); title.text = "Getting help"; count.text = ""; info.text = s.alarmInfo }
                MonitorState.Alarm.SENT -> { bg = Color.rgb(21, 128, 61); title.text = if (s.alarmInfo.startsWith("Test")) "Test finished" else "Help is on the way"; count.text = "✓"; info.text = s.alarmInfo }
                MonitorState.Alarm.FAILED -> { bg = Color.rgb(17, 24, 39); title.text = "Message not sent"; count.text = "!"; info.text = s.alarmInfo }
                else -> { finish(); return }
            }
            root.setBackgroundColor(bg)
            window.statusBarColor = bg
            val counting = s.alarm == MonitorState.Alarm.COUNTDOWN
            ok.text = if (counting) "I'm OK" else "Close"
            ok.setTextColor(bg)
            ok.textSize = if (counting) 40f else 24f
            sendNow.visibility = if (counting && !s.alarmInfo.startsWith("TEST")) View.VISIBLE else View.GONE
            silence.visibility = if (s.sirenOn) View.VISIBLE else View.GONE
            h.postDelayed(this, 250)
        }
    }

    override fun onDestroy() {
        h.removeCallbacks(update)
        qa?.let { unregisterReceiver(it) }
        super.onDestroy()
    }
}
