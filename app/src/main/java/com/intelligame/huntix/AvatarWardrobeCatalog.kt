package com.intelligame.huntix

enum class AvatarSlot(val id: String, val label: String) {
    HAIR("hair", "Capelli"),
    HEADWEAR("headwear", "Cappelli"),
    TOP("top", "Maglie e giacche"),
    BOTTOM("bottom", "Pantaloni"),
    SHOES("shoes", "Scarpe"),
    ACCESSORY("accessory", "Accessori")
}

data class AvatarWardrobeItem(
    val id: String,
    val name: String,
    val slot: AvatarSlot,
    val priceMvc: Int,
    val modelAssetPath: String
)

/** Add compatible Remy items here when their 3D assets are ready. */
object AvatarWardrobeCatalog {
    val items: List<AvatarWardrobeItem> = emptyList()
}

data class AvatarWardrobeState(
    val ownedItemIds: Set<String> = emptySet(),
    val equippedBySlot: Map<String, String> = emptyMap()
)
