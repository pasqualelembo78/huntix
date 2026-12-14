package com.intelligame.huntix

import android.content.Context
import com.intelligame.huntix.managers.SavedManager
import org.json.JSONObject

object AvatarWardrobeManager {
    private const val PREFS_PREFIX = "avatar_wardrobe_"
    private const val KEY_OWNED = "owned_item_ids"
    private const val KEY_EQUIPPED = "equipped_by_slot"

    fun state(context: Context): AvatarWardrobeState {
        val profile = PlayerProfileManager.myProfile
        val prefs = preferences(context)
        val owned = profile?.ownedAvatarItemIds.orEmpty().toSet() +
            prefs.getStringSet(KEY_OWNED, emptySet()).orEmpty()
        val equipped = profile?.equippedAvatarItems.orEmpty() +
            decodeEquipped(prefs.getString(KEY_EQUIPPED, null))
        return AvatarWardrobeState(owned.toSet(), equipped)
    }

    fun purchase(
        context: Context,
        itemId: String,
        onResult: (message: String) -> Unit
    ) {
        val item = AvatarWardrobeCatalog.items.firstOrNull { it.id == itemId }
        if (item == null) {
            onResult("Questo capo non è ancora disponibile.")
            return
        }
        if (item.priceMvc <= 0) {
            onResult("Prezzo del capo non valido.")
            return
        }
        val current = state(context)
        if (itemId in current.ownedItemIds) {
            onResult("Possiedi già questo capo.")
            return
        }
        if (!SavedManager.spendMvc(context, item.priceMvc.toDouble())) {
            onResult("MVC insufficienti. Saldo: ${SavedManager.getMvcBalance(context).toInt()} MVC.")
            return
        }

        val next = current.copy(ownedItemIds = current.ownedItemIds + itemId)
        persist(context, next) { error ->
            onResult(
                if (error == null) "Acquistato ${item.name}!"
                else "Acquistato ${item.name} sul dispositivo; sincronizzazione cloud non riuscita."
            )
        }
    }

    fun equip(
        context: Context,
        itemId: String,
        onResult: (message: String) -> Unit
    ) {
        val item = AvatarWardrobeCatalog.items.firstOrNull { it.id == itemId }
        if (item == null) {
            onResult("Questo capo non è ancora disponibile.")
            return
        }
        val current = state(context)
        if (itemId !in current.ownedItemIds) {
            onResult("Devi prima possedere questo capo.")
            return
        }
        val next = current.copy(equippedBySlot = current.equippedBySlot + (item.slot.id to itemId))
        persist(context, next) { error ->
            onResult(
                if (error == null) "${item.name} equipaggiato."
                else "Equipaggiato sul dispositivo; sincronizzazione cloud non riuscita."
            )
        }
    }

    private fun persist(
        context: Context,
        state: AvatarWardrobeState,
        onComplete: (String?) -> Unit
    ) {
        preferences(context).edit()
            .putStringSet(KEY_OWNED, state.ownedItemIds.toSet())
            .putString(KEY_EQUIPPED, JSONObject(state.equippedBySlot).toString())
            .apply()
        PlayerProfileManager.updateAvatarWardrobe(
            state.ownedItemIds,
            state.equippedBySlot,
            onComplete = { onComplete(null) },
            onError = onComplete
        )
    }

    private fun preferences(context: Context) =
        context.getSharedPreferences(
            PREFS_PREFIX + (PlayerProfileManager.myProfile?.playerId?.takeIf { it.isNotBlank() } ?: "local"),
            Context.MODE_PRIVATE
        )

    private fun decodeEquipped(serialized: String?): Map<String, String> {
        if (serialized.isNullOrBlank()) return emptyMap()
        return try {
            val json = JSONObject(serialized)
            json.keys().asSequence().mapNotNull { key ->
                json.optString(key).takeIf { it.isNotBlank() }?.let { key to it }
            }.toMap()
        } catch (_: Exception) {
            emptyMap()
        }
    }
}
