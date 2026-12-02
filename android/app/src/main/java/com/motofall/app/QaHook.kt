package com.motofall.app

import android.app.Activity
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ApplicationInfo
import android.os.Build
import android.util.Log
import android.view.View
import android.view.ViewGroup
import android.widget.EditText
import android.widget.ScrollView
import android.widget.TextView

/**
 * Test hook for checking the app from a PC over USB debugging, on phones that block simulated taps
 * (Xiaomi / POCO). Debug builds only. Only the adb shell can send it: the broadcast needs the
 * android.permission.DUMP permission, which normal apps cannot get.
 *   adb shell am broadcast -a com.motofall.app.QA --es click "Set up"
 *   adb shell am broadcast -a com.motofall.app.QA --es type "Bot token" --es text "abc"
 *   adb shell am broadcast -a com.motofall.app.QA --ei scroll 1200
 *   adb shell am broadcast -a com.motofall.app.QA --es dump 1
 */
object QaHook {
    private const val ACTION = "com.motofall.app.QA"

    fun register(a: Activity, root: View): BroadcastReceiver? {
        if (a.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE == 0) return null
        val r = object : BroadcastReceiver() {
            override fun onReceive(c: Context, i: Intent) {
                i.getStringExtra("click")?.let { t ->
                    val v = find(root, t)
                    if (v == null) log("click: not found '$t'")
                    else {
                        (generateSequence(v.parent) { it.parent }.firstOrNull { it is ScrollView } as? ScrollView)
                            ?.let { s -> s.scrollTo(0, (top(v, s) - s.height / 3).coerceAtLeast(0)) }
                        log("click '$t' enabled=${v.isEnabled} -> ${v.performClick()}")
                    }
                }
                i.getStringExtra("type")?.let { hint ->
                    val e = all(root).filterIsInstance<EditText>().firstOrNull { it.hint?.toString()?.contains(hint, true) == true }
                    if (e == null) log("type: no field '$hint'") else { e.setText(i.getStringExtra("text") ?: ""); log("typed into '$hint'") }
                }
                if (i.hasExtra("scroll")) {
                    val s = all(root).filterIsInstance<ScrollView>().firstOrNull() ?: (root as? ScrollView)
                    s?.scrollTo(0, i.getIntExtra("scroll", 0)); log("scroll ${s?.scrollY}")
                }
                if (i.hasExtra("dump")) all(root).filterIsInstance<TextView>()
                    .filter { it.isShown && it.text.isNotBlank() }
                    .forEach { log("text${if (!it.isEnabled) " (disabled)" else ""}: ${it.text.toString().replace("\n", " | ").take(160)}") }
            }
        }
        val f = IntentFilter(ACTION)
        if (Build.VERSION.SDK_INT >= 33) a.registerReceiver(r, f, "android.permission.DUMP", null, Context.RECEIVER_EXPORTED)
        else a.registerReceiver(r, f, "android.permission.DUMP", null)
        return r
    }

    private fun log(s: String) = Log.i("MotoFallQA", s)

    private fun all(v: View): List<View> =
        if (v is ViewGroup) listOf(v) + (0 until v.childCount).flatMap { all(v.getChildAt(it)) } else listOf(v)

    private fun find(root: View, t: String): View? {
        val views = all(root).filter { it.isShown }
        return views.firstOrNull { it is TextView && it.isClickable && it.text.toString().equals(t, true) }
            ?: views.firstOrNull { it is TextView && it.isClickable && it.text.toString().contains(t, true) }
            ?: views.firstOrNull { it.isClickable && it !is TextView && all(it).any { c -> c is TextView && c.text.toString().contains(t, true) } }
    }

    private fun top(v: View, s: ScrollView): Int {
        var y = 0; var cur: View = v
        while (cur !== s) { y += cur.top; cur = cur.parent as? View ?: break }
        return y
    }
}
