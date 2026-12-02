package com.motofall.app

import android.content.Context
import android.content.res.ColorStateList
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.text.Editable
import android.text.InputType
import android.text.TextWatcher
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView

/** Small view helpers so the screens need no layout files or libraries. Colours follow the phone's dark mode. */
class Ui(private val ctx: Context) {
    val dark = (ctx.resources.configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES
    val bg = if (dark) Color.rgb(15, 17, 21) else Color.rgb(243, 244, 246)
    val card = if (dark) Color.rgb(28, 31, 37) else Color.WHITE
    val text = if (dark) Color.rgb(243, 244, 246) else Color.rgb(17, 24, 39)
    val sub = if (dark) Color.rgb(156, 163, 175) else Color.rgb(107, 114, 128)
    val line = if (dark) Color.rgb(48, 53, 62) else Color.rgb(229, 231, 235)
    val field = if (dark) Color.rgb(20, 23, 28) else Color.rgb(249, 250, 251)
    val green = Color.rgb(22, 163, 74)
    val red = Color.rgb(220, 38, 38)
    val amber = Color.rgb(217, 119, 6)
    val blue = Color.rgb(37, 99, 235)
    val grey = Color.rgb(107, 114, 128)

    fun dp(v: Int) = (v * ctx.resources.displayMetrics.density).toInt()

    fun round(color: Int, radius: Int, stroke: Int = 0, strokeColor: Int = 0) = GradientDrawable().apply {
        setColor(color); cornerRadius = dp(radius).toFloat()
        if (stroke > 0) setStroke(dp(stroke), strokeColor)
    }

    fun col(padH: Int = 0, padV: Int = 0) = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL; setPadding(dp(padH), dp(padV), dp(padH), dp(padV))
    }

    fun row() = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }

    fun card() = col(16, 14).apply { background = round(card, 16) }

    fun text(t: String, size: Float = 15f, color: Int = text, bold: Boolean = false) = TextView(ctx).apply {
        this.text = t; textSize = size; setTextColor(color)
        if (bold) typeface = Typeface.create(Typeface.DEFAULT, Typeface.BOLD)
        setLineSpacing(0f, 1.15f)
    }

    fun button(t: String, color: Int, fg: Int = Color.WHITE, size: Float = 16f, outline: Boolean = false, onClick: () -> Unit) =
        Button(ctx).apply {
            text = t; textSize = size; isAllCaps = false; setTextColor(if (outline) color else fg)
            typeface = Typeface.create(Typeface.DEFAULT, Typeface.BOLD)
            stateListAnimator = null
            minHeight = dp(48); minimumHeight = dp(48)
            setPadding(dp(14), dp(10), dp(14), dp(10))
            setColor(this, color, outline)
            setOnClickListener { onClick() }
        }

    fun setColor(b: Button, color: Int, outline: Boolean = false) {
        val shape = if (outline) round(Color.TRANSPARENT, 12, 2, color) else round(color, 12)
        b.background = RippleDrawable(ColorStateList.valueOf(Color.argb(60, 255, 255, 255)), shape, round(Color.BLACK, 12))
        if (outline) b.setTextColor(color)
    }

    fun input(value: String, hint: String, kind: Int = InputType.TYPE_CLASS_TEXT, onChange: (String) -> Unit) = EditText(ctx).apply {
        setText(value); this.hint = hint; setSingleLine(); inputType = kind
        typeface = Typeface.DEFAULT     // password fields otherwise switch to a typewriter font
        setTextColor(this@Ui.text); setHintTextColor(sub); textSize = 16f
        background = round(field, 10, 1, line)
        setPadding(dp(12), dp(12), dp(12), dp(12))
        addTextChangedListener(object : TextWatcher {
            override fun beforeTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
            override fun onTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
            override fun afterTextChanged(s: Editable?) { onChange(s?.toString() ?: "") }
        })
    }

    fun lp(top: Int = 0, w: Int = LinearLayout.LayoutParams.MATCH_PARENT, weight: Float = 0f) =
        LinearLayout.LayoutParams(w, LinearLayout.LayoutParams.WRAP_CONTENT, weight).apply { topMargin = dp(top) }

    /** "−  15 s  +" control for a whole number. */
    fun stepper(value: Int, min: Int, max: Int, step: Int, unit: String, onChange: (Int) -> Unit): LinearLayout {
        var v = value.coerceIn(min, max)
        val label = text("", 18f, bold = true).apply { gravity = Gravity.CENTER }
        fun show() { label.text = "$v $unit" }
        val minus = button("−", blue, size = 20f, outline = true) {}
        val plus = button("+", blue, size = 20f, outline = true) {}
        minus.setOnClickListener { v = (v - step).coerceAtLeast(min); show(); onChange(v) }
        plus.setOnClickListener { v = (v + step).coerceAtMost(max); show(); onChange(v) }
        show()
        return row().apply {
            addView(minus, LinearLayout.LayoutParams(dp(56), dp(48)))
            addView(label, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
            addView(plus, LinearLayout.LayoutParams(dp(56), dp(48)))
        }
    }

    /** A settings row: title + small explanation on the left, an optional button on the right. */
    fun item(title: String, help: String?, action: Button? = null) = row().apply {
        val t = col()
        t.addView(text(title, 16f, bold = true))
        if (!help.isNullOrEmpty()) t.addView(text(help, 13f, sub))
        addView(t, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        if (action != null) addView(action, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { leftMargin = dp(10) })
    }

    fun divider() = View(ctx).apply { setBackgroundColor(line); layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 1).apply { topMargin = dp(14); bottomMargin = dp(14) } }

    fun section(t: String) = text(t, 14f, sub, bold = true).apply { setPadding(dp(4), 0, 0, 0) }

    /** Android 15 draws apps behind the status and navigation bars: pad the content clear of them. */
    fun fitSystemBars(v: View) {
        val l = v.paddingLeft; val t = v.paddingTop; val r = v.paddingRight; val b = v.paddingBottom
        v.setOnApplyWindowInsetsListener { view, insets ->
            @Suppress("DEPRECATION")
            view.setPadding(l + insets.systemWindowInsetLeft, t + insets.systemWindowInsetTop,
                r + insets.systemWindowInsetRight, b + insets.systemWindowInsetBottom)
            insets
        }
        v.requestApplyInsets()
    }

    fun dot(color: Int) = View(ctx).apply {
        background = GradientDrawable().apply { shape = GradientDrawable.OVAL; setColor(color) }
        layoutParams = LinearLayout.LayoutParams(dp(12), dp(12)).apply { rightMargin = dp(10) }
    }
}
