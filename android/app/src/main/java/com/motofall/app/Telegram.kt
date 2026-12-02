package com.motofall.app

import java.io.OutputStreamWriter
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder

/**
 * Telegram Bot API (https://core.telegram.org/bots/api). Create a bot with @BotFather, add it to the
 * family group (or start a chat with it), and put the bot token and the chat id in the app settings.
 * Blocking calls: run them off the main thread.
 */
object Telegram {
    class Result(val ok: Boolean, val info: String)

    private fun call(token: String, method: String, params: Map<String, String>): Result {
        if (token.isBlank()) return Result(false, "no bot token set")
        return try {
            val c = URL("https://api.telegram.org/bot$token/$method").openConnection() as HttpURLConnection
            c.requestMethod = "POST"
            c.connectTimeout = 10000
            c.readTimeout = 15000
            c.doOutput = true
            c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded; charset=utf-8")
            val body = params.entries.joinToString("&") { "${it.key}=${URLEncoder.encode(it.value, "UTF-8")}" }
            OutputStreamWriter(c.outputStream, Charsets.UTF_8).use { it.write(body) }
            val code = c.responseCode
            val text = (if (code in 200..299) c.inputStream else c.errorStream)?.bufferedReader()?.readText() ?: ""
            c.disconnect()
            Result(code in 200..299 && text.contains("\"ok\":true"), if (code in 200..299) "sent" else "Telegram error $code: ${text.take(200)}")
        } catch (e: Exception) {
            Result(false, "no connection: ${e.message}")
        }
    }

    fun sendText(token: String, chatId: String, text: String) =
        call(token, "sendMessage", mapOf("chat_id" to chatId, "text" to text))

    fun sendLocation(token: String, chatId: String, lat: Double, lon: Double) =
        call(token, "sendLocation", mapOf("chat_id" to chatId, "latitude" to lat.toString(), "longitude" to lon.toString()))
}
