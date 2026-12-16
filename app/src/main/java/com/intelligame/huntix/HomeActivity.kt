// Copyright (c) 2026 Huntix. All rights reserved.
// Original code by Pasquale Lembo. Unauthorized redistribution prohibited.

package com.intelligame.huntix

import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.view.Gravity
import android.view.ViewGroup
import android.webkit.ConsoleMessage
import android.webkit.WebChromeClient
import android.webkit.WebView
import android.widget.*
import android.widget.FrameLayout
import androidx.cardview.widget.CardView
import com.intelligame.huntix.gamification.LiveEventManager
import com.intelligame.huntix.gamification.SpecialEventManager
import com.intelligame.huntix.gamification.DailyEventManager
import com.intelligame.huntix.gamification.DailyEventRegistry
import com.intelligame.huntix.gamification.CitySkillManager
import com.intelligame.huntix.ui.*
import com.intelligame.huntix.billing.VipManager
import com.intelligame.huntix.managers.SavedManager
import com.intelligame.huntix.managers.DistanceTracker
import com.intelligame.huntix.managers.PoiSearchManager
import com.intelligame.huntix.managers.GlobalAreas
import android.widget.Toast
import android.Manifest
import android.content.pm.PackageManager
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import com.intelligame.huntix.managers.CustomPageRegistry
import com.intelligame.huntix.managers.OsmPoiRepository
import com.intelligame.huntix.manager.OutdoorManager
import com.intelligame.huntix.bridge.Bridge
import com.intelligame.huntix.bridge.BridgeActivity
import com.intelligame.huntix.reallife.OsmClient
import io.sentry.Sentry

/**
 * Home Page — Stile Brawl Stars
 * - Header compatto risorse (XP, MVC, Gemme)
 * - Avatar prominente al centro
 * - Griglia 2x2 modalita di gioco
 * - Quick access row (Missioni, Shop, Squadra)
 * - Banner eventi live
 */
class HomeActivity : BaseNavActivity() {

    private val RC_LOCATION = 101
    private lateinit var homeSearchPanel: PoiSearchPanel
    private var lastSyncMs = 0L
    private var displayedCharacterId: String? = null
    private var homeEggIcon: TextView? = null
    private var homeEggDetails: TextView? = null

    override fun activeTab() = "Home"

    override fun onResume() {
        super.onResume()
        val selectedCharacterId = PlayerCharacterAssets.selectedId(
            this,
            PlayerProfileManager.myProfile?.cityCharacterId
        )
        if (displayedCharacterId != null && displayedCharacterId != selectedCharacterId) {
            recreate()
            return
        }
        updateHomeEggShowcase()
        try {
            val now = System.currentTimeMillis()
            if (now - lastSyncMs >= RESUME_SYNC_INTERVAL_MS) {
                lastSyncMs = now
                SavedManager.accrueInstallRewards(this)
                SavedManager.accrueMiningRewards(this)
            }
            // Start distance tracking for termocullas
            if (!DistanceTracker.isListening(this)) {
                DistanceTracker.startListening(this) { /* handled internally */ }
            }
            loadHomeNearby()
        } catch (e: Exception) { Sentry.captureException(e) }
    }

    override fun onPause() {
        super.onPause()
        try { DistanceTracker.stopListening(this) } catch (_: Exception) {}
    }

    /** Carica i locali vicini sul pannello Home (richiede eventuale permesso GPS). */
    private fun loadHomeNearby() {
        if (!::homeSearchPanel.isInitialized) return
        val granted = ContextCompat.checkSelfPermission(
            this, Manifest.permission.ACCESS_FINE_LOCATION
        ) == PackageManager.PERMISSION_GRANTED
        if (!granted) {
            homeSearchPanel.showPermissionHint()
            return
        }
        homeSearchPanel.loadNearby()
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == RC_LOCATION && grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
            homeSearchPanel.loadNearby()
        }
    }

    /** Apertura locale: pagina personalizzata / web / OSM (stesso comportamento di Esplora). */
    private fun openPoiPage(r: PoiSearchManager.SearchResult) {
        val res = CustomPageRegistry.resolve(r.id)
        val url = res?.url
        when (res?.pageType) {
            "custom" -> startActivity(Intent(this, POICustomPageActivity::class.java).apply {
                putExtra(POICustomPageActivity.EXTRA_JSON_URL, url)
                putExtra(POICustomPageActivity.EXTRA_POI_NAME, r.name)
                putExtra(POICustomPageActivity.EXTRA_POI_TYPE, r.category)
            })
            "web" -> startActivity(Intent(this, POIWebViewActivity::class.java).apply {
                putExtra(POIWebViewActivity.EXTRA_URL, url)
                putExtra(POIWebViewActivity.EXTRA_TITLE, r.name)
            })
            else -> {
                val osmUrl = "https://www.openstreetmap.org/?mlat=${r.lat}&mlon=${r.lng}#map=18/${r.lat}/${r.lng}"
                startActivity(Intent(this, POIWebViewActivity::class.java).apply {
                    putExtra(POIWebViewActivity.EXTRA_URL, osmUrl)
                    putExtra(POIWebViewActivity.EXTRA_TITLE, r.name)
                })
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        try {
            GameProgressSync.restoreProgress(this) { restored ->
                if (restored && !isFinishing && !isDestroyed) {
                    try { Toast.makeText(this, "☁️ Progresso ripristinato!", Toast.LENGTH_SHORT).show() } catch (_: Exception) {}
                }
            }
        } catch (e: Exception) { Sentry.captureException(e) }

        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.parseColor("#0D0620"))
        }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(14), dp(8), dp(14), dp(16))
        }
        scroll.addView(root)

        val profile = PlayerProfileManager.myProfile

        // ═══ 1. HEADER RISORSE (compatto, orizzontale) ═══
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(4), dp(4), dp(4), dp(4))
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(8) }
        }
        header.addView(resourceChip("\u26A1", "Lv.${profile?.level ?: 1}", "#A78BFA"))
        header.addView(spacer())
        try {
            val mvcText = profile?.let { HatchedEgg.formatMvc(SavedManager.getMvcBalance(this)) } ?: "0"
            header.addView(resourceChip("\u26CF\uFE0F", "$mvcText MVC", "#00FF88"))
        } catch (_: Exception) {
            header.addView(resourceChip("\u26CF\uFE0F", "0 MVC", "#00FF88"))
        }
        header.addView(spacer())
        header.addView(resourceChip("\uD83D\uDC8E", "${profile?.gems ?: 0}", "#00BCD4"))
        root.addView(header)

        // ═══ 2. AVATAR AREA (prominente) ═══
        val avatarCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(16), dp(16), dp(16), dp(16))
            background = GradientDrawable(GradientDrawable.Orientation.TL_BR,
                intArrayOf(Color.parseColor("#1A0A33"), Color.parseColor("#0D0620"))
            ).apply { cornerRadius = dp(16).toFloat() }
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(12) }
            isClickable = true; isFocusable = true
            setOnClickListener { startActivity(Intent(this@HomeActivity, AvatarWardrobeActivity::class.java)) }
        }
        // Same selected 3D character used by MiCittà.
        val characterId = PlayerCharacterAssets.selectedId(this, profile?.cityCharacterId)
        displayedCharacterId = characterId
        val glbPath = PlayerCharacterAssets.modelPath(characterId)
        val cameraDistance = PlayerCharacterAssets.previewCameraDistance(characterId)
        avatarCard.addView(WebView(this).apply {
            layoutParams = LinearLayout.LayoutParams(LP_MW, dp(220)).apply { gravity = Gravity.CENTER }
            settings.apply {
                javaScriptEnabled = true; domStorageEnabled = true
                allowFileAccess = false
                allowContentAccess = false
            }
            setBackgroundColor(Color.TRANSPARENT)
            AvatarAssetWebView.configure(this, this@HomeActivity)
            webChromeClient = object : WebChromeClient() {
                override fun onConsoleMessage(consoleMessage: ConsoleMessage): Boolean {
                    AppLog.w("HomeAvatar", consoleMessage.message())
                    return true
                }
            }
            // Stesso caricamento del Guardaroba (che su device funziona): niente
            // timeout/fallback aggressivo che dopo 12s nasconde il modello.
            loadDataWithBaseURL(
                AvatarAssetWebView.BASE_URL,
                """<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width,initial-scale=1.0">
<script type="module" src="model-viewer/model-viewer.min.js"></script>
<style>*{margin:0;padding:0}html,body{width:100%;height:100%;background:transparent;overflow:hidden}
model-viewer{width:100%;height:100%;background:transparent;--poster-color:transparent}
model-viewer::part(default-progress-bar){display:none}</style>
</head><body>
<model-viewer src="$glbPath" alt="Character" camera-controls auto-rotate camera-orbit="0deg 75deg $cameraDistance" min-camera-orbit="auto auto 1.5m" max-camera-orbit="auto auto 6m" field-of-view="30deg" autoplay shadow-intensity="1" exposure="1.2" environment-image="neutral" style="width:100%;height:100%;"></model-viewer>
</body></html>""".trimIndent(),
                "text/html", "UTF-8", null
            )
        })
        // Player name
        avatarCard.addView(TextView(this).apply {
            text = profile?.name ?: "Giocatore"; textSize = 20f
            setTextColor(Color.WHITE); gravity = Gravity.CENTER
            typeface = Typeface.create("sans-serif-black", Typeface.BOLD)
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.topMargin = dp(6) }
        })
        // Title + Level
        avatarCard.addView(TextView(this).apply {
            text = "${profile?.title ?: "Novizio"}  \u00B7  Livello ${profile?.level ?: 1}"
            textSize = 12f; setTextColor(Color.parseColor("#A78BFA")); gravity = Gravity.CENTER
        })
        // XP Bar
        val xpTrack = FrameLayout(this).apply {
            layoutParams = LinearLayout.LayoutParams(dp(200), dp(8)).apply { gravity = Gravity.CENTER; topMargin = dp(8) }
            background = GradientDrawable().apply { cornerRadius = dp(4).toFloat(); setColor(Color.parseColor("#2A1A4A")) }
        }
        val xpPct = profile?.levelProgressPercent?.coerceIn(0, 100) ?: 35
        val xpFill = android.view.View(this).apply {
            layoutParams = FrameLayout.LayoutParams(0, dp(8))
            background = GradientDrawable().apply { cornerRadius = dp(4).toFloat(); setColor(Color.parseColor("#A78BFA")) }
            tag = xpPct
        }
        xpTrack.addView(xpFill)
        xpTrack.post { xpFill.layoutParams = FrameLayout.LayoutParams((xpTrack.width * ((xpFill.tag as? Int) ?: 35) / 100), dp(8)) }
        avatarCard.addView(xpTrack)
        avatarCard.addView(TextView(this).apply {
            text = "${profile?.xpProgressInLevel ?: 0}/${profile?.xpNeededForNextLevel ?: 100} XP"
            textSize = 9f; setTextColor(Color.parseColor("#6B5B95")); gravity = Gravity.CENTER
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.topMargin = dp(2) }
        })
        root.addView(avatarCard)

        // ═══ SELETTORE PERSONAGGIO (la lista in PlayerProfileTabs resta) ═══
        // Scegli il tuo avatar: Remy + i 4 personaggi Kenney disponibili.
        val charRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_HORIZONTAL
            setPadding(dp(8), dp(4), dp(8), dp(4))
        }
        val currentChar = PlayerCharacterAssets.selectedId(this, profile?.cityCharacterId)
        val charOptions = listOf(
            "remy" to "\uD83D\uDC40 Remy",
            "humanMaleA" to "\uD83E\uDD65\u200D\u2642\uFE0F Uomo",
            "humanFemaleA" to "\uD83E\uDD65\u200D\u2640\uFE0F Donna",
            "zombieMaleA" to "\uD83E\uDD5F\u200D\u2642\uFE0F Zombie M",
            "zombieFemaleA" to "\uD83E\uDD5F\u200D\u2640\uFE0F Zombie F"
        )
        for ((id, label) in charOptions) {
            val selected = id == currentChar
            val b = Button(this).apply {
                text = label
                textSize = 10f
                setTextColor(if (selected) Color.BLACK else Color.WHITE)
                typeface = Typeface.create("sans-serif-medium", Typeface.BOLD)
                background = GradientDrawable().apply {
                    cornerRadius = dp(14).toFloat()
                    setColor(if (selected) Color.parseColor("#00E5FF") else Color.parseColor("#1A1A3E"))
                    setStroke(1, if (selected) Color.parseColor("#00E5FF") else Color.parseColor("#334466"))
                }
                layoutParams = LinearLayout.LayoutParams(dp(64), dp(36)).also { it.marginEnd = dp(4) }
                setOnClickListener {
                    // Seleziona l'avatar e ricostruisce la Home con il nuovo modello.
                    val prof = PlayerProfileManager.myProfile
                    if (prof == null) return@setOnClickListener
                    PlayerProfileManager.updateCityCharacter(id, this@HomeActivity,
                        onComplete = { },
                        onError = { })
                    recreate()
                }
            }
            charRow.addView(b)
        }
        root.addView(charRow)
        root.addView(createHomeEggShowcase())

        // ═══ 3. LIVE EVENT BANNER ═══
        var bannersShown = 0
        try {
            if (bannersShown < 2) {
                bannersShown++
                val activeEvents = LiveEventManager.getActiveEvents()
                val evtText = if (activeEvents.isNotEmpty()) "\uD83D\uDD34  LIVE: ${activeEvents.first().title}" else "\uD83D\uDD34  LIVE: Uova Misteriose \u2014 Doppio XP!"
                root.addView(TextView(this).apply {
                text = evtText; textSize = 11f; setTextColor(Color.WHITE); gravity = Gravity.CENTER
                typeface = Typeface.create("sans-serif-medium", Typeface.BOLD)
                background = GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                    intArrayOf(Color.parseColor("#E91E63"), Color.parseColor("#FF6EC7"))
                ).apply { cornerRadius = dp(8).toFloat() }
                setPadding(dp(12), dp(8), dp(12), dp(8))
                layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(12) }
                    if (activeEvents.isNotEmpty()) setOnClickListener { startActivity(Intent(this@HomeActivity, EventsActivity::class.java)) }
                })
            }
        } catch (e: Exception) { Sentry.captureException(e) }

        // ═══ 3b. SPECIAL EVENT BANNER ═══
        try {
            if (bannersShown < 2 && SpecialEventManager.hasActiveEvent()) {
                bannersShown++
                val activeEvent = SpecialEventManager.getActiveSpecialEvent()
                if (activeEvent != null) {
                    val eventCard = LinearLayout(this).apply {
                        orientation = LinearLayout.HORIZONTAL
                        gravity = Gravity.CENTER_VERTICAL
                        background = GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                            intArrayOf(Color.parseColor("#C62828"), Color.parseColor("#1B5E20"))
                        ).apply { cornerRadius = dp(12).toFloat() }
                        setPadding(dp(14), dp(10), dp(14), dp(10))
                        layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also {
                            it.bottomMargin = dp(12)
                        }
                        isClickable = true; isFocusable = true
                        setOnClickListener {
                            startActivity(Intent(this@HomeActivity, EventsActivity::class.java))
                        }
                    }

                    eventCard.addView(TextView(this).apply {
                        text = "\uD83C\uDF84"; textSize = 28f
                        layoutParams = LinearLayout.LayoutParams(dp(40), LP_WW)
                    })

                    val eventCol = LinearLayout(this).apply {
                        orientation = LinearLayout.VERTICAL
                        layoutParams = LinearLayout.LayoutParams(0, LP_WW, 1f).also {
                            it.marginStart = dp(8)
                        }
                    }
                    eventCol.addView(TextView(this).apply {
                        text = "Caccia dell'Elfo"
                        textSize = 15f; setTextColor(Color.WHITE)
                        typeface = Typeface.create("sans-serif-black", Typeface.BOLD)
                    })
                    eventCol.addView(TextView(this).apply {
                        text = "Trova il regalo nascosto! \uD83D\uDD0D"
                        textSize = 11f; setTextColor(Color.argb(200, 255, 255, 255))
                    })
                    eventCard.addView(eventCol)

                    eventCard.addView(TextView(this).apply {
                        text = "\u2192"; textSize = 18f; setTextColor(Color.WHITE)
                    })

                    root.addView(eventCard)
                }
            }
        } catch (e: Exception) { Sentry.captureException(e) }

        // ═══ 3c. DAILY EVENT BANNER ═══
        try {
            if (bannersShown < 2 && DailyEventManager.shouldShowDailyEventBanner()) {
                bannersShown++
                val dailyEvent = DailyEventRegistry.getTodayEvent()
                if (dailyEvent != null) {
                    val isActive = DailyEventManager.isWithinEventWindow(dailyEvent)
                    val minsLeft = DailyEventManager.minutesLeftInEvent()
                    val minsUntil = DailyEventManager.minutesUntilEvent()

                    val subtitle = when {
                        isActive -> "Attivo ora! Mancano $minsLeft min"
                        minsUntil in 0..30 -> "Inizia tra $minsUntil min!"
                        else -> "Oggi alle ${dailyEvent.startHour}:${String.format("%02d", dailyEvent.startMinute)}"
                    }

                    val dailyCard = LinearLayout(this).apply {
                        orientation = LinearLayout.HORIZONTAL
                        gravity = Gravity.CENTER_VERTICAL
                        background = GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                            intArrayOf(dailyEvent.colorInt, dailyEvent.colorInt / 2)
                        ).apply { cornerRadius = dp(12).toFloat() }
                        setPadding(dp(14), dp(10), dp(14), dp(10))
                        layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also {
                            it.bottomMargin = dp(12)
                        }
                        isClickable = true; isFocusable = true
                        setOnClickListener {
                            startActivity(Intent(this@HomeActivity, EventsActivity::class.java))
                        }
                    }

                    dailyCard.addView(TextView(this).apply {
                        text = dailyEvent.emoji; textSize = 28f
                        layoutParams = LinearLayout.LayoutParams(dp(40), LP_WW)
                    })

                    val dailyCol = LinearLayout(this).apply {
                        orientation = LinearLayout.VERTICAL
                        layoutParams = LinearLayout.LayoutParams(0, LP_WW, 1f).also {
                            it.marginStart = dp(8)
                        }
                    }
                    dailyCol.addView(TextView(this).apply {
                        text = dailyEvent.title
                        textSize = 15f; setTextColor(Color.WHITE)
                        typeface = Typeface.create("sans-serif-black", Typeface.BOLD)
                    })
                    dailyCol.addView(TextView(this).apply {
                        text = subtitle
                        textSize = 11f; setTextColor(Color.argb(200, 255, 255, 255))
                    })
                    dailyCard.addView(dailyCol)

                    dailyCard.addView(TextView(this).apply {
                        text = "\u2192"; textSize = 18f; setTextColor(Color.WHITE)
                    })

                    root.addView(dailyCard)
                }
            }
        } catch (e: Exception) { Sentry.captureException(e) }

        val grid = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(10) }
        }
        // Row 1
        val row1 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(8) }
        }
        row1.addView(gameTile("\uD83C\uDFE0", "INDOOR", "Nascondi e cerca", "#3F51B5", "#1A237E") { startActivity(Intent(this, IndoorModeSelectionActivity::class.java)) })
        row1.addView(spacerH(dp(8)))
        row1.addView(gameTile("\uD83C\uDFAE", "MINIGIOCHI", "${MiniGamesHubActivity.NORMAL_COUNT} + ${MiniGamesHubActivity.AR_COUNT} AR", "#FF6F00", "#E65100") { startActivity(Intent(this, MiniGamesHubActivity::class.java)) })
        grid.addView(row1)
        // Row 2
        val row2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW)
        }
        row2.addView(gameTile("\uD83E\uDD5A", "UOVA", "Termoculle e schiusa", "#9C27B0", "#4A148C") { startActivity(Intent(this, HatchingActivity::class.java)) })
        row2.addView(spacerH(dp(8)))
        row2.addView(gameTile("\uD83C\uDFDF\uFE0F", "RAID", "Boss battles", "#D32F2F", "#B71C1C") { startActivity(Intent(this, RaidBattleActivity::class.java)) })
        grid.addView(row2)
        root.addView(grid)

        // ═══ 5. QUICK ACCESS ROW ═══
        val quickRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(8) }
        }
        quickRow.addView(quickChip("\uD83D\uDCD3", "Codex", "#00E5FF") { startActivity(Intent(this, CodexActivity::class.java)) })
        quickRow.addView(spacerH(dp(6)))
        quickRow.addView(quickChip("\uD83D\uDDD3\uFE0F", "Streak", "#FFD700") { startActivity(Intent(this, DailyStreakActivity::class.java)) })
        quickRow.addView(spacerH(dp(6)))
        quickRow.addView(quickChip("\uD83D\uDCCB", "Missioni", "#00E5FF") { startActivity(Intent(this, ResearchTaskActivity::class.java)) })
        quickRow.addView(spacerH(dp(6)))
        root.addView(quickRow)

        val quickRow2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(8) }
        }
        quickRow2.addView(quickChip("\uD83C\uDFEA", "Negozio", "#E65100") { startActivity(Intent(this, ShopActivity::class.java)) })
        quickRow2.addView(spacerH(dp(6)))
        quickRow2.addView(quickChip("\uD83D\uDC65", "Squadra", "#6A1B9A") { startActivity(Intent(this, TeamActivity::class.java)) })
        quickRow2.addView(spacerH(dp(6)))
        quickRow2.addView(quickChip("\uD83C\uDFC6", "Classifica", "#FF3366") { startActivity(Intent(this, GamifiedLeaderboardActivity::class.java)) })
        quickRow2.addView(spacerH(dp(6)))
        val miacittaChip = quickChip("\uD83C\uDFD9\uFE0F", "Life", "#7E57C2") {
            launchMiacittaWithLoading()
        }
        miacittaChip.setOnLongClickListener {
            launchMiacittaDebugChooser()
            true
        }
        quickRow2.addView(miacittaChip)
        quickRow2.addView(spacerH(dp(6)))
        quickRow2.addView(quickChip("\uD83D\uDCBE", "Offline", "#2E7D32") {
            startActivity(Intent(this, OfflinePacksActivity::class.java))
        })
        quickRow2.addView(spacerH(dp(6)))
        quickRow2.addView(quickChip("\u2699\uFE0F", "Impost.", "#666666") { startActivity(Intent(this, SettingsActivity::class.java)) })
        root.addView(quickRow2)

        // ═══ AREE GLOBALI: il mondo intero, non solo MiCittà ═══
        // Inventario e abilità restano raggiungibili da Home, dal menu Altro,
        // dalla partita AR e dal menu di MiCittà. Le card mostrano i riepiloghi
        // condivisi: MiCittà è una parte del tutto (Mandato §13).
        val globalRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(8) }
        }
        val globalSummary = GlobalAreas.snapshot(this)
        globalRow.addView(gameTile("\uD83D\uDCE6", "AREA INVENTARIO",
            "${globalSummary.optInt("inventario")} azioni · uova ovunque",
            "#6A1B9A", "#4A148C") {
            GlobalAreas.openInventory(this@HomeActivity)
        })
        globalRow.addView(spacerH(dp(8)))
        globalRow.addView(gameTile("⚡", "AREA ABILITÀ",
            "${CitySkillManager.points(this)} punti · mestieri Lv.0",
            "#FF6F00", "#E65100") {
            GlobalAreas.openSkills(this@HomeActivity)
        })
        root.addView(globalRow)

        // ═══ RICERCA LOCALI VICINI AL GPS (Overpass) ═══
        // Trova i locali intorno alla posizione corrente (negozi, bar, ristoranti,
        // gym, musei…) anche dove huntix-poi è sparso (es. Foggia). Ogni locale
        // apre la sua pagina personalizzata se presente nel CustomPageRegistry.
        homeSearchPanel = PoiSearchPanel(this).apply {
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also { it.bottomMargin = dp(8) }
            enableNearbyMode()
            nearbyLoader = { lat, lng, r, cb ->
                OsmPoiRepository.loadNearby(lat, lng, r, applicationContext, cb)
            }
            locationSupplier = { OutdoorManager.get().currentLocation ?: OutdoorManager.lastKnownLocation(applicationContext) }
            requirePermissionCheck = {
                ContextCompat.checkSelfPermission(this@HomeActivity, Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
            }
            onPermissionDeniedTap = {
                ActivityCompat.requestPermissions(this@HomeActivity, arrayOf(Manifest.permission.ACCESS_FINE_LOCATION), RC_LOCATION)
            }
            onOpenPoi = { r -> openPoiPage(r) }
        }
        root.addView(homeSearchPanel)

        // Debug log (hidden but accessible)
        root.addView(TextView(this).apply {
            text = "\uD83D\uDD27 Debug Log"
            textSize = 11f
            setTextColor(Color.parseColor("#444444"))
            setPadding(dp(4), dp(8), dp(4), dp(4))
            isClickable = true; isFocusable = true
            setOnClickListener { startActivity(Intent(this@HomeActivity, com.intelligame.huntix.ui.CityDebugLogActivity::class.java)) }
        })

        setContentView(scroll)
        updateHomeEggShowcase()

        try {
            if (VipManager.claimDailyVipBonus(this)) {
                Toast.makeText(this, "\u2B50 VIP Bonus: +200 MVC!", Toast.LENGTH_SHORT).show()
            }
        } catch (e: Exception) { Sentry.captureException(e) }
    }

    private fun createHomeEggShowcase(): LinearLayout {
        val card = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(14), dp(10), dp(14), dp(10))
            background = GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                intArrayOf(Color.parseColor("#241447"), Color.parseColor("#17102B"))
            ).apply {
                cornerRadius = dp(14).toFloat()
                setStroke(dp(1), Color.parseColor("#A78BFA55"))
            }
            layoutParams = LinearLayout.LayoutParams(LP_MW, LP_WW).also {
                it.bottomMargin = dp(12)
            }
            isClickable = true
            isFocusable = true
            setOnClickListener { showHomeEggPicker() }
        }
        val eggIcon = TextView(this).apply {
            text = "🥚"
            textSize = 30f
            gravity = Gravity.CENTER
            layoutParams = LinearLayout.LayoutParams(dp(44), LP_WW)
        }
        homeEggIcon = eggIcon
        card.addView(eggIcon)

        val details = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LP_WW, 1f).apply {
                marginStart = dp(10)
            }
        }
        details.addView(TextView(this).apply {
            text = "UOVO IN MOSTRA"
            textSize = 10f
            setTextColor(Color.parseColor("#A78BFA"))
            typeface = Typeface.DEFAULT_BOLD
        })
        val eggDetails = TextView(this).apply {
            text = "Caricamento inventario…"
            textSize = 12f
            setTextColor(Color.WHITE)
            maxLines = 2
        }
        homeEggDetails = eggDetails
        details.addView(eggDetails)
        card.addView(details)

        card.addView(TextView(this).apply {
            text = "CAMBIA"
            textSize = 10f
            setTextColor(Color.parseColor("#D8B4FE"))
            typeface = Typeface.DEFAULT_BOLD
            setPadding(dp(8), dp(8), 0, dp(8))
            isClickable = true
            isFocusable = true
            setOnClickListener { showHomeEggPicker() }
        })
        return card
    }

    private fun updateHomeEggShowcase() {
        val details = homeEggDetails ?: return
        val eggs = EggInventoryManager.getInventory(this)
        val prefs = getSharedPreferences(HOME_EGG_PREFS, MODE_PRIVATE)
        val savedId = prefs.getString(HOME_EGG_ID, null)
        val selected = eggs.firstOrNull { it.istanzaId == savedId } ?: eggs.firstOrNull()
        if (selected == null) {
            prefs.edit().remove(HOME_EGG_ID).apply()
            homeEggIcon?.text = "🥚"
            details.text = "Nessun uovo in inventario · catturane uno"
            return
        }
        if (selected.istanzaId != savedId) {
            prefs.edit().putString(HOME_EGG_ID, selected.istanzaId).apply()
        }
        homeEggIcon?.text = "🥚"
        val name = selected.fantasyName.ifBlank { selected.rarity.displayName }
        details.text = "$name · ${selected.rarity.displayName} · Forza ${selected.power}"
    }

    private fun showHomeEggPicker() {
        val eggs = EggInventoryManager.getInventory(this)
        if (eggs.isEmpty()) {
            android.app.AlertDialog.Builder(this)
                .setTitle("Nessun uovo da mostrare")
                .setMessage("Cattura un uovo per esporlo nella Home.")
                .setPositiveButton("Apri inventario") { _, _ ->
                    startActivity(Intent(this, EggCollectionActivity::class.java))
                }
                .setNegativeButton("Chiudi", null)
                .show()
            return
        }
        val labels = eggs.map { egg ->
            "🥚 ${egg.fantasyName.ifBlank { egg.rarity.displayName }} · ${egg.rarity.displayName}"
        }.toTypedArray()
        val selectedId = getSharedPreferences(HOME_EGG_PREFS, MODE_PRIVATE)
            .getString(HOME_EGG_ID, null)
        val checkedIndex = eggs.indexOfFirst { it.istanzaId == selectedId }.coerceAtLeast(0)
        android.app.AlertDialog.Builder(this)
            .setTitle("Scegli l'uovo da mostrare")
            .setSingleChoiceItems(labels, checkedIndex) { dialog, index ->
                eggs.getOrNull(index)?.let { selected ->
                    getSharedPreferences(HOME_EGG_PREFS, MODE_PRIVATE)
                        .edit().putString(HOME_EGG_ID, selected.istanzaId).apply()
                    updateHomeEggShowcase()
                }
                dialog.dismiss()
            }
            .setNegativeButton("Annulla", null)
            .show()
    }

    // ─── Game Tile (2x2 grid) ────────────────────────────────────

    private fun gameTile(emoji: String, title: String, subtitle: String, c1: String, c2: String, onClick: () -> Unit): CardView {
        val card = CardView(this).apply {
            radius = dp(14).toFloat(); cardElevation = dp(4).toFloat()
            layoutParams = LinearLayout.LayoutParams(0, dp(110), 1f)
        }
        val inner = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER
            background = GradientDrawable(GradientDrawable.Orientation.TL_BR,
                intArrayOf(Color.parseColor(c1), Color.parseColor(c2))
            )
            setPadding(dp(10), dp(12), dp(10), dp(12))
            isClickable = true; isFocusable = true
            setOnClickListener { onClick() }
        }
        inner.addView(TextView(this).apply { text = emoji; textSize = 28f; gravity = Gravity.CENTER })
        inner.addView(TextView(this).apply {
            text = title; textSize = 13f; setTextColor(Color.WHITE); gravity = Gravity.CENTER
            typeface = Typeface.create("sans-serif-black", Typeface.BOLD)
            layoutParams = LinearLayout.LayoutParams(LP_WW, LP_WW).also { it.topMargin = dp(4) }
        })
        inner.addView(TextView(this).apply {
            text = subtitle; textSize = 11f; setTextColor(Color.argb(180, 255, 255, 255)); gravity = Gravity.CENTER
            layoutParams = LinearLayout.LayoutParams(LP_WW, LP_WW).also { it.topMargin = dp(2) }
        })
        card.addView(inner); return card
    }

    // ─── Quick Chip (bottom row) ─────────────────────────────────

    private fun quickChip(emoji: String, label: String, colorHex: String, onClick: () -> Unit): LinearLayout {
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER
            background = GradientDrawable().apply { cornerRadius = dp(12).toFloat(); setColor(Color.parseColor(colorHex)) }
            setPadding(dp(4), dp(10), dp(4), dp(10))
            layoutParams = LinearLayout.LayoutParams(0, LP_WW, 1f)
            isClickable = true; isFocusable = true
            setOnClickListener { onClick() }
            addView(TextView(this@HomeActivity).apply { text = emoji; textSize = 18f; gravity = Gravity.CENTER })
            addView(TextView(this@HomeActivity).apply {
                text = label; textSize = 11f; setTextColor(Color.WHITE); gravity = Gravity.CENTER
                typeface = Typeface.DEFAULT_BOLD
            })
        }
    }

    // ─── Resource Chip (header) ──────────────────────────────────

    private fun resourceChip(emoji: String, value: String, colorHex: String): LinearLayout {
        return LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
            background = GradientDrawable().apply {
                cornerRadius = dp(12).toFloat()
                setColor(Color.parseColor("#1A1030"))
                setStroke(dp(1), Color.parseColor(colorHex + "44"))
            }
            setPadding(dp(8), dp(4), dp(10), dp(4))
            addView(TextView(this@HomeActivity).apply { text = emoji; textSize = 12f })
            addView(TextView(this@HomeActivity).apply {
                text = value; textSize = 11f; setTextColor(Color.parseColor(colorHex))
                typeface = Typeface.DEFAULT_BOLD; setPadding(dp(4), 0, 0, 0)
            })
        }
    }

    // ─── Helpers ─────────────────────────────────────────────────

    private fun spacer() = android.view.View(this).apply {
        layoutParams = LinearLayout.LayoutParams(0, 1, 1f)
    }
    private fun spacerH(w: Int) = android.view.View(this).apply {
        layoutParams = LinearLayout.LayoutParams(w, 1)
    }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()

    // ═══ Avvio Miacitta con pre-caricamento tile (barra di loading) ═══

    /** Serve per evitare doppia apertura dell'overlay di caricamento. */
    private var miacittaLoading = false

    /**
     * Prima di lanciare l'Activity Unity di Miacitta scarica in background le
     * tile della ZONA 3x3 attorno alla posizione di spawn (se non in cache),
     * mostrando una barra di avanzamento. Cosi' la maggior parte dei chunk e'
     * gia' su disco quando Unity parte: l'attesa residua (build dei chunk in
     * Unity) e' coperta dall'overlay di caricamento che BridgeActivity mostra
     * finché Unity non segnala i chunk pronti (CityReady).
     */
    private fun launchMiacittaWithLoading() {
        AppLog.risorse(this, "pre-miacitta")
        if (miacittaLoading) return
        miacittaLoading = true

        // Avvio standard (nuovo): niente selezione via.
        // - Primo avvio: casa iniziale (camera da letto), coordinate fisse.
        // - Avvii successivi: ultima posizione salvata.
        val last = com.intelligame.huntix.bridge.WorldPosCloud.lastPosition(this)
        val hasLast = com.intelligame.huntix.bridge.WorldPosCloud.hasLastPosition(this) && last != null
        val (mode, name, lat, lng) = if (hasLast) {
            Quad("last", "Ultima posizione", last!!.first, last.second)
        } else {
            // Casa iniziale: Via Silvio Pellico 53, Foggia (stanza/landmark).
            Quad("home", "Casa iniziale", 41.45631, 15.53770)
        }
        // Persisti spawn per Bridge/GameActivity (leggono world_game_prefs).
        getSharedPreferences("world_game_prefs", android.content.Context.MODE_PRIVATE)
            .edit()
            .putFloat("spawnLat", lat.toFloat())
            .putFloat("spawnLng", lng.toFloat())
            .apply()
        runMiacittaPreload(mode, name, lat, lng)
    }

    /** Debug/admin: vecchio selettore spawn (non usato nell'avvio normale). */
    private fun launchMiacittaDebugChooser() {
        if (miacittaLoading) return
        miacittaLoading = true
        com.intelligame.huntix.bridge.CitySpawnChooser.show(
            this,
            onChosen = { mode, name, lat, lng ->
                getSharedPreferences("world_game_prefs", android.content.Context.MODE_PRIVATE)
                    .edit()
                    .putFloat("spawnLat", lat.toFloat())
                    .putFloat("spawnLng", lng.toFloat())
                    .apply()
                runMiacittaPreload(mode, name, lat, lng)
            },
            onCanceled = { miacittaLoading = false }
        )
    }

    private data class Quad(val mode: String, val name: String, val lat: Double, val lng: Double)

    /** Prima di lanciare l'Activity Unity di Miacitta scarica in background le
     * tile della ZONA 3x3 attorno alla posizione di spawn scelta, mostrando una
     * barra di avanzamento. Cosi' la maggior parte dei chunk e' gia' su disco
     * quando Unity parte: l'attesa residua (build dei chunk in Unity) e' coperta
     * dall'overlay di caricamento che BridgeActivity mostra finche' Unity non
     * segnala i chunk pronti (CityReady). */
    private fun runMiacittaPreload(
        mode: String, name: String, spawnLat: Double, spawnLng: Double
    ) {
        // CITTA' GIOCO: la ricetta e' offline e il quartiere e' generato a
        // runtime in Unity. Nessuna tile/graph/geo viene scaricata: salta il
        // preload Android e apre subito l'Activity (lo splash di BridgeActivity
        // copre la breve build del quartiere).
        val worldMode = getSharedPreferences("huntix_prefs", android.content.Context.MODE_PRIVATE)
            .getString("world_mode", "real")
        if (worldMode == "fictional") {
            com.intelligame.huntix.AppLog.i("HuntixSync", "Città Gioco: preload tile saltato (nessuna cartografia a runtime)")
            openUnityCity()
            return
        }

        val worldPack = com.intelligame.huntix.bridge.OfflinePackManager
            .packs(this).firstOrNull { it.id == "italia" }
        val cityPack = com.intelligame.huntix.bridge.OfflinePackManager
            .packForLocation(this, spawnLat, spawnLng)
        val wantsWorld = com.intelligame.huntix.bridge.OfflinePackManager.isFlagged(this, "italia")
        val wantsCity = cityPack?.let {
            com.intelligame.huntix.bridge.OfflinePackManager.isFlagged(this, it.id)
        } == true

        if (!wantsWorld && !wantsCity) {
            if (cityPack != null && com.intelligame.huntix.bridge.OfflinePackManager
                    .isDeclined(this, cityPack.id)) {
                AppLog.i("HuntixSync", "Life: online scelto in precedenza per ${cityPack.label}")
                runOnlinePreloadAndOpen(spawnLat, spawnLng)
            } else {
                askOfflineDownload(name, spawnLat, spawnLng, cityPack)
            }
            return
        }

        // Il flag dice cosa l'utente VUOLE; il disco dice cosa c'e' DAVVERO.
        Thread {
            val worldReady = wantsWorld && worldPack?.let {
                com.intelligame.huntix.bridge.OfflinePackManager.isInstalled(this, it)
            } == true
            val cityReady = wantsCity && cityPack?.let {
                com.intelligame.huntix.bridge.OfflinePackManager.isInstalled(this, it)
            } == true
            val ready = worldReady || cityReady
            runOnUiThread {
                if (ready) {
                    AppLog.i("HuntixSync", "Life offline pronta: " +
                        (if (worldReady) "Tutta Italia" else cityPack?.label))
                    openUnityCity()
                } else {
                    askOfflineDownload(name, spawnLat, spawnLng, cityPack)
                }
            }
        }.start()
    }

    private fun openUnityCity() {
        miacittaLoading = false
        Bridge.openUnityActivity(
            this,
            BridgeActivity.MODE_MIACITTA,
            "{\"id\":\"miacitta\",\"name\":\"Life\"}"
        )
    }

    /** Chiede all'utente se scaricare la citta'/mondo oppure giocare online. */
    private fun askOfflineDownload(
        name: String,
        spawnLat: Double,
        spawnLng: Double,
        cityPack: com.intelligame.huntix.bridge.OfflinePackManager.Pack?
    ) {
        val padding = dp(16)
        val box = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(padding, padding, padding, 0)
        }
        box.addView(TextView(this).apply {
            text = "La città selezionata ($name) non è ancora disponibile offline. " +
                "Vuoi scaricarla sul dispositivo o giocare online (server sempre attivo)?"
            textSize = 14f
            setTextColor(Color.WHITE)
        })
        val neverAsk = CheckBox(this).apply {
            text = "Non chiedere più per questa città"
            textSize = 13f
            setTextColor(Color.parseColor("#B9A9D6"))
            isChecked = cityPack?.let {
                com.intelligame.huntix.bridge.OfflinePackManager.isDeclined(this@HomeActivity, it.id)
            } == true
            setPadding(0, dp(10), 0, 0)
        }
        box.addView(neverAsk)

        val dialog = android.app.AlertDialog.Builder(this)
            .setTitle("💾 Mondo offline")
            .setView(box)
            .setCancelable(false)
            .setPositiveButton("Scarica ${cityPack?.label ?: "Tutta Italia"}", null)
            .setNeutralButton("Tutta Italia", null)
            .setNegativeButton("Gioca online", null)
            .create()
        dialog.setOnShowListener {
            dialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).setOnClickListener {
                dialog.dismiss()
                val id = cityPack?.id ?: "italia"
                com.intelligame.huntix.bridge.OfflinePackManager.setFlag(this, id, true)
                val label = cityPack?.label ?: "Tutta Italia"
                downloadOfflineThenOpen(listOf(id), label)
            }
            dialog.getButton(android.app.AlertDialog.BUTTON_NEUTRAL).setOnClickListener {
                dialog.dismiss()
                com.intelligame.huntix.bridge.OfflinePackManager.setFlag(this, "italia", true)
                downloadOfflineThenOpen(listOf("italia"), "Tutta Italia")
            }
            dialog.getButton(android.app.AlertDialog.BUTTON_NEGATIVE).setOnClickListener {
                dialog.dismiss()
                cityPack?.let {
                    com.intelligame.huntix.bridge.OfflinePackManager
                        .markDeclined(this, it.id, neverAsk.isChecked)
                }
                runOnlinePreloadAndOpen(spawnLat, spawnLng)
            }
        }
        dialog.show()
    }

    private fun downloadOfflineThenOpen(ids: List<String>, label: String) {
        runTileDownloadWithSplash("Download $label") { onPhase ->
            com.intelligame.huntix.bridge.OfflinePackManager
                .downloadPacks(this, ids, onPhase)
        }
    }

    private fun runOnlinePreloadAndOpen(spawnLat: Double, spawnLng: Double) {
        runTileDownloadWithSplash("Caricamento città…") { onPhase ->
            com.intelligame.huntix.bridge.CityTilePreloader.preloadSync(
                this, center = Pair(spawnLat, spawnLng), onPhase = onPhase)
        }
    }

    /** Overlay di caricamento comune a preload online e download offline. */
    private fun runTileDownloadWithSplash(
        title: String,
        task: (onPhase: (fase: String, current: Int, total: Int, bytes: Long) -> Unit) -> Boolean
    ) {
        val splash = ImageView(this).apply {
            setImageResource(R.drawable.splashscreen)
            scaleType = ImageView.ScaleType.CENTER_CROP
            layoutParams = FrameLayout.LayoutParams(LP_MW, LinearLayout.LayoutParams.MATCH_PARENT)
        }
        val bar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 100
            progress = 2
            isIndeterminate = false
            layoutParams = LinearLayout.LayoutParams(LP_MW, dp(8))
        }
        val status = TextView(this).apply {
            text = title
            textSize = 13f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER
            setPadding(0, dp(8), 0, 0)
        }
        val bytesText = TextView(this).apply {
            text = ""
            textSize = 12f
            setTextColor(0xFFB0B0B0.toInt())
            gravity = Gravity.CENTER
            setPadding(0, dp(4), 0, 0)
        }
        val scrim = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(24), dp(18), dp(24), dp(16))
            background = GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                intArrayOf(0x00000000.toInt(), 0xCC000000.toInt())
            ).apply { cornerRadius = dp(16).toFloat() }
            addView(bar)
            addView(status)
            addView(bytesText)
        }
        val overlay = FrameLayout(this).apply {
            addView(splash)
            addView(scrim, FrameLayout.LayoutParams(LP_MW, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM))
        }
        val dialog = android.app.Dialog(this)
        dialog.apply {
            setTitle(title)
            setCancelable(false)
            setContentView(overlay)
            window?.let { w ->
                w.setBackgroundDrawable(android.graphics.drawable.ColorDrawable(0))
                w.setLayout(LP_MW, ViewGroup.LayoutParams.MATCH_PARENT)
            }
        }
        dialog.show()

        val startTimeNs = System.nanoTime()
        Thread {
            val ok = try {
                task { phase, current, total, bytes ->
                    runOnUiThread {
                        val perTile = if (total > 0) 100 / total else 100
                        val progress = when (phase) {
                            "cache", "tile" -> ((current - 1) * perTile).coerceIn(2, 100)
                            "graph" -> (((current - 1) * perTile) + perTile / 3).coerceIn(2, 100)
                            "geo" -> (current * perTile).coerceIn(2, 100)
                            "done" -> 100
                            else -> bar.progress
                        }
                        bar.progress = progress
                        status.text = when (phase) {
                            "cache" -> "Tile $current/$total già in cache"
                            "graph" -> "Tile $current/$total: strade…"
                            "geo" -> "Tile $current/$total: edifici (la prima volta richiede qualche minuto)…"
                            "done" -> "Città pronta ✓"
                            else -> "Tile $current/$total"
                        }
                        if (bytes > 0) {
                            val elapsedSec = (System.nanoTime() - startTimeNs) / 1_000_000_000.0
                            val speed = if (elapsedSec > 0.5) bytes / elapsedSec else 0.0
                            val sb = StringBuilder(formatBytes(bytes) + " caricati")
                            if (speed > 0) sb.append(" · ").append(formatSpeed(speed))
                            bytesText.text = sb.toString()
                        }
                    }
                }
            } catch (e: Exception) {
                AppLog.w("HomeActivity", "download Life: ${e.message}")
                runOnUiThread { status.text = "Errore: ${e.message}" }
                false
            }
            runOnUiThread {
                if (ok) { bar.progress = 100; status.text = "Città pronta ✓" }
                dialog.dismiss()
                openUnityCity()
            }
        }.start()
    }

    private fun formatBytes(bytes: Long): String {
        if (bytes >= 1024L * 1024L) {
            return String.format(java.util.Locale.ITALY, "%.1f MB", bytes / (1024.0 * 1024.0))
        }
        if (bytes >= 1024L) {
            return String.format(java.util.Locale.ITALY, "%.0f KB", bytes / 1024.0)
        }
        return "$bytes B"
    }

    private fun formatSpeed(bytesPerSec: Double): String {
        if (bytesPerSec >= 1024.0 * 1024.0) {
            return String.format(java.util.Locale.ITALY, "%.1f MB/s", bytesPerSec / (1024.0 * 1024.0))
        }
        if (bytesPerSec >= 1024.0) {
            return String.format(java.util.Locale.ITALY, "%.0f KB/s", bytesPerSec / 1024.0)
        }
        return String.format(java.util.Locale.ITALY, "%.0f B/s", bytesPerSec)
    }

    companion object {
        private const val LP_MW = LinearLayout.LayoutParams.MATCH_PARENT
        private const val LP_WW = LinearLayout.LayoutParams.WRAP_CONTENT
        private const val RESUME_SYNC_INTERVAL_MS = 60_000L
        private const val HOME_EGG_PREFS = "home_egg_showcase"
        private const val HOME_EGG_ID = "selected_egg_instance_id"
    }
}
