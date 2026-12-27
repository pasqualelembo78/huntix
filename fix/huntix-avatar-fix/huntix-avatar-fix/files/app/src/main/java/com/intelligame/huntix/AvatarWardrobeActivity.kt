package com.intelligame.huntix

import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.webkit.WebChromeClient
import android.webkit.WebView
import android.widget.LinearLayout
import android.widget.Toast

class AvatarWardrobeActivity : BaseNavActivity() {
    override fun activeTab() = ""

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val profile = PlayerProfileManager.myProfile
        val characterId = PlayerCharacterAssets.selectedId(this, profile?.cityCharacterId)
        val modelPath = PlayerCharacterAssets.modelPath(characterId)
        val cameraDistance = PlayerCharacterAssets.previewCameraDistance(characterId)
        val wardrobe = AvatarWardrobeManager.state(this)
        val children = mutableListOf<android.view.View>(
            UiKit.title(this, "Guardaroba Remy", "👕"),
            UiKit.subtitle(this, "Trascina il personaggio per ruotarlo. Il modello base resta Remy; i capi saranno aggiunti quando saranno pronti gli asset 3D compatibili.")
        )

        children.add(WebView(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                UiKit.dp(this@AvatarWardrobeActivity, 300)
            )
            settings.apply {
                javaScriptEnabled = true
                domStorageEnabled = true
                allowFileAccess = false
                allowContentAccess = false
            }
            setBackgroundColor(Color.TRANSPARENT)
            webChromeClient = WebChromeClient()
            AvatarAssetWebView.configure(this, this@AvatarWardrobeActivity)
            loadDataWithBaseURL(
                AvatarAssetWebView.BASE_URL,
                """<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<script type="module" src="model-viewer/model-viewer.min.js"></script>
<style>html,body{margin:0;width:100%;height:100%;background:transparent;overflow:hidden}
model-viewer{width:100%;height:100%;background:transparent;--poster-color:transparent}</style>
</head><body><model-viewer src="$modelPath" alt="Remy" camera-controls auto-rotate
camera-orbit="0deg 75deg $cameraDistance" min-camera-orbit="auto auto 1.5m"
max-camera-orbit="auto auto 6m" field-of-view="30deg" shadow-intensity="1"
environment-image="neutral" exposure="1.2"></model-viewer></body></html>""".trimIndent(),
                "text/html",
                "UTF-8",
                null
            )
        })

        children.add(UiKit.section(this, "👚 Categorie"))
        AvatarSlot.values().forEach { slot ->
            val available = AvatarWardrobeCatalog.items.count { it.slot == slot }
            val equippedId = wardrobe.equippedBySlot[slot.id]
            val equippedName = AvatarWardrobeCatalog.items.firstOrNull { it.id == equippedId }?.name
            children.add(UiKit.row(this, slot.label,
                if (available == 0) "Nessun capo disponibile"
                else "$available capi${equippedName?.let { " · $it" } ?: ""}"
            ))
        }

        val items = AvatarWardrobeCatalog.items
        if (items.isEmpty()) {
            children.add(UiKit.subtitle(this, "Il guardaroba è vuoto: non sono ancora disponibili capi da acquistare o equipaggiare."))
        } else {
            items.forEach { item ->
                val owned = item.id in wardrobe.ownedItemIds
                val equipped = wardrobe.equippedBySlot[item.slot.id] == item.id
                children.add(UiKit.row(this, item.name, if (equipped) "Equipaggiato" else if (owned) "Posseduto" else "${item.priceMvc} MVC"))
                if (owned) {
                    children.add(UiKit.button(
                        this,
                        if (equipped) "✓ Equipaggiato" else "Equipaggia ${item.name}",
                        UiKit.ACCENT
                    ) {
                        AvatarWardrobeManager.equip(this, item.id) { message ->
                            Toast.makeText(this, message, Toast.LENGTH_SHORT).show()
                            recreate()
                        }
                    })
                }
            }
        }

        children.add(UiKit.button(this, "🛒 Vai al negozio MVC", UiKit.PURPLE) {
            startActivity(Intent(this, ShopActivity::class.java))
        })
        setContentView(UiKit.scroll(this, *children.toTypedArray()))
    }
}
