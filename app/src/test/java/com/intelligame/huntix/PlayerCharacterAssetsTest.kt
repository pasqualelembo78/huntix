package com.intelligame.huntix

import org.junit.Assert.assertEquals
import org.junit.Test

class PlayerCharacterAssetsTest {

    @Test
    fun remyIsTheDefaultAndUsesTheSharedGlb() {
        assertEquals(PlayerCharacterAssets.DEFAULT_ID, PlayerCharacterAssets.resolveId(null))
        assertEquals("characters/Remy.glb", PlayerCharacterAssets.modelPath("remy"))
    }

    @Test
    fun existingCharacterChoicesKeepTheirSharedAssetPaths() {
        assertEquals(
            "characters/kenney/kenney_humanFemaleA.glb",
            PlayerCharacterAssets.modelPath("humanFemaleA")
        )
    }

    @Test
    fun unsupportedCharacterIdsFallBackToRemy() {
        assertEquals("remy", PlayerCharacterAssets.resolveId("missing-model"))
    }
}
