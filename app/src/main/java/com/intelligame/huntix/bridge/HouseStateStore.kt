package com.intelligame.huntix.bridge

import android.content.Context
import org.json.JSONObject

/**
 * Stato persistente della casa interattiva (Mandato §3: Android proprietario).
 * Salva posizione/stato dei prop, degli oggetti interattivi (porte, luci,
 * cassetti, TV, sedute, letti, cassaforte...), bisogni del personaggio,
 * inventario e kit riparazione.
 *
 * Lo snapshot completo viene passato a Unreal all'avvio (`HouseStateSnapshot`)
 * e Unreal lo rimanda indietro come eventi puntuali, cosi' Android resta la
 * fonte di verita' senza che il motore debba conoscere il formato di salvataggio.
 */
object HouseStateStore {
    private const val PREFS = "house_state_prefs"
    private const val KEY_PROPS = "props_json"
    private const val KEY_INTERACTABLES = "interactables_json"
    private const val KEY_NEEDS = "needs_json"
    private const val KEY_INVENTORY = "inventory_json"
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

    // ── Prop prendibili / vetri (sistema storico) ───────────────────────────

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

    // ── Oggetti interattivi universali ──────────────────────────────────────

    @JvmStatic
    fun onInteractableChanged(ctx: Context, jsonData: String) {
        try {
            val o = JSONObject(jsonData)
            val id = o.optString("id", "")
            if (id.isBlank()) return
            val root = JSONObject(prefs(ctx).getString(KEY_INTERACTABLES, "{}") ?: "{}")
            root.put(id, o)
            prefs(ctx).edit().putString(KEY_INTERACTABLES, root.toString()).apply()
        } catch (_: Exception) {
        }
    }

    // ── Bisogni e inventario ────────────────────────────────────────────────

    @JvmStatic
    fun onNeedsChanged(ctx: Context, jsonData: String) {
        try {
            // Normalizza: solo i quattro campi noti, cosi' il salvataggio resta piccolo.
            val o = JSONObject(jsonData)
            val n = JSONObject()
            n.put("hunger", o.optDouble("hunger", 80.0))
            n.put("thirst", o.optDouble("thirst", 75.0))
            n.put("energy", o.optDouble("energy", 85.0))
            n.put("hygiene", o.optDouble("hygiene", 80.0))
            prefs(ctx).edit().putString(KEY_NEEDS, n.toString()).apply()
        } catch (_: Exception) {
        }
    }

    @JvmStatic
    fun onInventoryChanged(ctx: Context, jsonData: String) {
        try {
            val o = JSONObject(jsonData)
            prefs(ctx).edit().putString(KEY_INVENTORY, o.toString()).apply()
        } catch (_: Exception) {
        }
    }

    /** Snapshot completo per Unreal: props, interactables, bisogni, inventario. */
    @JvmStatic
    fun snapshotJson(ctx: Context): String {
        val p = prefs(ctx)
        val root = JSONObject()
        root.put("repairKits", p.getInt(KEY_REPAIR_KITS, 1))
        root.put("props", JSONObject(p.getString(KEY_PROPS, "{}") ?: "{}"))
        root.put("interactables", JSONObject(p.getString(KEY_INTERACTABLES, "{}") ?: "{}"))
        root.put("needs", JSONObject(p.getString(KEY_NEEDS, "{}") ?: "{}"))
        root.put("inventory", JSONObject(p.getString(KEY_INVENTORY, "{}") ?: "{}"))
        return root.toString()
    }
}
