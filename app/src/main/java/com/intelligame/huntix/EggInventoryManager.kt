package com.intelligame.huntix

import android.content.Context
import org.json.JSONArray

/**
 * EggInventoryManager — inventario uova catturate, persistito in SharedPreferences.
 *
 * - Capienza massima: 300 uova
 * - Battle team: max 3 uova selezionate per i futuri combattimenti speciali
 * - Le uova sono ordinate dalla più recente alla più vecchia (insert-front)
 */
object EggInventoryManager {

    private const val PREF        = "egg_inventory_prefs"
    private const val KEY_INV     = "inventory"
    private const val KEY_CITY_CAPTURED_IDS = "city_captured_ids"
    const val MAX_INVENTORY       = 300
    const val MAX_BATTLE_TEAM     = 3

    // ── Read ──────────────────────────────────────────────────────

    fun getInventory(ctx: Context): MutableList<EggInventoryItem> {
        val json = ctx.getSharedPreferences(PREF, Context.MODE_PRIVATE)
            .getString(KEY_INV, "[]") ?: "[]"
        val arr = try { JSONArray(json) } catch (e: Exception) { return mutableListOf() }
        val result = mutableListOf<EggInventoryItem>()
        for (i in 0 until arr.length()) {
            try {
                result.add(EggInventoryItem.fromJson(arr.getJSONObject(i)))
            } catch (_: Exception) {
                // skip malformed entries instead of losing all inventory
            }
        }
        return result
    }

    fun getInventoryCount(ctx: Context) = getInventory(ctx).size
    fun getBattleTeamCount(ctx: Context) = getInventory(ctx).count { it.inBattleTeam }
    fun getBattleTeam(ctx: Context): List<EggInventoryItem> = getInventory(ctx).filter { it.inBattleTeam }

    // ── Write ─────────────────────────────────────────────────────

    private fun saveInventory(ctx: Context, list: List<EggInventoryItem>) {
        val arr = JSONArray().also { a -> list.forEach { a.put(it.toJson()) } }
        ctx.getSharedPreferences(PREF, Context.MODE_PRIVATE)
            .edit().putString(KEY_INV, arr.toString()).apply()
    }

    /** Aggiunge un uovo all'inventario senza duplicare il suo ID. */
    @Synchronized
    fun addEgg(ctx: Context, item: EggInventoryItem): Boolean {
        val inv = getInventory(ctx)
        if (inv.any { it.eggId == item.eggId }) return false
        if (inv.size >= MAX_INVENTORY) return false
        inv.add(0, item)   // più recente in cima
        saveInventory(ctx, inv)
        return true
    }

    /**
     * Registra una cattura proveniente da Unreal una sola volta.
     * Inventario e registro degli ID vengono salvati nella stessa transazione
     * SharedPreferences: ritrasmissioni e rientri nell'area non danno premi doppi.
     * False significa ID già elaborato oppure inventario pieno.
     */
    @Synchronized
    fun addCityEggIfAbsent(ctx: Context, item: EggInventoryItem): Boolean {
        val prefs = ctx.getSharedPreferences(PREF, Context.MODE_PRIVATE)
        val captured = try { JSONArray(prefs.getString(KEY_CITY_CAPTURED_IDS, "[]") ?: "[]") }
            catch (_: Exception) { JSONArray() }
        for (i in 0 until captured.length()) {
            if (captured.optString(i) == item.eggId) return false
        }

        val inv = getInventory(ctx)
        if (inv.any { it.eggId == item.eggId }) return false
        if (inv.size >= MAX_INVENTORY) return false

        inv.add(0, item)
        val inventoryJson = JSONArray().also { a -> inv.forEach { a.put(it.toJson()) } }
        captured.put(item.eggId)
        return prefs.edit()
            .putString(KEY_INV, inventoryJson.toString())
            .putString(KEY_CITY_CAPTURED_IDS, captured.toString())
            .commit()
    }

    /**
     * Attiva/Disattiva un uovo nel battle team.
     * Restituisce false se il team è già pieno (3) e si tenta di aggiungere.
     */
    @Synchronized
    fun toggleBattleTeam(ctx: Context, istanzaId: String): Boolean {
        val inv = getInventory(ctx)
        val item = inv.firstOrNull { it.istanzaId == istanzaId } ?: return false
        val teamCount = inv.count { it.inBattleTeam }
        if (!item.inBattleTeam && teamCount >= MAX_BATTLE_TEAM) return false
        item.inBattleTeam = !item.inBattleTeam
        saveInventory(ctx, inv)
        return true
    }

    /** Elimina un uovo dall'inventario (e dal battle team se presente). */
    fun removeEgg(ctx: Context, istanzaId: String) {
        val inv = getInventory(ctx).filter { it.istanzaId != istanzaId }
        saveInventory(ctx, inv)
    }

    /** Restituisce gli egg ordinati per rarità decrescente + power decrescente. */
    fun getSortedByRarity(ctx: Context): List<EggInventoryItem> =
        getInventory(ctx).sortedWith(compareByDescending<EggInventoryItem> { it.rarity.ordinal }.thenByDescending { it.power })

    /** Restituisce gli egg ordinati per potere decrescente. */
    fun getSortedByPower(ctx: Context): List<EggInventoryItem> =
        getInventory(ctx).sortedByDescending { it.power }

    /** Restituisce gli egg di una specifica rarità. */
    fun getByRarity(ctx: Context, rarity: EggRarity): List<EggInventoryItem> =
        getInventory(ctx).filter { it.rarityId == rarity.id }
}
