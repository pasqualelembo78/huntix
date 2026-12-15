package com.intelligame.huntix.reallife

import android.content.Context
import android.content.SharedPreferences
import org.json.JSONArray
import org.json.JSONObject
import java.util.UUID

/**
 * LocalNeeds — gestione locale dei bisogni Sims (per-device, senza backend).
 *
 * Se il backend è online, i bisogni vengono sincronizzati da lì.
 * Se il backend è offline (errore di rete), i bisogni locali vengono usati come fallback.
 */
object LocalNeeds {
    private const val PREFS = "rl_needs"
    private const val PENDING_ACTIONS = "pending_server_actions"
    private const val K_HUNGER = "hunger"
    private const val K_SLEEP = "sleep"
    private const val K_HYGIENE = "hygiene"
    private const val K_FUN = "fun"
    private const val K_THIRST = "thirst"

    private fun prefs(ctx: Context): SharedPreferences =
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    /** Leggi tutti i bisogni (default: 60/100) */
    fun load(ctx: Context): MutableMap<String, Float> {
        val p = prefs(ctx)
        return mutableMapOf(
            "hunger" to p.getFloat(K_HUNGER, 60f),
            "sleep" to p.getFloat(K_SLEEP, 60f),
            "hygiene" to p.getFloat(K_HYGIENE, 60f),
            "fun" to p.getFloat(K_FUN, 60f),
            "thirst" to p.getFloat(K_THIRST, 60f)
        )
    }

    /** Salva tutti i bisogni */
    fun save(ctx: Context, needs: Map<String, Float>) {
        prefs(ctx).edit().apply {
            putFloat(K_HUNGER, (needs["hunger"] ?: 60f).coerceIn(0f, 100f))
            putFloat(K_SLEEP, (needs["sleep"] ?: 60f).coerceIn(0f, 100f))
            putFloat(K_HYGIENE, (needs["hygiene"] ?: 60f).coerceIn(0f, 100f))
            putFloat(K_FUN, (needs["fun"] ?: 60f).coerceIn(0f, 100f))
            putFloat(K_THIRST, (needs["thirst"] ?: 60f).coerceIn(0f, 100f))
            apply()
        }
    }

    /** Applica un'azione: aggiungi gain al need specificato, clamp a [0, 100] */
    fun applyAction(
        ctx: Context,
        needKey: String,
        gain: Float,
        actionId: String = UUID.randomUUID().toString()
    ): Map<String, Float> {
        val needs = load(ctx)
        val current = needs[needKey] ?: 60f
        needs[needKey] = (current + gain).coerceIn(0f, 100f)
        save(ctx, needs)
        enqueueAction(ctx, actionId, needKey, gain)
        return needs
    }

    data class PendingAction(val id: String, val needKey: String, val gain: Float)

    fun pendingActions(ctx: Context): List<PendingAction> {
        val raw = prefs(ctx).getString(PENDING_ACTIONS, "[]") ?: "[]"
        val actions = JSONArray(raw)
        return (0 until actions.length()).mapNotNull { index ->
            val action = actions.optJSONObject(index) ?: return@mapNotNull null
            val id = action.optString("id")
            val key = action.optString("need_key")
            if (id.isBlank() || key.isBlank()) return@mapNotNull null
            PendingAction(id, key, action.optDouble("gain").toFloat())
        }
    }

    fun removePendingAction(ctx: Context, actionId: String) {
        val remaining = JSONArray()
        pendingActions(ctx)
            .filterNot { it.id == actionId }
            .forEach { action ->
                remaining.put(JSONObject()
                    .put("id", action.id)
                    .put("need_key", action.needKey)
                    .put("gain", action.gain.toDouble()))
            }
        prefs(ctx).edit().putString(PENDING_ACTIONS, remaining.toString()).apply()
    }

    private fun enqueueAction(ctx: Context, actionId: String, needKey: String, gain: Float) {
        val actions = JSONArray(prefs(ctx).getString(PENDING_ACTIONS, "[]") ?: "[]")
        actions.put(JSONObject()
            .put("id", actionId)
            .put("need_key", needKey)
            .put("gain", gain.toDouble()))
        prefs(ctx).edit().putString(PENDING_ACTIONS, actions.toString()).apply()
    }

    /** Sync da server Needs -> local */
    fun syncFromServer(ctx: Context, serverNeeds: Needs) {
        save(ctx, mutableMapOf(
            "hunger" to serverNeeds.hunger.toFloat(),
            "sleep" to serverNeeds.sleep.toFloat(),
            "hygiene" to serverNeeds.hygiene.toFloat(),
            "fun" to serverNeeds.funLevel.toFloat(),
            "thirst" to serverNeeds.thirst.toFloat()
        ))
    }
}
