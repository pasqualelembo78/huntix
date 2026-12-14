package com.intelligame.huntix

import android.content.Context

object PlayerCharacterAssets {
    const val DEFAULT_ID = "remy"

    private val kenneyCharacterIds = setOf(
        "humanMaleA",
        "humanFemaleA",
        "zombieMaleA",
        "zombieFemaleA"
    )

    fun resolveId(characterId: String?): String =
        when {
            characterId == DEFAULT_ID -> DEFAULT_ID
            characterId != null && characterId in kenneyCharacterIds -> characterId
            else -> DEFAULT_ID
        }

    fun selectedId(context: Context, profileCharacterId: String?): String {
        val savedId = context.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .getString("city_skin", null)
        return resolveId(savedId ?: profileCharacterId)
    }

    fun modelPath(characterId: String?): String {
        val id = resolveId(characterId)
        return if (id == DEFAULT_ID) {
            "characters/Remy.glb"
        } else {
            "characters/kenney/kenney_$id.glb"
        }
    }

    fun cityScale(characterId: String?): Float =
        if (resolveId(characterId) == DEFAULT_ID) 0.3f else 0.65f

    fun previewCameraDistance(characterId: String?): String =
        if (resolveId(characterId) == DEFAULT_ID) "4.5m" else "2.5m"
}
