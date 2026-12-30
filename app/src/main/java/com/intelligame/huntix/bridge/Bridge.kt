package com.intelligame.huntix.bridge

import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.widget.Toast
import com.intelligame.huntix.legacy.poi.data.PoiRepository
import com.intelligame.huntix.legacy.poi.gps.OutdoorManager
import com.intelligame.huntix.legacy.poi.game.CatchController
import com.intelligame.huntix.legacy.poi.unity.PoiUnityBridge
import org.json.JSONObject

object Bridge {
    const val EXTRA_HOUSE_STATE = "unity_house_state"

    @JvmStatic
    fun openUnityActivity(context: Context, mode: String) {
        openUnityActivity(context, mode, null)
    }

    @JvmStatic
    fun openUnityActivity(context: Context, mode: String, poiData: String?) {
        val intent = Intent(context, com.epicgames.unreal.GameActivity::class.java)
        intent.putExtra(BridgeActivity.EXTRA_MODE, mode)
        if (!poiData.isNullOrEmpty()) intent.putExtra(BridgeActivity.EXTRA_POI_DATA, poiData)

        // Le Activity Unity girano in :unity: non possono leggere le prefs reali
        // dell'app, quindi gli passiamo lo stato negli extra (le prefs restano
        // solo un fallback dentro BridgeActivity). Tutto letto nel processo app.
        val appCtx = context.applicationContext
        val huntixPrefs = appCtx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
        val worldPrefs = appCtx.getSharedPreferences("world_game_prefs", Context.MODE_PRIVATE)
        huntixPrefs.getString("city_skin", null)?.let {
            intent.putExtra(BridgeActivity.EXTRA_SKIN, it)
        }
        huntixPrefs.getString("pet_skin", null)?.let {
            intent.putExtra(BridgeActivity.EXTRA_PET, it)
        }
        intent.putExtra(BridgeActivity.EXTRA_SPAWN_LAT, worldPrefs.getFloat("spawnLat", 0f))
        intent.putExtra(BridgeActivity.EXTRA_SPAWN_LNG, worldPrefs.getFloat("spawnLng", 0f))
        // StoreUnityBridge e' il proprietario del valore scritto da Unity; nel
        // processo app legge le stesse prefs senza passare dal Binder. Per
        // Unreal serve comunque la cartella REALE del preloader (filesDir/
        // huntix_tiles): cosi' i file .v6.geo.json gia' scaricati da Android
        // vengono riusati invece di riscaricarli nella cache di default UE.
        val tileDir = CityTilePreloader.cacheDir(appCtx).absolutePath
        intent.putExtra(BridgeActivity.EXTRA_TILE_CACHE_DIR, tileDir)
        // Stato casa salvato (oggetti interattivi, bisogni, inventario, prop).
        // Letto qui nel processo app, dove vivono le prefs reali.
        try {
            intent.putExtra(EXTRA_HOUSE_STATE, HouseStateStore.snapshotJson(appCtx))
        } catch (_: Throwable) {
        }

        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        context.startActivity(intent)
    }

    @JvmStatic
    fun showToast(message: String) {
        // Nel processo app UnityAppContext.context e' sempre null: serve il
        // contesto cachato dall'Application di entrambi i processi.
        val ctx = UnityAppContext.context ?: return
        android.os.Handler(android.os.Looper.getMainLooper()).post {
            Toast.makeText(ctx, message, Toast.LENGTH_SHORT).show()
        }
    }

    @JvmStatic
    fun saveData(json: String) {
        // Persistenza dati gioco (TODO: Firestore/file)
    }

    @JvmStatic
    fun loadData(): String = "{}"

    @JvmStatic
    fun getCurrentLocation(): String {
        val ctx = (UnityAppContext.context) ?: return "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}"
        val loc = OutdoorManager.get(ctx).currentLocationSync()
        val mock = OutdoorManager.get(ctx).isMockMode()
        return if (loc != null)
            "{\"lat\":${loc.latitude},\"lng\":${loc.longitude},\"mock\":$mock,\"acc\":${loc.accuracy}}"
        else "{\"lat\":0.0,\"lng\":0.0,\"mock\":false,\"acc\":0.0}"
    }

    @JvmStatic
    fun setMockWalk(enable: Boolean) {
        val ctx = (UnityAppContext.context) ?: return
        val outdoor = OutdoorManager.get(ctx)
        if (enable) {
            outdoor.enableMockWalk(true)
        } else {
            outdoor.enableMockWalk(false)
        }
    }

    @JvmStatic
    fun onUnityMessage(eventName: String, jsonData: String) {
        // In :unity solo gli eventi che toccano lo STATO dell'app (profilo,
        // uova, prefs, POI) passano dal Binder: il router gira nel processo app
        // dove gli singleton sono reali (UnityIpc.isUnity == false, no loop).
        // Gli eventi di UI (CityReady/CityProgress/Indoor*/OutdoorNPC*) e le
        // startActivity RESTANO in :unity: li' vivono BridgeActivity e
        // IndoorActivity, quindi VANNO GESTITI QUI, non soltanto instradati.
        // Il vecchio return incondizionato gettava via CityReady: Unity lo
        // mandava, ma l'overlay di caricamento restava bloccato finche'
        // l'utente non premeva "Salta attesa".
        if (UnityIpc.isUnity && UnityIpc.APP_EVENTS.contains(eventName)) {
            UnityIpc.forwardUnityEvent(eventName, jsonData)
            return
        }
        routeUnityEvent(eventName, jsonData)
    }

    /** Router degli eventi non-forwarded: gira in :unity per la UI
     *  (BridgeActivity/IndoorActivity) e nel processo app per gli eventi di
     *  stato che arrivano dal Binder. */
    private fun routeUnityEvent(eventName: String, jsonData: String) {
        when (eventName) {
            "CatchRequest" -> {
                val id = extractJsonField(jsonData, "storeId")
                if (id != null) tryCatch(id)
            }
             "PoiSelected" -> {
                val id = extractJsonField(jsonData, "id")
                val lat = extractJsonField(jsonData, "lat")?.toDoubleOrNull()
                val lng = extractJsonField(jsonData, "lng")?.toDoubleOrNull()
                if (id != null && lat != null && lng != null) {
                    PoiUnityBridge.onPoiSelected(id, lat, lng)
                }
            }
            // ── Miacitta: i chunk della citta' sono pronti → chiudi lo splash ──
            "CityReady" -> StoreUnityBridge.onCityReady()
            "OpenAvatarWardrobe" -> {
                val ctx = UnityAppContext.context ?: return
                val intent = Intent(ctx, com.intelligame.huntix.AvatarWardrobeActivity::class.java)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                ctx.startActivity(intent)
            }
            // ── Miacitta: avanzamento splash (fase, %, KB/MB dei chunk) ──
            "CityProgress" -> StoreUnityBridge.onCityProgress(jsonData)
            // ── Miacitta: posizione di gioco corrente (Unity) → prefs + Google ──
            "PlayerPosition" -> {
                val ctx = (UnityAppContext.context) ?: return
                val j = try { JSONObject(jsonData) } catch (_: Exception) { return }
                val lat = j.optString("lat").toDoubleOrNull() ?: return
                val lng = j.optString("lng").toDoubleOrNull() ?: return
                WorldPosCloud.updateLocalAndCloud(ctx, lat, lng)
            }
            // ── Indoor store events (Unity → IndoorActivity) ──
            "IndoorSceneReady" -> {
                val poiId = extractJsonField(jsonData, "poiId") ?: ""
                StoreUnityBridge.onIndoorSceneReady(poiId)
            }
            "ExitIndoor" -> StoreUnityBridge.exitIndoor()
            "IndoorInteractable" -> StoreUnityBridge.onInteractableFound(jsonData)
            "IndoorInteractionResult" -> StoreUnityBridge.onInteractionResult(jsonData)
            "IndoorNPCNearby" -> StoreUnityBridge.onNPCNearby(jsonData)
            "IndoorNPCFar" -> StoreUnityBridge.onNPCFar(jsonData)
            "IndoorNPCDialogue" -> StoreUnityBridge.onNPCDialogue(jsonData)
            "IndoorNPCQuestAccepted" -> StoreUnityBridge.onNPCQuestAccepted(jsonData)
            "IndoorARPlaneFound" -> StoreUnityBridge.onARPlaneFound(jsonData)
            "IndoorNeedsUpdated" -> StoreUnityBridge.onNeedsUpdated(jsonData)
             // ── Outdoor NPC events (Unity → BridgeActivity/Outdoor) ──
            "OutdoorNPCNearby" -> StoreUnityBridge.onOutdoorNPCNearby(jsonData)
            "OutdoorNPCFar" -> StoreUnityBridge.onOutdoorNPCFar(jsonData)
            "OutdoorNPCDialogue" -> StoreUnityBridge.onOutdoorNPCDialogue(jsonData)
            "OutdoorNPCInfo" -> StoreUnityBridge.onOutdoorNPCInfo(jsonData)
            // ── Realtà Aumentata: pulsante PASSA A AR (Unity) → apre la camera
            //    reale con ARCore; il mondo OSM viene ancorato al piano
            //    inquadrato. Posizione VIRTUALE del player, MAI il GPS reale. ──
            "ArCityRequest" -> {
                val ctx = (UnityAppContext.context) ?: return
                val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
                val lat = j.optDouble("lat", 0.0)
                val lng = j.optDouble("lng", 0.0)
                val intent = Intent(
                    ctx, com.intelligame.huntix.minigames.ar.ArCityActivity::class.java
                ).apply {
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_LAT, lat)
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_LNG, lng)
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_POI_LAT,
                        j.optDouble("poiLat", lat))
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_POI_LNG,
                        j.optDouble("poiLng", lng))
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_POI_NAME,
                        j.optString("poiName", "Luogo"))
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_POI_TYPE,
                        j.optString("poiType", "luogo"))
                    putExtra(com.intelligame.huntix.minigames.ar.ArCityActivity.EXTRA_EGGS,
                        j.optJSONArray("eggs")?.toString() ?: "[]")
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                ctx.startActivity(intent)
            }
            // ── HUD Unreal (porting): azioni menu/bottoni ──
            "ExitToHome" -> {
                // Non chiudere GameActivity: Unreal e Home girano nello stesso processo
                // e finishAndRemoveTask() provoca lo shutdown del motore nativo
                // (EXIT_SELF) che termina anche la Home. Portiamo la Home in primo piano
                // lasciando viva l'Activity Unreal.
                try {
                    val act = com.epicgames.unreal.GameActivity.Get() as? android.app.Activity
                    if (act != null) {
                        Log.i("HuntixBridge", "ExitToHome: ritorno a Home senza chiudere GameActivity")
                        act.runOnUiThread {
                            try {
                                val homeIntent = Intent(act, com.intelligame.huntix.HomeActivity::class.java).apply {
                                    addFlags(Intent.FLAG_ACTIVITY_REORDER_TO_FRONT or
                                        Intent.FLAG_ACTIVITY_SINGLE_TOP)
                                }
                                act.startActivity(homeIntent)
                                // Non chiamare finish(): evita shutdown Unreal che termina il processo.
                                Log.i("HuntixBridge", "ExitToHome: Home portata in primo piano")
                            } catch (t: Throwable) {
                                Log.w("HuntixBridge", "ExitToHome: fallback moveTaskToBack", t)
                                try { act.moveTaskToBack(true) } catch (_: Throwable) {}
                            }
                        }
                    } else {
                        Log.w("HuntixBridge", "ExitToHome: GameActivity non disponibile")
                    }
                } catch (t: Throwable) {
                    Log.w("HuntixBridge", "ExitToHome: errore", t)
                }
            }
            "ShowRewardedAd" -> {
                // Rewarded ads: gestite lato Android MainActivity; qui fallback no-op sicuro.
            }
            "StarterHouseSave" -> {
                // Casa di partenza Unreal: punto salvataggio progressi.
                try {
                    val ctx = (UnityAppContext.context)
                    if (ctx != null) {
                        val sp = ctx.getSharedPreferences("huntix_bridge_data", android.content.Context.MODE_PRIVATE)
                        sp.edit().putLong("starter_house_last_save_ms", System.currentTimeMillis()).apply()
                        Log.i("HuntixBridge", "StarterHouseSave: salvataggio locale registrato")
                    }
                } catch (t: Throwable) {
                    Log.w("HuntixBridge", "StarterHouseSave: errore", t)
                }
            }
            "HousePropState" -> {
                val ctx = UnityAppContext.context ?: return
                HouseStateStore.onPropState(ctx, jsonData)
            }
            "HousePropBroken" -> {
                val ctx = UnityAppContext.context ?: return
                HouseStateStore.onBroken(ctx, jsonData)
                showToast("Vetro rotto! Apri AZIONI vicino al vetro per ripararlo.")
            }
            "HousePropRepaired" -> {
                val ctx = UnityAppContext.context ?: return
                HouseStateStore.onRepaired(ctx, jsonData)
                showToast("Vetro riparato.")
            }
            "HouseRepairNeedKit" -> {
                showToast("Nessun kit riparazione. Trovane uno in citta.")
            }
            "HouseRepairKitUsed" -> {
                val ctx = UnityAppContext.context ?: return
                val left = HouseStateStore.consumeRepairKit(ctx)
                Log.i("HuntixBridge", "HouseRepairKitUsed remaining=$left")
            }
            // ── Sistema universale di interazione (porte, luci, frigo, TV...) ──
            "HouseInteractableChanged" -> {
                val ctx = UnityAppContext.context ?: return
                HouseStateStore.onInteractableChanged(ctx, jsonData)
            }
            "HouseNeedsChanged" -> {
                val ctx = UnityAppContext.context ?: return
                HouseStateStore.onNeedsChanged(ctx, jsonData)
            }
            "HouseInventoryChanged" -> {
                val ctx = UnityAppContext.context ?: return
                HouseStateStore.onInventoryChanged(ctx, jsonData)
            }
            "HouseTimeAdvance" -> {
                // Dormire fa avanzare il tempo: nessuna azione Android per ora,
                // il cambio giorno/ora e' gestito dal ciclo di gioco.
                Log.i("HuntixBridge", "HouseTimeAdvance: $jsonData")
            }
            "HouseEconomy" -> {
                Log.i("HuntixBridge", "HouseEconomy: $jsonData")
            }
            "RequestHouseState" -> {
                // Rientro in scena senza riavvio Activity: rimanda lo snapshot.
                val ctx = UnityAppContext.context ?: return
                UnrealBridge.sendToUnreal("HouseStateSnapshot", HouseStateStore.snapshotJson(ctx))
            }
            "OpenBestiary", "OpenJobs", "OpenMap", "NavigateToPoiKind", "WhistleTaxi", "CameraModeChanged" -> {
                // Gestiti nativamente nell'HUD Unreal; bridge mantenuto per integrazione/fallback.
            }
            // ── MiAcitma: tap su un pedone → chat IA (RealLifeChatActivity) ──
            "NpcChatRequest" -> {
                // roleplay: preferisci il personaggio RealLife mappato
                val id = extractJsonField(jsonData, "characterId")
                    ?: extractJsonField(jsonData, "npcId") ?: ""
                val name = extractJsonField(jsonData, "name") ?: "Cittadino"
                val ctx = (UnityAppContext.context) ?: return
                val intent = Intent(ctx, com.intelligame.huntix.ui.RealLifeChatActivity::class.java).apply {
                    putExtra("CHAR_ID", id)
                    putExtra("CHAR_NAME", name)
                    putExtra("CHAR_AVATAR", "\uD83D\uDE42")
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                ctx.startActivity(intent)
            }
            // ── MiAcitma P2P: tap su un altro giocatore reale → profilo + chat ──
            "PlayerProfileRequest" -> {
                val j = try { JSONObject(jsonData) } catch (_: Exception) { JSONObject() }
                val toId = j.optString("toUserId", "")
                val name = j.optString("name", "Giocatore")
                val skin = j.optString("skin", "humanMaleA")
                val lvl = j.optInt("level", 1)
                openPlayerChat(toId, name, lvl, skin)
            }
            // ── MiAcitma: uovo catturato nel mini-gioco → inventario uova Huntix
            "EggCapturedInCity" -> handleCityEggCaptured(jsonData)
            // ── Uovo del budget: notifica di comparsa (la persistenza resta
            //    lo snapshot CityStateSync, senza nuove SharedPreferences). ──
            "BudgetEggSpawned" -> handleBudgetEggSpawned(jsonData)
            // ── Uovo nascosto da una nuova meccanica (derapata/qualita'):
            //    Android lo registra con posizione, la cattura canonica
            //    EggCapturedInCity lo versera' nell'inventario. ──
            "FeatureEggHidden" -> handleFeatureEggHidden(jsonData)
            // ── Profilo grafico scelto in MiAcitta → preferenza persistente,
            //    rispedita a Unity all'apertura successiva (bridge bidirezionale). ──
            "CityQualityChanged" -> handleCityQualityChanged(jsonData)
            // ── Profilo prestazioni adattive: specchio del tier calcolato in
            //    Unity. Nessun premio qui: l'uovo della fluidita' arriva sul
            //    canale FeatureEggHidden con posizione e coordinate. ──
            "CityPerfTierChanged" -> handleCityPerfTierChanged(jsonData)
            // ── Sorgente input touch scelta in MiCittà: preferenza persistente,
            //    rispedita a Unity all'apertura successiva. ──
            "AltTouchChanged" -> handleAltTouchChanged(jsonData)
            // ── Città Gioco (mondo Reale / Città Gioco): preferenza
            //    persistente, rispedita a Unity all'apertura successiva. ──
            "WorldModeChanged" -> handleWorldModeChanged(jsonData)
            // ── Lotti ibridi (strade OSM reali + case grandi): opzione
            //    indipendente dal mondo, persistita e rispedita a Unity. ──
            "HybridLotsChanged" -> handleHybridLotsChanged(jsonData)
            // ── Edifici reali differenziati: opzione persistita e rispedita
            //    a Unity all'apertura successiva della città. ──
            "CityLivingBuildingsChanged" -> handleCityLivingBuildingsChanged(jsonData)
            // ── Posto a bordo scelto guidando in MiCittà: preferenza
            //    persistente, rispedita a Unity all'apertura successiva. ──
            "VehicleMountChanged" -> handleVehicleMountChanged(jsonData)
            "VehicleMounted" -> handleVehicleMounted(jsonData)
            "VehicleExited" -> handleVehicleExited(jsonData)
            // ── Innesti MIT dell'audit: animazione menu e console QA.
            //    Preferenze persistenti, rispedite a Unity in openUnityActivity. ──
            "MenuAnimationChanged" -> handleMenuAnimationChanged(jsonData)
            "QaConsoleChanged" -> handleQaConsoleChanged(jsonData)
            // ── Compagno NPC (pattern MIT SanAndreasUnity): preferenza e
            //    avvistamenti uovo con posizione, rimandati a Unity in
            //    openUnityActivity. Nessun nuovo file di preferenze. ──
            "NpcCompanionChanged" -> handleNpcCompanionChanged(jsonData)
            "CompanionRecruited" -> handleCompanionRecruited(jsonData)
            "CompanionEggSpotted" -> handleCompanionEggSpotted(jsonData)
            // ── Registro attività (Fase 1): Miacittà racconta al diario
            //    una missione/un evento compiuto; la cronologia resta una
            //    sola con le uova posizionali. ──
            "ActivityLogEvent" -> handleActivityLogEvent(jsonData)
            // ── Audit open source: stato delle migliorie addittive. La
            //    preferenza torna a Unity nel JSON di setMode, senza premi. ──
            "OpenSourceFeatureChanged" -> handleOpenSourceFeatureChanged(jsonData)
            // ── Grafica cinematografica: preferenze visive opt-in
            //    (asfalto, facciate, lampioni, atmosfera, veicoli). ──
            "CinematicFeatureChanged" -> handleCinematicFeatureChanged(jsonData)
            // ── Vegetazione e dettagli naturali di tutto il mondo: preferenze
            //    (erba/fiori, cespugli/rocce, alberi, luci) con ritorno in setMode. ──
            "VegetationFeatureChanged" -> handleVegetationFeatureChanged(jsonData)
            // ── Fase 2 · consumabili: oggetto usato indoor in Miacittà.
            //    Android consuma la quantità solo se corrisponde a un aroma
            //    noto, e registra luogo/coordinate nello stesso diario. ──
            "ConsumableUsed" -> handleConsumableUsed(jsonData)
            // ── Fase 2 · raccolta risorse: oggetto raccolto in Miacittà.
            //    Contatore locale, uovo posizionale una tantum e diario. ──
            "ResourceHarvested" -> handleResourceHarvested(jsonData)
            // ── Fase 2 · crafting: apre la UI della fusione oppure esegue
            //    la fusione sugli slot già pronti; A→U risponde con
            //    FusionCrafted. Nessun premio in valuta. ──
            "CraftRequest" -> handleCraftRequest(jsonData)
            // ── Fase 2 · inventario evoluto: apre la collezione uova Android;
            //    A→U risponde con EggInventoryChanged (solo contatori). ──
            "InventoryViewRequest" -> handleInventoryViewRequest(jsonData)
            // ── Fase 2 · ricette di fusione: apre il ricettario in sola
            //    lettura; A→U risponde con RecipeDiscoveryChanged. ──
            "RecipeRequest" -> handleRecipeRequest(jsonData)
            // ── MiAcitma → profilo Huntix unificato (un solo player) ──
            "CityXpEarned" -> handleCityXpEarned(jsonData)
            // ── MiCittà: lavoro completato → +1 livello profilo, +1 punto
            //    abilità e uovo del pagamento nel diario posizionale. ──
            "CityJobCompleted" -> handleCityJobCompleted(jsonData)
            // ── MiCittà: furto auto (gate Mastro Ladro) → diario posizionale. ──
            "CityVehicleStolen" -> handleCityVehicleStolen(jsonData)
            // ── Mandato §13: aree globali e attività di MiCittà. Le aperture
            //    delle aree e ogni acquisto/vendita/scoperta confluiscono nello
            //    stesso riepilogo Android e nello stesso diario posizionale. ──
            "AreaInventarioOpen" -> handleGlobalAreaOpen("inventario", jsonData)
            "AreaAbilitaOpen" -> handleGlobalAreaOpen("abilita", jsonData)
            "CityGlobalActivity" -> handleCityGlobalActivity(jsonData)
            "CityPowerEarned" -> handleCityPowerEarned(jsonData)
            "CityGemsEarned" -> handleCityGemsEarned(jsonData)
            "CityEnergyUpdate" -> handleCityEnergyUpdate(jsonData)
            "PlayerReincarnated" -> handlePlayerReincarnated(jsonData)
            // ── City State Sync: snapshot bidirezionale stato città (Unity→Android)
            "CityStateSync" -> StoreUnityBridge.onCityStateSync(jsonData)
            // ── City State Sync: verifica di allineamento (risposta via log) ──
            "CityStateCheck" -> StoreUnityBridge.checkCityStateSync()
            // ── Negozi walk-in: attività (clienti/incasso/scorte) dei negozi
            //    3D di MiCittà → mirror Android nello stesso pref del profilo. ──
            "ShopActivity" -> {
                val ctx = UnityAppContext.context ?: return
                CityStateSync.onShopActivity(ctx, jsonData)
            }
            // ── Interni universali: visita di un locale 3D di MiCittà → mirror
            //    Android dei locali già visitati (snapshot bidirezionale). ──
            "UniversalInteriorVisited" -> {
                val ctx = UnityAppContext.context ?: return
                CityStateSync.onUniversalInteriorVisit(ctx, jsonData)
            }
            // ── Case visitabili OSM: visita a una casa reale di MiCittà →
            //    mirror Android di visite, id edificio e uova dei nascondigli. ──
            "HouseVisitChanged" -> {
                val ctx = UnityAppContext.context ?: return
                CityStateSync.onHouseVisit(ctx, jsonData)
            }
            // ── Switch negozio A/B: sistema procedurale Huntix o prefab CC0.
            //    Lo specchio Android viaggia nello stesso snapshot CityStateSync. ──
            "ShopStyleChanged" -> {
                val ctx = UnityAppContext.context ?: return
                CityStateSync.onShopStyleChanged(ctx, jsonData)
            }
            // ── Eventi sportivi: partita/corsa con fasi, posizione e classifica.
            //    Stesso mirror CityStateSync, merge per timestamp. ──
            "VenueEventChanged" -> {
                val ctx = UnityAppContext.context ?: return
                CityStateSync.onVenueEvent(ctx, jsonData)
            }
            // ── Evento ambientale applicato alla simulazione (meteo). ──
            "EnvironmentalEventApplied" -> {
                val ctx = UnityAppContext.context ?: return
                CityStateSync.onEnvironmentalEvent(ctx, jsonData)
            }
            // ── World Streaming: catalogo pronto e ingresso in un settore.
            //    Mirror in pref DEDICATI: nessun tocco a inventario/progressi. ──
            "WorldStreamingReady" -> StoreUnityBridge.onWorldStreamingReady(jsonData)
            "WorldSectorChanged" -> StoreUnityBridge.onWorldSectorChanged(jsonData)
            // ── Chunk streaming: specchio statistiche in pref dedicati.
            "ChunkStreamingStats" -> StoreUnityBridge.onChunkStreamingStats(jsonData)
            // ── Growth (crescita fisiologica) Unity→Android: Unity ha applicato
            //    l'aspetto dal livello XP; lo notifica al profilo (log/mirror). ──
            "GrowthStateSync" -> StoreUnityBridge.onGrowthStateSync(jsonData)
            // ── Regali P2P (uova e gemme): Unity ha riscattato (claim) il regalo
            //    sul ledger; Android accredita inventario/gemme e lo registra. ──
            "GiftClaimed" -> handleGiftClaimed(jsonData)
            // ── Menu MiCittà → Gestisci spazio: apre la sezione Android che
            //    mostra e pulisce SOLO la cache delle tile (mai profilo/uova). ──
            "StorageSettingsRequest" -> {
                val ctx = UnityAppContext.context ?: return
                val intent = Intent(ctx,
                    com.intelligame.huntix.ui.OfflinePacksActivity::class.java).apply {
                    putExtra(com.intelligame.huntix.ui.OfflinePacksActivity.EXTRA_FOCUS_STORAGE, true)
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                ctx.startActivity(intent)
            }
            // ── Mappa Android → ricerca destinazione di MiCittà:Unity riapre
            //    il proprio pannello di ricerca senza creare una nuova Activity. ──
            "DestinationSearchOpen" -> {
                val ctx = UnityAppContext.context ?: return
                val intent = Intent(ctx,
                    com.intelligame.huntix.ui.CityMapActivity::class.java).apply {
                    putExtra(com.intelligame.huntix.ui.CityMapActivity.EXTRA_FOCUS_SEARCH, true)
                    addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                }
                ctx.startActivity(intent)
            }
        }
    }

    /**
     * XP guadagnati in Miacitta (matrimonio/figli/missioni/reincarnazione):
     * li accredita sul profilo Huntix così alimentano XP, livello e classifica.
     */
    private fun handleCityXpEarned(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val amount = j.optLong("xp", 0L)
        if (amount <= 0) return
        val newXp = StoreUnityBridge.addXpFromCity(amount)
        val src = j.optString("source", "citta")
        com.intelligame.huntix.AppLog.i("HuntixSync", "XP +$amount ($src) -> totale $newXp")
    }

    /**
     * MiCittà: ogni lavoro completato correttamente fa salire il profilo di
     * UN livello (XP esattamente fino alla soglia successiva), regala un punto
     * abilità e lascia nel diario il luogo + le coordinate del pagamento.
     * Il vecchio XP del lavoro continua ad arrivare via CityXpEarned: qui
     * aggiungiamo solo il salto di livello, senza toccare le soglie storiche.
     */
    private fun handleCityJobCompleted(jsonData: String) {
        val ctx = UnityAppContext.context ?: return
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val job = j.optString("job", "Lavoro")
        val place = j.optString("place", "Life→lavori→$job")
        val lat = j.optDouble("lat", 0.0)
        val lng = j.optDouble("lng", 0.0)
        val paid = j.optInt("paid", 0)
        val pm = com.intelligame.huntix.PlayerProfileManager
        val profile = pm.myProfile ?: return

        val before = profile.level
        // Un solo lavoro = un solo livello: accredita il fabbisogno esatto.
        val needed = maxOf(1L, profile.xpForNextLevel - profile.xp)
        StoreUnityBridge.addXpFromCity(needed)
        val after = profile.level
        val gainedLevels = maxOf(0, after - before)
        val points = com.intelligame.huntix.gamification.CitySkillManager
            .addPoints(ctx, gainedLevels)
        com.intelligame.huntix.gamification.CitySkillManager.notifyUnity(ctx)

        com.intelligame.huntix.managers.EggWhereLog.recordActivity(
            ctx,
            com.intelligame.huntix.managers.EggWhereLog.KIND_EVENT,
            "Lavoro $job completato: livello $before → $after, +$paid €",
            place, lat, lng, "uovo-di-carriera"
        )
        // L'uovo eventualmente lasciato nel mondo viene ricordato col suo nome.
        if (j.optBoolean("eggSpawned", false)) {
            com.intelligame.huntix.managers.EggWhereLog.record(
                ctx, j.optString("eggRarity", "common"), place, lat, lng,
                "uovo del pagamento"
            )
        }
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Lavoro $job: livello $before→$after, +$paid €, +$points punti abilità"
        )
        showToast("Livello $after! +$paid € · +$points punti abilità 🌱")
    }

    /** Furto auto in MiCittà: il gate è già stato verificato da Unity; qui
     *  resta solo la memoria posizionale dell'uovo/auto nel diario unico. */
    private fun handleCityVehicleStolen(jsonData: String) {
        val ctx = UnityAppContext.context ?: return
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val model = j.optString("model", "Auto")
        val place = j.optString("place", "Life→garage→furto")
        val lat = j.optDouble("lat", 0.0)
        val lng = j.optDouble("lng", 0.0)
        val level = j.optInt("skillLevel", 0)
        com.intelligame.huntix.gamification.CitySkillManager.recordUse(
            ctx, "mastro_ladro", level
        )
        com.intelligame.huntix.managers.EggWhereLog.record(
            ctx, "uncommon", place, lat, lng, "uovo nel bagagliaio della $model"
        )
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Furto $model con Mastro Ladro liv.$level a $place ($lat,$lng)"
        )
        showToast("🚗 $model è tua: usala quanto vuoi!")
    }

    /** Potere guadagnato in Miacitta → profilo Huntix. */
    private fun handleCityPowerEarned(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val amount = j.optLong("power", 0L)
        if (amount <= 0) return
        val newPower = StoreUnityBridge.addPowerFromCity(amount)
        com.intelligame.huntix.AppLog.i("HuntixSync", "Power +$amount -> totale $newPower")
    }

    /** Gemme guadagnate in Miacitta → profilo Huntix. */
    private fun handleCityGemsEarned(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val amount = j.optInt("gems", 0)
        if (amount <= 0) return
        val newGems = StoreUnityBridge.addGemsFromCity(amount)
        com.intelligame.huntix.AppLog.i("HuntixSync", "Gemme +$amount -> $newGems")
    }

    /** Sincronizza l'energia del player dalla citta' al profilo Huntix. */
    private fun handleCityEnergyUpdate(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val energy = j.optInt("energy", 100)
        StoreUnityBridge.syncEnergyFromCity(energy)
    }

    /**
     * Reincarnazione in Miacitta: il player nasce di nuovo e (opzionale) cambia
     * nome. Aggiorna il profilo Huntix con il nuovo nome così la classifica e
     * tutti i moduli vedono lo stesso player appena reincarnato.
     */
    private fun handlePlayerReincarnated(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val newName = j.optString("name", "")
        if (newName.isNotBlank()) StoreUnityBridge.setPlayerNameFromCity(newName)
        // Si puo' accreditare un bonus di reincarnazione per feedback positivo
        val xpBonus = j.optLong("xp", 0L)
        if (xpBonus > 0) StoreUnityBridge.addXpFromCity(xpBonus)
        com.intelligame.huntix.AppLog.i("HuntixSync", "Reincarnazione: nuovo nome '$newName' +$xpBonus xp")
    }

    /**
     * Uovo-premio nascosto da una meccanica appena scoperta in MiCittà
     * (derapata col freno a mano, cambio profilo grafico). Non versa premi:
     * lo fa la cattura canonica EggCapturedInCity. Qui Android prende nota
     * del luogo e del momento, come richiesto dal profilo "DOVE HO TROVATO".
     */
    private fun handleFeatureEggHidden(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val feature = j.optString("feature", "")
        if (feature.isBlank()) return
        val label = j.optString("label", feature)
        val place = j.optString("place", "città")
        val lat = j.optDouble("lat", 0.0)
        val lng = j.optDouble("lng", 0.0)
        val ctx = UnityAppContext.context ?: return
        val prefs = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
        val seen = prefs.getString("feature_eggs", "") ?: ""
        val record = "$feature|$lat|$lng|${j.optLong("tsMt", 0L)}"
        if (!seen.contains(feature)) {
            prefs.edit().putString("feature_eggs",
                if (seen.isEmpty()) record else "$seen;$record").apply()
        }
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Uovo nascosto: $label ($feature) place=$place lat=$lat lng=$lng"
        )
    }

    /**
     * Stato di una miglioria acquisita dall'audit open source. Android resta
     * proprietario della preferenza: la salva e la rispedisce a Unity nel JSON
     * di setMode. L'evento puo' portare un indizio uovo, registrato con lo
     * stesso canale FeatureEggHidden (nessun premio, nessuna valuta).
     */
    private fun handleOpenSourceFeatureChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val id = j.optString("feature", "")
        if (id.isBlank()) return
        val ctx = UnityAppContext.context ?: return
        val prefs = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
        prefs.edit().putBoolean("huntix_os_$id", j.optBoolean("on", false)).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Miglioria open source: $id on=${j.optBoolean("on", false)} " +
                "detail=${j.optString("detail", "")}"
        )
        if (j.optBoolean("egg", false)) handleFeatureEggHidden(jsonData)
    }

    /**
     * Stato di una miglioria visiva della modalità cinematografica. Prefisso
     * dedicato huntix_gfx_: non interferisce con huntix_os_ dell'audit. Lo
     * stato torna a Unity nel JSON di setMode come cinematicFeatures.
     */
    private fun handleCinematicFeatureChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val id = j.optString("feature", "")
        if (id.isBlank()) return
        val ctx = UnityAppContext.context ?: return
        val prefs = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
        prefs.edit().putBoolean("huntix_gfx_$id", j.optBoolean("on", false)).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Grafica cinematografica: $id on=${j.optBoolean("on", false)} " +
                "detail=${j.optString("detail", "")}"
        )
        if (j.optBoolean("egg", false)) handleFeatureEggHidden(jsonData)
    }

    /**
     * Dettagli naturali (prati, cespugli, alberi di parco, luci). Prefisso
     * dedicato huntix_veg_: non interferisce con huntix_gfx_ ne' huntix_os_.
     * Lo stato torna a Unity nel JSON di setMode come vegetationFeatures.
     * Nessun premio: l'evento puo' portare solo l'indizio uovo posizionale.
     */
    private fun handleVegetationFeatureChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val id = j.optString("feature", "")
        if (id.isBlank()) return
        val ctx = UnityAppContext.context ?: return
        val prefs = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
        prefs.edit().putBoolean("huntix_veg_$id", j.optBoolean("on", true)).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Vegetazione: $id on=${j.optBoolean("on", true)} " +
                "detail=${j.optString("detail", "")}"
        )
        if (j.optBoolean("egg", false)) handleFeatureEggHidden(jsonData)
    }

    /** Profilo grafico Low/Medium/High scelto in MiCittà: lo stesso valore
     *  viene rimandato a Unity in openUnityActivity, così la scelta sopravvive
     *  alla ricreazione dell'Activity e Android ne resta proprietario. */
    private fun handleCityQualityChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val profile = j.optString("profile", "").lowercase()
        if (profile !in setOf("low", "medium", "high")) return
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putString("city_quality", profile).apply()
        com.intelligame.huntix.AppLog.i("HuntixSync", "Qualità Life: $profile")
    }

    /** Profilo prestazioni adattive: Android conserva solo il tier e lo specchio
     *  del toggle (l'unica preferenza e' `adaptive_performance`). Il ripristino
     *  avviene in BridgeActivity.setMode, senza uova ne' eventi di ritorno. */
    private fun handleCityPerfTierChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val tier = j.optString("tier", "").lowercase()
        if (tier !in setOf("low", "medium", "high")) return
        val ctx = UnityAppContext.context ?: return
        val prefs = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
        val editor = prefs.edit().putString("city_perf_tier", tier)
        if (j.has("auto")) editor.putBoolean("adaptive_performance", j.optBoolean("auto", true))
        editor.apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Prestazioni adattive: $tier (${j.optInt("memMb", 0)} MB, auto=${j.optBoolean("auto", true)})"
        )
    }

    /** Joystick touch alternativo (pattern Zone Zero, MIT) scelto in MiCittà:
     *  Android ne diventa proprietario e lo rimanda a Unity in openUnityActivity.
     *  Nessun nuovo file: usa le stesse SharedPreferences di city_quality. */
    private fun handleAltTouchChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val source = j.optString("source", "").lowercase()
        if (source !in setOf("zone-zero", "huntix")) return
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putBoolean("alt_touch", source == "zone-zero").apply()
        com.intelligame.huntix.AppLog.i("HuntixSync", "Input touch Life: $source")
    }

    /** Mondo scelto in MiCittà: Android ne diventa proprietario e lo rimanda
     *  a Unity in openUnityActivity. Nessun nuovo file: usa le stesse
     *  SharedPreferences di city_quality / alt_touch. */
    private fun handleWorldModeChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val mode = j.optString("mode", "").lowercase()
        if (mode !in setOf("fictional", "real")) return
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putString("world_mode", mode).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Mondo Life: $mode (ricetta=${j.optString("recipe", "-")})"
        )
    }

    /** Lotti ibridi scelti in MiCittà: Android ne diventa proprietario e li
     *  rimanda a Unity in openUnityActivity. Nessun nuovo file di preferenze. */
    private fun handleHybridLotsChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val on = j.optBoolean("enabled", false)
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putBoolean("hybrid_lots", on).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Lotti ibridi Life: $on (luogo=${j.optString("place", "-")})"
        )
    }

    /** Edifici reali differenziati (bar, pizzerie, scuole, ospedali, ecc.):
     * preferenza salvata in huntix_prefs e rimandata a Unity in openUnityActivity.
     * Nessun nuovo file di preferenze e nessuna seconda economia. */
    private fun handleCityLivingBuildingsChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val on = j.optBoolean("enabled", true)
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putBoolean("city_living_buildings", on).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Edifici reali Life: $on (luogo=${j.optString("place", "-")})"
        )
    }

    /** Ultimo mezzo guidato in MiCittà (auto/moto/pullman): Android ne diventa
     *  proprietario e lo rimanda a Unity in openUnityActivity, come già fa per
     *  qualità, input touch e mondo. Nessun nuovo file di preferenze. */
    private fun handleVehicleMountChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val type = j.optString("type", "").trim()
        if (type.isBlank()) return
        val mount = j.optString("mount", "inside").lowercase()
        if (mount !in setOf("inside", "straddled")) return
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putString("vehicle_mount", "$type|$mount").apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Veicolo Life: $type ($mount) code=${j.optString("code", "-")} " +
                "lat=${j.optDouble("lat", 0.0)} lng=${j.optDouble("lng", 0.0)}"
        )
    }

    private fun handleVehicleMounted(jsonData: String) {
        val j = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE).edit()
            .putString("vehicle_mount", "vehicle|inside")
            .putFloat("vehicle_last_lat", j.optDouble("lat", 0.0).toFloat())
            .putFloat("vehicle_last_lng", j.optDouble("lng", 0.0).toFloat())
            .apply()
        com.intelligame.huntix.AppLog.i("HuntixSync",
            "Veicolo Unreal montato lat=${j.optDouble("lat", 0.0)} lng=${j.optDouble("lng", 0.0)} variant=${j.optInt("variant", 0)}")
    }

    private fun handleVehicleExited(jsonData: String) {
        val j = try { JSONObject(jsonData) } catch (_: Exception) { JSONObject() }
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE).edit()
            .remove("vehicle_mount")
            .putFloat("vehicle_last_lat", j.optDouble("lat", 0.0).toFloat())
            .putFloat("vehicle_last_lng", j.optDouble("lng", 0.0).toFloat())
            .apply()
        com.intelligame.huntix.AppLog.i("HuntixSync",
            "Veicolo Unreal disceso lat=${j.optDouble("lat", 0.0)} lng=${j.optDouble("lng", 0.0)}")
    }

    /** Animazione d'ingresso del menu (pattern Zone Zero, MIT): Android ne
     *  diventa proprietario e rimanda la scelta a Unity all'apertura
     *  successiva. Nessun nuovo file di preferenze. */
    private fun handleMenuAnimationChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putBoolean("menu_animation", j.optBoolean("enabled", false)).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Animazione menu Life: ${j.optBoolean("enabled", false)}"
        )
    }

    /** Console QA (pattern SanAndreasUnity, MIT): preferenza persistente
     *  rimandata a Unity. La console resta un viewer locale dei log. */
    private fun handleQaConsoleChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val ctx = UnityAppContext.context ?: return
        ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE)
            .edit().putBoolean("qa_console", j.optBoolean("enabled", false)).apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Console QA Life: ${j.optBoolean("enabled", false)}"
        )
    }

    /** Compagno NPC: preferenza scelta in MiCittà. Rimandata a Unity
     *  all'apertura successiva; lo spegnimento dimentica il nome del pedone. */
    private fun handleNpcCompanionChanged(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val ctx = UnityAppContext.context ?: return
        val enabled = j.optBoolean("enabled", false)
        val editor = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE).edit()
        editor.putBoolean("npc_companion", enabled)
        if (!enabled) {
            editor.remove("npc_companion_name")
            editor.remove("npc_companion_id")
        }
        editor.apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Compagno NPC Life: $enabled"
        )
    }

    /** Pedone reclutato (o congedato, quando name e' vuoto): Android ricorda
     *  chi segue il player e il luogo dell'arruolamento per il ripristino. */
    private fun handleCompanionRecruited(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val ctx = UnityAppContext.context ?: return
        val name = j.optString("name", "").trim()
        val editor = ctx.getSharedPreferences("huntix_prefs", Context.MODE_PRIVATE).edit()
        if (name.isEmpty()) {
            editor.remove("npc_companion_name")
            editor.remove("npc_companion_id")
        } else {
            editor.putString("npc_companion_name", name)
            editor.putString("npc_companion_id", j.optString("npcId", ""))
        }
        editor.apply()
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Compagno Life: name=$name npcId=${j.optString("npcId", "-")} " +
                "lat=${j.optDouble("lat", 0.0)} lng=${j.optDouble("lng", 0.0)} " +
                "place=${j.optString("place", "-")}"
        )
    }

    /** Avvistamento uovo da parte del compagno: l'uovo vero passa da
     *  FeatureEggHidden e dalla cattura canonica. Qui si registra solo chi
     *  l'ha segnalato e dove, senza versare ricompense. */
    private fun handleCompanionEggSpotted(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Uovo segnalato da ${j.optString("name", "compagno")} " +
                "(${j.optString("npcId", "-")}) lat=${j.optDouble("lat", 0.0)} " +
                "lng=${j.optDouble("lng", 0.0)} place=${j.optString("place", "-")}"
        )
    }

    /** Registro attività (Fase 1): una missione completata in Miacittà entra
     *  nello stesso diario delle uova, con categoria e luogo. Non versa premi:
     *  il premio e' gia' gestito da Wallet lato Unity. */
    private fun handleActivityLogEvent(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val ctx = UnityAppContext.context ?: return
        val label = j.optString("label", "").trim()
        if (label.isEmpty()) return
        com.intelligame.huntix.managers.EggWhereLog.recordActivity(
            ctx,
            j.optString("kind", com.intelligame.huntix.managers.EggWhereLog.KIND_EVENT),
            label,
            j.optString("place", "citta"),
            j.optDouble("lat", 0.0),
            j.optDouble("lng", 0.0),
            j.optString("name", "")
        )
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Diario attività: $label (${j.optString("place", "citta")})"
        )
    }

    /**
     * Fase 2 · voce 13: Miacittà ha usato un oggetto consumabile indoor.
     * Non versa premi e non tocca il wallet: se l'itemId corrisponde a un
     * aroma noto ne scala la quantità e scrive una voce nel diario, con
     * luogo e coordinate ricevute da WorldOrigin.
     */
    private fun handleConsumableUsed(jsonData: String) {
        val ctx = UnityAppContext.context ?: return
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val itemId = j.optString("itemId", "").trim()
        if (itemId.isEmpty()) return
        val food = com.intelligame.huntix.EggNutrimentManager.EggFood.fromId(itemId)
        if (food != null && com.intelligame.huntix.EggNutrimentManager.getQuantity(ctx, food) > 0) {
            com.intelligame.huntix.EggNutrimentManager.consume(ctx, food)
        }
        val label = if (food != null) "Consumabile: ${food.emoji} ${food.displayName}"
                    else "Consumabile: $itemId"
        com.intelligame.huntix.managers.EggWhereLog.recordActivity(
            ctx,
            com.intelligame.huntix.managers.EggWhereLog.KIND_EVENT,
            label,
            j.optString("place", "Life→indoor"),
            j.optDouble("lat", 0.0),
            j.optDouble("lng", 0.0),
            ""
        )
        com.intelligame.huntix.AppLog.i(
            "HuntixSync", "Consumabile usato: $itemId (${j.optString("place", "Life→indoor")})"
        )
    }

    /**
     * Fase 2 · voce 16: Miacittà chiede il ricettario di fusione. La sezione
     * è in sola lettura dentro CraftActivity: non avvia fusioni e non tocca
     * le valute. `action=snapshot` aggiorna solo lo specchio Unity.
     */
    private fun handleRecipeRequest(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { JSONObject() }
        if (j.optString("action", "open") == "snapshot") {
            com.intelligame.huntix.managers.EggFusionRecipeManager
                .report(UnityAppContext.context ?: return)
            return
        }
        val ctx = UnityAppContext.context ?: return
        val intent = Intent(ctx, com.intelligame.huntix.CraftActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        ctx.startActivity(intent)
    }

    /**
     * Fase 2 · voce 11: Miacittà chiede di aprire la collezione uova.
     * L'inventario reale resta Android: Unity riceve solo lo specchio.
     */
    private fun handleInventoryViewRequest(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { JSONObject() }
        if (j.optString("action", "open") == "snapshot") {
            com.intelligame.huntix.managers.EggInventoryViewManager
                .report(UnityAppContext.context ?: return)
            return
        }
        val ctx = UnityAppContext.context ?: return
        val intent = Intent(ctx, com.intelligame.huntix.EggCollectionActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        ctx.startActivity(intent)
    }

    /**
     * Mandato §13 · Miacittà chiede di aprire un'area globale Android.
     * Non esiste un secondo inventario/archivio: si aprono le schermate reali
     * già usate dal resto dell'app e si registra l'apertura nel diario unico.
     */
    private fun handleGlobalAreaOpen(area: String, jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { JSONObject() }
        val payload = j.apply {
            put("area", area)
            if (!has("action")) put("action", "apertura")
        }.toString()
        val ctx = UnityAppContext.context ?: return
        com.intelligame.huntix.managers.GlobalAreas.record(ctx, payload)
        if (j.optBoolean("snapshot", false)) {
            com.intelligame.huntix.managers.GlobalAreas.exportFlags(ctx)
            return
        }
        if (area == "inventario") com.intelligame.huntix.managers.GlobalAreas.openInventory(ctx)
        else com.intelligame.huntix.managers.GlobalAreas.openSkills(ctx)
    }

    /** Mandato §13 · acquisti, vendite, scoperte e ogni altra azione di
     *  Miacittà diventano una voce globale con luogo/coordinate/timestamp. */
    private fun handleCityGlobalActivity(jsonData: String) {
        val ctx = UnityAppContext.context ?: return
        com.intelligame.huntix.managers.GlobalAreas.record(ctx, jsonData)
    }

    /**
     * Fase 2 · voce 15: richiesta di crafting arrivata da Miacittà.
     * `action=open` (default) apre la UI Android degli slot; `action=craft`
     * esegue la fusione solo se gli slot sono già pronti. In entrambi i casi
     * nessuna valuta viene toccata e l'esito torna a Unity via `FusionCrafted`.
     */
    private fun handleCraftRequest(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { JSONObject() }
        if (j.optString("action", "open") == "craft") {
            val ctx = UnityAppContext.context ?: return
            val outdoor = com.intelligame.huntix.manager.OutdoorManager
            val loc = outdoor.get().currentLocation ?: outdoor.lastKnownLocation(ctx)
            val msg = com.intelligame.huntix.managers.EggFusionCraftManager.craft(
                ctx,
                "Life→menu",
                loc?.latitude ?: 0.0,
                loc?.longitude ?: 0.0
            )
            com.intelligame.huntix.AppLog.i("HuntixSync", msg ?: "Fusione non disponibile: slot non pronti")
            return
        }
        val ctx = UnityAppContext.context ?: return
        val intent = Intent(ctx, com.intelligame.huntix.CraftActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        ctx.startActivity(intent)
    }

    /**
     * Fase 2 · voce 14: risorsa raccolta in Miacittà. Evento separato da
     * `ConsumableUsed` per non consumare esche e non toccare la cattura.
     * Nessun premio in valuta: solo il contatore, l'uovo posizionale e la
     * voce nel diario con luogo e coordinate.
     */
    private fun handleResourceHarvested(jsonData: String) {
        val ctx = UnityAppContext.context ?: return
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val msg = com.intelligame.huntix.managers.EggResourceHarvestManager.harvest(
            ctx,
            j.optString("itemId", ""),
            j.optString("place", "Life→indoor"),
            j.optDouble("lat", 0.0),
            j.optDouble("lng", 0.0)
        ) ?: return
        com.intelligame.huntix.AppLog.i("HuntixSync", msg)
    }

    /**
     * Uovo del budget comparso in MiCittà: il frame time e' restato sotto
     * soglia per 5 secondi. Non versa nulla nell'inventario (lo fara' la
     * cattura canonica EggCapturedInCity); registra solo l'evento nel mirror
     * Android e avvisa il player. Nessuna SharedPreferences nuova: lo stato
     * persistente viaggia nello snapshot CityStateSync.
     */
    private fun handleBudgetEggSpawned(jsonData: String) {
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }
        val eggId = j.optString("eggId", "")
        val place = j.optString("place", "città→budget")
        val lat = j.optDouble("lat", 0.0)
        val lng = j.optDouble("lng", 0.0)
        val ema = j.optDouble("emaMs", 0.0)
        com.intelligame.huntix.AppLog.i(
            "HuntixSync",
            "Uovo del budget comparso: id=$eggId place=$place lat=$lat lng=$lng ema=${ema}ms"
        )
        showToast("✨ Uovo del budget: la città è fluida! Vai a catturarlo.")
    }

    /**
     * Uovo catturato in MiAcitma (Unity): lo versa nell'inventario uova del
     * player Huntix + aggiorna il profilo (contatori rarita'/XP/power) + premia
     * MVC e gemme, replicando il flusso canonico di OutdoorManager.tryCatch.
     * Registra anche il "DOVE HO TROVATO L'UOVO" (posizione + coordinate) nel
     * profilo, perché Android conosca il ritrovamento anche fuori da Unity.
     */
    private fun handleCityEggCaptured(jsonData: String) {
        val ctx = (UnityAppContext.context) ?: return
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }

        val rarityId = j.optString("rarityId", "common")
        val rarity = com.intelligame.huntix.EggRarity.fromId(rarityId)
        val fantasyName = j.optString("fantasyName", rarity.randomName())
        val power = j.optInt("power", rarity.basePower)
        var xpReward = j.optInt("xpReward", rarity.xpReward)
        val gems = j.optInt("gems", 0)
        val lat = j.optDouble("lat", 0.0)
        val lng = j.optDouble("lng", 0.0)
        val place = j.optString("place", "MiAcitta")
        if (j.optString("kind", "") == "budget") {
            val budgetEggId = j.optString("eggId", "")
            com.intelligame.huntix.AppLog.i(
                "HuntixSync",
                "Uovo del budget catturato: id=$budgetEggId place=$place"
            )
        }

        // Eventi stagionali: XP reale x2/x5 (non solo display).
        val xpMult = com.intelligame.huntix.gamification.LiveEventManager.getActiveXpMultiplier()
        if (xpMult > 1f) xpReward = (xpReward * xpMult).toInt()

        val item = com.intelligame.huntix.EggInventoryItem(
            eggId       = j.optString("eggId", "city_" + System.currentTimeMillis()),
            rarityId    = rarity.id,
            fantasyName = fantasyName,
            power       = power,
            xpReward    = xpReward
        )
        val added = com.intelligame.huntix.EggInventoryManager.addCityEggIfAbsent(ctx, item)
        if (!added) {
            com.intelligame.huntix.AppLog.i(
                "HuntixSync",
                "Cattura Unreal ignorata: ID gia' elaborato o inventario pieno: " + item.eggId
            )
            if (com.intelligame.huntix.EggInventoryManager.getInventoryCount(ctx) >=
                com.intelligame.huntix.EggInventoryManager.MAX_INVENTORY) {
                showToast("Inventario uova pieno!")
            }
            return
        }
        com.intelligame.huntix.PlayerProfileManager.recordEggCatch(rarity) { }
        val mvcReward = when (rarity) {
            com.intelligame.huntix.EggRarity.COMMON -> 5.0
            com.intelligame.huntix.EggRarity.UNCOMMON -> 15.0
            com.intelligame.huntix.EggRarity.RARE -> 40.0
            com.intelligame.huntix.EggRarity.EPIC -> 100.0
            com.intelligame.huntix.EggRarity.LEGENDARY -> 250.0
        }
        com.intelligame.huntix.managers.SavedManager.addMvc(ctx, mvcReward)
        // Gemme dalla caccia alle uova (premium): stessa scala dell'outdoor.
        if (gems > 0) {
            val newGems = StoreUnityBridge.addGemsFromCity(gems)
            com.intelligame.huntix.AppLog.i("HuntixSync", "Gemme uova +$gems -> $newGems")
        }
        // "DOVE HO TROVATO L'UOVO": memoria condivisa del ritrovamento.
        com.intelligame.huntix.managers.EggWhereLog.record(
            ctx, rarity.id, place, lat, lng, fantasyName
        )
        val msg = if (added) "Uovo aggiunto all'inventario! +${mvcReward.toInt()} MVC"
        else "Inventario uova pieno!"
        showToast(msg)
    }

    /**
     * Regalo P2P riscattato da Unity (claim sul ledger): accredita il
     * contenuto — uovo → inventario + profilo, gemme → gemme del profilo —
     * replicando il flusso canônico di handleCityEggCaptured (qui però senza
     * XP/MVC aggiuntivi: il donatore li ha già spesi in codesto regalo).
     */
    private fun handleGiftClaimed(jsonData: String) {
        val ctx = (UnityAppContext.context) ?: return
        val j: JSONObject = try { JSONObject(jsonData) } catch (_: Exception) { return }

        val kind = j.optString("kind", "")
        val from = j.optString("from_name", "Giocatore")

        when (kind) {
            "gem" -> {
                val amount = j.optInt("amount", 0)
                if (amount <= 0) return
                val newGems = StoreUnityBridge.addGemsFromCity(amount)
                com.intelligame.huntix.AppLog.i("HuntixSync", "Regalo gemme +$amount -> $newGems")
                showToast("💎 Regalo ricevuto: +$amount gemme da $from")
            }
            "egg" -> {
                val rarityId = j.optString("rarity", "common")
                val rarity = com.intelligame.huntix.EggRarity.fromId(rarityId)
                val fantasyName = j.optString("egg_name", "").ifBlank { rarity.randomName() }
                val eggId = j.optString("egg_id", "gift_" + System.currentTimeMillis())
                // Idempotenza: se questo specifico regalo è già arrivato in
                // inventario (es. ritrasmissione dal toast), non duplicarlo.
                val alreadyHas = com.intelligame.huntix.EggInventoryManager.getInventory(ctx)
                    .any { it.eggId == eggId }
                if (!alreadyHas) {
                    val item = com.intelligame.huntix.EggInventoryItem(
                        eggId = eggId,
                        rarityId = rarity.id,
                        fantasyName = fantasyName,
                        power = rarity.basePower,
                        xpReward = 0
                    )
                    val added = com.intelligame.huntix.EggInventoryManager.addEgg(ctx, item)
                    com.intelligame.huntix.managers.EggWhereLog.record(
                        ctx, rarity.id, place = "Regalo da $from", name = fantasyName
                    )
                    val msg = if (added) "Regalo ricevuto: $fantasyName da $from!"
                    else "Regalo ricevuto ma inventario pieno!"
                    showToast(msg)
                } else {
                    com.intelligame.huntix.AppLog.i("HuntixSync", "Regalo gia' in inventario: $eggId (skip)")
                }
            }
        }
    }

    @JvmStatic
    fun tryCatch(storeId: String) {
        val ctx = (UnityAppContext.context) ?: return
        val outdoor = OutdoorManager.get(ctx)
        val repo = PoiRepository(ctx)
        val controller = CatchController(outdoor, repo)
        // Fase 2 · esca: il bonus vale 1f se nessun aroma e' stato scelto,
        // quindi la cattura storica resta byte-per-byte identica.
        val catchBonus = com.intelligame.huntix.managers.EggBaitManager.consumeForCatch(ctx)
        controller.attemptCatch(storeId, { outcome ->
            outcome ?: return@attemptCatch
            val res = outcome.toJson(storeId)
            PoiUnityBridge.sendEvent("CatchResult", res)
        }, catchBonus)
    }
    private fun extractJsonField(json: String, key: String): String? =
        "\"$key\"\\s*:\\s*\"([^\"]*)\"".toRegex().find(json)?.groupValues?.get(1)


    private fun openPlayerChat(toUserId: String, name: String, level: Int, skin: String) {
        if (toUserId.isBlank()) return
        val ctx = (UnityAppContext.context) ?: return
        val intent = Intent(ctx, com.intelligame.huntix.ui.PlayerChatActivity::class.java).apply {
            putExtra("TO_USER_ID", toUserId)
            putExtra("NAME", name)
            putExtra("LEVEL", level)
            putExtra("SKIN", skin)
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        ctx.startActivity(intent)
    }
}
