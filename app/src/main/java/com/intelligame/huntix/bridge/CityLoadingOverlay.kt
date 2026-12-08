package com.intelligame.huntix.bridge

import android.app.Activity
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.view.ViewParent
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.TextView
import com.intelligame.huntix.AppLog
import com.intelligame.huntix.R
import java.util.Locale

/**
 * Overlay di caricamento della città per Unreal.
 *
 * Stesso aspetto che BridgeActivity mostrava sopra Unity: splash in
 * center-crop, barra di avanzamento e fase/testo aggiornati dagli eventi
 * `CityProgress`, chiusura su `CityReady`, pulsante "Salta attesa" e timeout
 * di sicurezza. Vive nell'Activity del motore (GameActivity) e viene
 * agganciato da StoreUnityBridge, così Android non deve conoscere il motore.
 */
class CityLoadingOverlay(private val activity: Activity) {

    companion object {
        private const val TAG = "HuntixCityOverlay"
        private const val TIMEOUT_MS = 120_000L
    }

    private val handler = Handler(Looper.getMainLooper())
    private var root: View? = null
    private var progressBar: ProgressBar? = null
    private var statusText: TextView? = null
    private var bytesText: TextView? = null

    private val timeout = Runnable {
        android.util.Log.d(TAG, "timeout ${TIMEOUT_MS / 1000}s, rimuovo overlay")
        dismiss("timeout ${TIMEOUT_MS / 1000}s")
    }

    /** Mostra l'overlay (idempotente, sempre sul thread UI). */
    fun show() {
        activity.runOnUiThread {
            if (root != null) return@runOnUiThread
            android.util.Log.d(TAG, "overlay di caricamento città mostrato")

            val container = FrameLayout(activity)
            container.setBackgroundColor(Color.BLACK)

            val splash = ImageView(activity)
            splash.setImageResource(R.drawable.splashscreen)
            splash.scaleType = ImageView.ScaleType.CENTER_CROP
            container.addView(splash, FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT))

            val scrim = LinearLayout(activity)
            scrim.orientation = LinearLayout.VERTICAL
            scrim.gravity = Gravity.CENTER
            scrim.setPadding(dp(24), dp(18), dp(24), dp(16))
            val gradient = GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM,
                intArrayOf(0x00000000, 0xCC000000.toInt()))
            gradient.cornerRadius = dp(16).toFloat()
            scrim.background = gradient

            val bar = ProgressBar(activity, null,
                android.R.attr.progressBarStyleHorizontal).apply {
                isIndeterminate = false
                max = 100
                progress = 0
            }
            scrim.addView(bar, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(8)))

            val status = TextView(activity).apply {
                text = "Caricamento città…"
                textSize = 13f
                setTextColor(Color.WHITE)
                gravity = Gravity.CENTER
                setPadding(0, dp(8), 0, 0)
            }
            scrim.addView(status, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT))

            val bytes = TextView(activity).apply {
                text = ""
                textSize = 12f
                setTextColor(0xFFB0B0B0.toInt())
                gravity = Gravity.CENTER
                setPadding(0, dp(4), 0, 0)
            }
            scrim.addView(bytes, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT))

            val skip = TextView(activity).apply {
                text = "Salta attesa"
                textSize = 13f
                setTextColor(0xFF87CEEB.toInt())
                gravity = Gravity.CENTER
                setPadding(0, dp(8), 0, 0)
                setOnClickListener { dismiss("Salta attesa") }
            }
            scrim.addView(skip, LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT))

            container.addView(scrim, FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM))

            try {
                activity.addContentView(container, ViewGroup.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT))
            } catch (t: Throwable) {
                android.util.Log.w(TAG, "overlay non aggiunto: ${t.message}")
                return@runOnUiThread
            }

            root = container
            progressBar = bar
            statusText = status
            bytesText = bytes
            handler.removeCallbacks(timeout)
            handler.postDelayed(timeout, TIMEOUT_MS)
        }
    }

    /** Aggiorna fase, percentuale e byte letti (JSON CityProgress). */
    fun update(phase: String?, section: String?, percent: Int, bytes: Long) {
        activity.runOnUiThread {
            if (root == null) return@runOnUiThread
            progressBar?.progress = percent.coerceIn(0, 100)
            val label = when {
                phase.isNullOrEmpty() -> "Caricamento città…"
                phase == "Costruzione" && !section.isNullOrEmpty() -> "$phase · $section"
                else -> phase
            }
            statusText?.text = "$label — $percent%"
            bytesText?.text = "${formatBytes(bytes)} caricati"
        }
    }

    /** True solo se la view dell'overlay e' davvero agganciata alla Activity.
     *  Va letto dal thread UI (il watchdog lo fa). */
    fun isShowing(): Boolean = root != null

    /** Rimuove l'overlay (CityReady, "Salta attesa" o timeout). */
    fun dismiss() = dismiss("richiesta")

    /** Come [dismiss], ma scrive nel log il motivo: serve a capire se la
     *  chiusura viene da CityReady (motore avviato), da "Salta attesa"
     *  (utente) o dal timeout di sicurezza. */
    fun dismiss(reason: String) {
        activity.runOnUiThread {
            handler.removeCallbacks(timeout)
            val view = root ?: return@runOnUiThread
            (view.parent as? ViewGroup)?.removeView(view)
            root = null
            progressBar = null
            statusText = null
            bytesText = null
            android.util.Log.d(TAG, "overlay rimosso ($reason)")
            AppLog.i("Unreal", "overlay caricamento citta' rimosso: $reason")
        }
    }

    private fun formatBytes(bytes: Long): String = when {
        bytes >= 1024L * 1024L -> String.format(Locale.ITALY, "%.1f MB", bytes / (1024.0 * 1024.0))
        bytes >= 1024L -> String.format(Locale.ITALY, "%.0f KB", bytes / 1024.0)
        else -> "$bytes B"
    }

    private fun dp(value: Int): Int =
        Math.round(value * activity.resources.displayMetrics.density)
}
