package com.intelligame.huntix.bridge

import android.content.Context
import org.json.JSONObject

/**
 * Stato persistente della casa interattiva (Mandato §3: Android proprietario).
 * Salva posizione/stato degli oggetti, vetri rotti/riparati e kit riparazione.
 */
object HouseStateStore {
    private const val PREFS = "house_state_prefs"
    private const val KEY_PROPS = "props_json"
    private const val KEY_REPAIR_KITS = "repair_kits"

    private fun prefs(ctx: Context) =
        ctx.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    @JvmStatic
    fun getRepairKits(ctx: Context): Int = prefs(ctx).getInt(KEY_REPAIR_KITS, 1)

    @JvmStatic
    fun setRepairKits(ctx: Context, value: Int) {
        prefs(ctx).edit().putInt(KEY_REPAIR_KITS, value.coerceAtLeast(0)).apply()
    }

    @JvmStatic
    fun consumeRepairKit(ctx: Context): Int {
        val left = (getRepairKits(ctx) - 1).coerceAtLeast(0)
        setRepairKits(ctx, left)
        return left
    }

    @JvmStatic
    fun onPropState(ctx: Context, jsonData: String) {
        try {
            val o = JSONObject(jsonData)
            val propId = o.optString("propId", "")
            if (propId.isBlank()) return
            val root = JSONObject(prefs(ctx).getString(KEY_PROPS, "{}") ?: "{}")
            root.put(propId, o)
            prefs(ctx).edit().putString(KEY_PROPS, root.toString()).apply()
        } catch (_: Exception) {
        }
    }

    @JvmStatic
    fun onBroken(ctx: Context, jsonData: String) {
        onPropState(ctx, jsonData)
    }

    @JvmStatic
    fun onRepaired(ctx: Context, jsonData: String) {
        onPropState(ctx, jsonData)
    }

    @JvmStatic
    fun snapshotJson(ctx: Context): String {
        val p = prefs(ctx)
        val root = JSONObject()
        root.put("repairKits", p.getInt(KEY_REPAIR_KITS, 1))
        root.put("props", JSONObject(p.getString(KEY_PROPS, "{}") ?: "{}"))
        return root.toString()
    }
}
