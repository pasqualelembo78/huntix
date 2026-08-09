package com.intelligame.huntix.reallife

import com.intelligame.huntix.managers.PoiSearchManager
import org.json.JSONArray
import org.json.JSONObject
import java.util.Locale

/**
 * PoiJsonFactory — costruisce la "pagina JSON sintetica" per i POI OSM che non
 * hanno una pagina personalizzata (custom_pages_index). Usata sia dal flusso
 * Unity (StoreUnityBridge.openPoiPage) sia dalla mappa legacy
 * (POICustomPageActivity quando riceve un url "osm:...").
 *
 * La pagina generata contiene: banner (icona/emoji, titolo, sottotitolo
 * categoria, colore), una sezione informativa con coordinate e un link alla
 * pagina OpenStreetMap. Il campo "store" decide se mostrare il pulsante
 * "Entra nel negozio (3D)" in POICustomPageActivity.
 */
object PoiJsonFactory {

    /** JSON di pagina sintetico per un POI OSM senza pagina dedicata. */
    fun build(osmId: String, name: String, buildingType: String, poiType: String,
              lat: Double, lng: Double): JSONObject {
        val category = categoryOf(buildingType, poiType)
        val emoji = emojiFor(buildingType, poiType, category)
        val subtitle = category.ifBlank { poiType.replaceFirstChar { it.uppercase() } }
        val store = isStoreLike(buildingType, poiType)
        val sections = JSONArray()
        sections.put(JSONObject().apply {
            put("type", "text")
            put("title", "Informazioni")
            put("content", "${poiType.replaceFirstChar { it.uppercase() }} · %.6f, %.6f".format(lat, lng))
        })
        val osmType = osmId.removePrefix("osm:").substringBefore(":")
        val ref = osmId.removePrefix("osm:").substringAfter(":", "")
        sections.put(JSONObject().apply {
            put("type", "link")
            put("title", "Vedi su OpenStreetMap")
            put("emoji", "🗺️")
            put("url", "https://www.openstreetmap.org/$osmType/$ref")
        })
        return JSONObject().apply {
            put("store", store)
            put("banner", JSONObject().apply {
                put("icon", emoji)
                put("title", name)
                put("subtitle", subtitle)
                put("color", colorFor(category))
            })
            put("sections", sections)
        }
    }

    /** Etichetta categoria Esplora del POI ("" se non riconosciuto). */
    fun categoryOf(buildingType: String, poiType: String): String {
        val mgr = PoiSearchManager()
        val sr = PoiSearchManager.SearchResult(
            "", "", 0.0, 0.0, buildingType, poiType, "", "", "", "", ""
        )
        return if (mgr.isStore(sr)) mgr.categoryOf(sr).label else ""
    }

    fun emojiFor(buildingType: String, poiType: String, category: String = ""): String {
        if (category.isNotBlank()) {
            for (cat in PoiSearchManager.STORE_CATEGORIES) {
                if (cat.label == category && cat.keywords.isNotEmpty()) return cat.emoji
            }
        }
        val t = "${buildingType} ${poiType}".lowercase(Locale.ROOT)
        return when {
            t.contains("fountain") || t.contains("fontana") || t.contains("spring") -> "⛲"
            t.contains("park") || t.contains("parco") || t.contains("garden") || t.contains("playground") -> "🌳"
            t.contains("school") || t.contains("scuola") || t.contains("kindergarten") || t.contains("university") -> "🎓"
            t.contains("hospital") || t.contains("ospedale") || t.contains("pharmacy") || t.contains("farmacia") -> "💊"
            t.contains("hotel") || t.contains("resort") || t.contains("lodging") || t.contains("bed_and_breakfast") -> "🏨"
            t.contains("gym") || t.contains("palestra") || t.contains("fitness") -> "💪"
            t.contains("museum") || t.contains("museo") || t.contains("church") || t.contains("library") -> "🏛️"
            t.contains("supermarket") || t.contains("supermercato") || t.contains("hyper") || t.contains("mall") -> "🛒"
            t.contains("tobacco") || t.contains("tabacchi") || t.contains("kiosk") || t.contains("edicola") -> "🛍️"
            t.contains("butcher") || t.contains("macelleria") || t.contains("wholesale") || t.contains("ingrosso") -> "🏪"
            t.contains("clothing") || t.contains("apparel") || t.contains("fashion") || t.contains("shoes") -> "👕"
            t.contains("beauty") || t.contains("bellezza") || t.contains("hairdresser") || t.contains("cosmetics") -> "💇"
            t.contains("electronics") || t.contains("elettronica") -> "💻"
            t.contains("hardware") || t.contains("ferramenta") || t.contains("bookstore") || t.contains("libreria") -> "📕"
            t.contains("gas_station") || t.contains("fuel") || t.contains("benzinaio") || t.contains("gas") -> "⛽"
            t.contains("automotive") || t.contains("autofficina") || t.contains("car_repair") || t.contains("car") -> "🚗"
            t.contains("sport") || t.contains("sports_centre") -> "⚽"
            t.contains("cinema") || t.contains("theatre") || t.contains("nightclub") || t.contains("entertainment") -> "🎬"
            t.contains("pet") || t.contains("animali") -> "🐾"
            t.contains("laundry") || t.contains("lavanderia") -> "🧺"
            t.contains("travel") || t.contains("viaggi") || t.contains("travel_agency") -> "✈️"
            t.contains("restaurant") || t.contains("ristorante") || t.contains("pizzeria") || t.contains("fast_food") -> "🍝"
            t.contains("cafe") || t.contains("bar") || t.contains("coffee") || t.contains("pub") -> "☕"
            else -> "📍"
        }
    }

    private fun colorFor(category: String): String = when (category) {
        "Ristoranti" -> "#D84315"
        "Bar & Caffè" -> "#8D6E63"
        "Supermercati" -> "#2E7D32"
        "Negozi & Tabacchi" -> "#455A64"
        "Gym & Fitness" -> "#00695C"
        "Musei & Cultura" -> "#6A1B9A"
        "Parchi & Natura" -> "#33691E"
        "Scuole & Istruzione" -> "#1565C0"
        "Farmacie & Salute" -> "#00838F"
        "Alloggi" -> "#6A1B9A"
        "Servizi & Auto" -> "#455A64"
        else -> "#37474F"
    }

    private fun isStoreLike(buildingType: String, poiType: String): Boolean {
        val t = "${buildingType} ${poiType}".lowercase(Locale.ROOT)
        return buildingType == "shop" || listOf(
            "restaurant", "cafe", "bar", "fast_food", "pizzeria", "trattoria", "osteria",
            "supermarket", "supermercato", "hypermarket", "mall", "kiosk", "tobacco",
            "tabacchi", "edicola", "newsagent", "bakery", "pharmacy", "chemist", "farmacia",
            "convenience", "grocery", "pub", "bistro", "gelateria", "clothing", "apparel",
            "books", "bookstore", "shoes", "optician", "electronics", "elettronica",
            "hardware", "ferramenta", "beauty", "bellezza", "cosmetics", "pet", "animali",
            "hotel", "lodging", "resort", "bed_and_breakfast", "gas_station", "fuel",
            "benzinaio", "gas", "automotive", "autofficina", "car_repair", "car",
            "laundry", "lavanderia", "travel", "viaggi", "travel_agency",
            "butcher", "macelleria", "wholesale", "ingrosso"
        ).any { t.contains(it) }
    }
}
