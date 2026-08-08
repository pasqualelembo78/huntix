package com.intelligame.huntix.bridge

import android.content.Context
import android.content.Intent
import android.widget.Toast
import com.intelligame.huntix.legacy.poi.data.PoiRepository
import com.intelligame.huntix.legacy.poi.gps.OutdoorManager
import com.intelligame.huntix.legacy.poi.game.CatchController
import com.intelligame.huntix.legacy.poi.unity.PoiUnityBridge
import com.intelligame.huntix.EggInventoryManager
import com.intelligame.huntix.EggRarity
import com.intelligame.huntix.GameDataManager
import com.intelligame.huntix.GameRules
import com.intelligame.huntix.HatchedEgg
import com.intelligame.huntix.IndoorRoomManager
import com.intelligame.huntix.IndoorSessionManager
import com.intelligame.huntix.PlayerProfile
import com.intelligame.huntix.PlayerProfileManager
import com.intelligame.huntix.SurpriseCreature
import com.intelligame.huntix.WeatherType
import com.intelligame.huntix.ZoneType
import com.intelligame.huntix.gamification.LiveEventManager
import com.intelligame.huntix.gamification.UpgradeChanceManager
import com.intelligame.huntix.manager.OutdoorManager as EngineOutdoorManager
import com.intelligame.huntix.managers.DailyStreakManager
import com.intelligame.huntix.managers.DistanceTracker
import com.intelligame.huntix.managers.GameLevels
import com.intelligame.huntix.managers.MiniGameManager
import com.intelligame.huntix.managers.RaidManager
import com.intelligame.huntix.managers.ResearchTaskManager
import com.intelligame.huntix.managers.SavedManager
import com.intelligame.huntix.managers.SurpriseManager
import com.intelligame.huntix.managers.TermocullaManager
import com.intelligame.huntix.managers.WeatherZoneManager
import com.unity3d.player.UnityPlayer
import org.json.JSONArray
import org.json.JSONObject

object Bridge {

    private const val SAVE_PREFS = "unity_save_data"
    private const val GAME_PREFS = "huntix_saved_v1"

    @JvmStatic
    fun openUnityActivity(context: Context, mode: String, params: String? = null) {
        val intent = Intent(context, BridgeActivity::class.java)
        intent.putExtra(BridgeActivity.EXTRA_MODE, mode)
        if (!params.isNullOrEmpty()) intent.putExtra(BridgeActivity.EXTRA_PARAMS, params)
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        context.startActivity(intent)
    }

    /** Ritorna alla schermata nativa precedente (Home) chiudendo l'Activity Unity. */
    @JvmStatic
    fun quitToAndroid() {
        val ctx = UnityPlayer.currentActivity ?: return
        ctx.runOnUiThread { ctx.finish() }
    }

    @JvmStatic
    fun showToast(message: String) {
        val ctx = UnityPlayer.currentActivity ?: return
        ctx.runOnUiThread { Toast.makeText(ctx, message, Toast.LENGTH_SHORT).show() }
    }

    @JvmStatic
    fun saveData(json: String) {
        val ctx = UnityPlayer.currentActivity ?: return
        ctx.getSharedPreferences(SAVE_PREFS, Context.MODE_PRIVATE)
            .edit().putString("data", json).apply()
    }

    @JvmStatic
    fun loadData(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return ctx.getSharedPreferences(SAVE_PREFS, Context.MODE_PRIVATE)
            .getString("data", "{}") ?: "{}"
    }

    @JvmStatic
    fun getSharedPreference(key: String): String {
        val ctx = UnityPlayer.currentActivity ?: return ""
        return ctx.getSharedPreferences(GAME_PREFS, Context.MODE_PRIVATE)
            .getString(key, "") ?: ""
    }

    @JvmStatic
    fun setSharedPreference(key: String, value: String) {
        val ctx = UnityPlayer.currentActivity ?: return
        ctx.getSharedPreferences(GAME_PREFS, Context.MODE_PRIVATE)
            .edit().putString(key, value).apply()
    }

    @JvmStatic
    fun getCurrentLocation(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}"
        val loc = OutdoorManager.get(ctx).currentLocationSync()
        val mock = OutdoorManager.get(ctx).isMockMode()
        return if (loc != null)
            "{\"lat\":${loc.latitude},\"lng\":${loc.longitude},\"mock\":$mock,\"acc\":${loc.accuracy}}"
        else "{\"lat\":0.0,\"lng\":0.0,\"mock\":false,\"acc\":0.0}"
    }

    @JvmStatic
    fun setMockWalk(enable: Boolean) {
        val ctx = UnityPlayer.currentActivity ?: return
        val outdoor = OutdoorManager.get(ctx)
        if (enable) {
            outdoor.enableMockWalk(true)
        } else {
            outdoor.enableMockWalk(false)
        }
    }

    // ─── Motore Esplora (manager.OutdoorManager, engine uova/POI) ───

    @JvmStatic
    fun startOutdoorEngine() {
        val ctx = UnityPlayer.currentActivity ?: return
        EngineOutdoorManager.get().start(ctx.applicationContext)
    }

    @JvmStatic
    fun stopOutdoorEngine() {
        EngineOutdoorManager.get().stop()
    }

    @JvmStatic
    fun setWalkVector(x: Float, y: Float) {
        EngineOutdoorManager.get().setWalkVector(x, y)
    }

    @JvmStatic
    fun stopWalk() {
        EngineOutdoorManager.get().stopWalk()
    }

    @JvmStatic
    fun simulateApproach(): String = EngineOutdoorManager.get().simulateApproach()

    /** Stato completo per Unity Esplora: posizione, uova attive e POI outdoor. */
    @JvmStatic
    fun getOutdoorState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val mgr = EngineOutdoorManager.get()
        val loc = mgr.currentLocation
        val lat = loc?.latitude ?: 0.0
        val lng = loc?.longitude ?: 0.0
        val root = JSONObject()
        root.put("lat", lat)
        root.put("lng", lng)
        root.put("mock", mgr.isSimulating)
        val eggs = JSONArray()
        mgr.getEggs().forEach { egg ->
            val d = mgr.distanceMeters(egg)
            if (d > 400f) return@forEach
            val o = JSONObject()
            o.put("id", egg.id)
            o.put("name", egg.name)
            o.put("displayLabel", egg.displayLabel)
            o.put("rarity", egg.rarity.name)
            o.put("element", egg.element.name)
            o.put("lat", egg.lat)
            o.put("lng", egg.lng)
            o.put("found", egg.found)
            o.put("distanceM", d.toInt())
            o.put("catchRadiusM", mgr.getCatchRadiusM(egg).toInt())
            eggs.put(o)
        }
        root.put("eggs", eggs)
        val pois = JSONArray()
        mgr.getPoisOutdoor().forEach { poi ->
            val d = mgr.distanceMeters(poi)
            if (d > 400f) return@forEach
            val o = JSONObject()
            o.put("id", poi.id)
            o.put("name", poi.name)
            o.put("lat", poi.lat)
            o.put("lng", poi.lng)
            o.put("type", poi.type)
            o.put("buildingType", poi.buildingType)
            o.put("distanceM", d.toInt())
            o.put("spun", poi.spun)
            o.put("cooldownMs", mgr.getPoiCooldownRemaining(poi))
            pois.put(o)
        }
        root.put("pois", pois)
        return root.toString()
    }

    /** Stato del giocatore: MVC, livello/XP, inventario, meteo, zona, evento live. */
    @JvmStatic
    fun getPlayerState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val profile = PlayerProfileManager.myProfile
        val root = JSONObject()
        root.put("mvc", SavedManager.getMvcBalance(ctx))
        root.put("level", profile?.level ?: 1)
        root.put("xp", profile?.xp ?: 0L)
        root.put("xpForCurrentLevel", profile?.xpForCurrentLevel ?: 0L)
        root.put("xpForNextLevel", profile?.xpForNextLevel ?: 0L)
        root.put("xpProgressPercent", profile?.levelProgressPercent ?: 0)
        root.put("eggsFound", profile?.eggsFound ?: 0)
        root.put("inventoryCount", EggInventoryManager.getInventoryCount(ctx))
        root.put("inventoryMax", EggInventoryManager.MAX_INVENTORY)
        root.put("weather", WeatherZoneManager.currentWeather.name)
        root.put("zone", WeatherZoneManager.currentZone.name)
        val event = LiveEventManager.getCurrentEvent()
        if (event != null) {
            val e = JSONObject()
            e.put("id", event.id)
            e.put("title", event.title)
            e.put("emoji", event.emoji)
            e.put("colorHex", event.colorHex)
            e.put("remainingMs", event.remainingMs)
            e.put("xpMultiplier", event.xpMultiplier)
            e.put("eggSpawnMultiplier", event.eggSpawnMultiplier)
            e.put("legendaryChanceBonus", event.legendaryChanceBonus)
            root.put("event", e)
        }
        return root.toString()
    }

    /** Cattura un uovo tramite il motore app-root (ricompense/MVC/inventario veri). */
    @JvmStatic
    fun tryCatchEgg(eggId: String, foodBonus: Float): String {
        val ctx = UnityPlayer.currentActivity ?: return """{"success":false,"message":"No context"}"""
        val mgr = EngineOutdoorManager.get()
        val res = mgr.tryCatch(ctx, eggId, foodBonus)
        val root = JSONObject()
        root.put("success", res.success)
        root.put("message", res.message)
        if (res.egg != null) {
            val o = JSONObject()
            o.put("id", res.egg.id)
            o.put("name", res.egg.name)
            o.put("displayLabel", res.egg.displayLabel)
            o.put("rarity", res.egg.rarity.name)
            o.put("element", res.egg.element.name)
            o.put("xpReward", res.egg.rarity.xpReward)
            o.put("mvcReward", mgr.mvcRewardFor(res.egg.rarity))
            root.put("egg", o)
        }
        return root.toString()
    }

    /** Spinnata POI (palestra/stop) tramite il motore app-root, con cooldown. */
    @JvmStatic
    fun spinPoi(poiId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return """{"success":false,"message":"No context","gems":0,"xp":0,"cooldownMs":0}"""
        return EngineOutdoorManager.get().spinPoiJson(ctx, poiId)
    }

    // ─── Eventi live (Fase 1, passo 4) ─────────────────────────────
    /** Evento live attivo (gamification.LiveEventManager) o "" se nessuno. */
    @JvmStatic
    fun getLiveEvent(): String {
        val ctx = UnityPlayer.currentActivity ?: return ""
        val ev = LiveEventManager.getCurrentEvent() ?: return ""
        val o = JSONObject()
        o.put("id", ev.id)
        o.put("title", ev.title)
        o.put("description", ev.description)
        o.put("emoji", ev.emoji)
        o.put("colorHex", ev.colorHex)
        o.put("duration", (ev.remainingMs / 1000f).toDouble())
        o.put("xpMultiplier", ev.xpMultiplier)
        o.put("eggSpawnMultiplier", ev.eggSpawnMultiplier)
        o.put("legendaryChanceBonus", ev.legendaryChanceBonus)
        o.put("rewardGems", ev.rewardGems)
        return o.toString()
    }

    // ─── Meteo + giorno/notte (Fase 1, passo 5) ────────────────────
    /** Meteo OpenWeatherMap + zona + ora del giorno per l'overlay visivo. */
    @JvmStatic
    fun getWeatherState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val cal = java.util.Calendar.getInstance()
        val hour = cal.get(java.util.Calendar.HOUR_OF_DAY) + cal.get(java.util.Calendar.MINUTE) / 60f
        val o = JSONObject()
        o.put("weather", WeatherZoneManager.currentWeather.name)
        o.put("zone", WeatherZoneManager.currentZone.name)
        o.put("hourOfDay", hour.toDouble())
        o.put("isDay", hour in 6.0..19.5)
        return o.toString()
    }

    // ─── Inventario uova + squadra + termoculle (Fase 1, passo 6) ──
    /** Inventario completo (max 300) + battle team (max 3), JSON. */
    @JvmStatic
    fun getEggInventory(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val arr = JSONArray()
        EggInventoryManager.getSortedByRarity(ctx).forEach { arr.put(it.toJson()) }
        val o = JSONObject()
        o.put("eggs", arr)
        o.put("count", arr.length())
        o.put("max", EggInventoryManager.MAX_INVENTORY)
        o.put("teamCount", EggInventoryManager.getBattleTeamCount(ctx))
        o.put("teamMax", EggInventoryManager.MAX_BATTLE_TEAM)
        return o.toString()
    }

    /** Aggiunge/rimuove un uovo dal battle team (max 3). */
    @JvmStatic
    fun toggleBattleTeam(istanzaId: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        return EggInventoryManager.toggleBattleTeam(ctx, istanzaId)
    }

    /** Termoculle + uova in schiusa attive, JSON. */
    @JvmStatic
    fun getTermocullas(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val o = JSONObject()
        val termoArr = JSONArray(); TermocullaManager.getTermocullas(ctx).forEach { termoArr.put(it.toJson()) }
        val activeArr = JSONArray(); TermocullaManager.getActiveEggs(ctx).forEach { activeArr.put(it.toJson()) }
        o.put("termocullas", termoArr)
        o.put("activeEggs", activeArr)
        return o.toString()
    }

    /** Avvia la schiusa di un uovo in una termoculla libera. */
    @JvmStatic
    fun tryStartHatch(istanzaId: String, termocullaId: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        val item = EggInventoryManager.getInventory(ctx).firstOrNull { it.istanzaId == istanzaId } ?: return false
        return TermocullaManager.startSchiusa(ctx, item, termocullaId)
    }

    /** Ritira un uovo schiuso (rimuove dall'incubatrice); JSON o "{}". */
    @JvmStatic
    fun collectHatchedEgg(istanzaId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val egg = TermocullaManager.collectHatchedEgg(ctx, istanzaId) ?: return "{}"
        val o = JSONObject()
        o.put("istanzaId", egg.istanzaId)
        o.put("rarityId", egg.rarityId)
        o.put("fantasyName", egg.fantasyName)
        return o.toString()
    }

    // ─── Raid sui POI (Fase 1, passo 7) ────────────────────────────
    /** Raid attivi vicino al giocatore (managers.RaidManager), JSON array. */
    @JvmStatic
    fun getNearbyRaids(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val arr = JSONArray()
        RaidManager.getActiveRaids(ctx).forEach { arr.put(it.toJson()) }
        return arr.toString()
    }

    /** Infligge danno a un raid. Ritorna JSON RaidInstance + "completed". */
    @JvmStatic
    fun damageRaid(raidId: String, damage: Int): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val raid = RaidManager.damageRaid(ctx, raidId, damage) ?: return "{}"
        return raid.toJson().put("completed", raid.defeated).toString()
    }

    /** Numero totale di raid completati in carriera. */
    @JvmStatic
    fun getCompletedRaids(): Int {
        val ctx = UnityPlayer.currentActivity ?: return 0
        return RaidManager.getCompletedRaids(ctx)
    }

    // ─── Indoor: nascondi-e-cerca (Fase 2) ────────────────────────
    /** Stato della sessione indoor persistita (GameDataManager "current") + info MP, JSON. */
    @JvmStatic
    fun getIndoorState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        val o = JSONObject()
        val session = GameDataManager.get(ctx).loadSession()
        if (session != null) {
            o.put("players", JSONArray().apply { session.players.forEach { put(it) } })
            o.put("eggCount", session.eggCount)
            o.put("eggOffsets", JSONArray().apply {
                session.eggOffsets.forEach { off ->
                    put(JSONObject().put("x", off[0].toDouble()).put("y", off[1].toDouble()).put("z", off[2].toDouble()))
                }
            })
            o.put("eggColors", JSONArray().apply { session.eggColors.forEach { put(it) } })
            o.put("eggShapes", JSONArray().apply { session.eggShapes.forEach { put(it) } })
            o.put("trapMask", JSONArray().apply { session.trapMask.forEach { put(it) } })
            o.put("safeType", session.safeType)
            o.put("turnMode", session.turnMode)
            o.put("riddles", JSONArray().apply { session.riddles.forEach { put(it) } })
        }
        val prefs = ctx.getSharedPreferences("mp_room", Context.MODE_PRIVATE)
        val activity = ctx as? android.app.Activity
        o.put("roomCode", prefs.getString("room_code", "") ?: "")
        o.put("isIndoorMp", activity?.intent?.getBooleanExtra("indoor_mp", false) ?: false)
        o.put("isHost", activity?.intent?.getBooleanExtra("room_is_host", false) ?: false)
        o.put("currentPlayer", activity?.intent?.getStringExtra("current_player") ?: "")
        return o.toString()
    }

    /** Salva il setup della stanza (GameDataManager "current"; se MP host, anche su Firebase). */
    @JvmStatic
    fun saveIndoorSetup(json: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        return try {
            val o = JSONObject(json)
            val offsets = JSONArray(o.optString("eggOffsets", "[]"))
            val colors = JSONArray(o.optString("eggColors", "[]"))
            val shapes = JSONArray(o.optString("eggShapes", "[]"))
            val traps = JSONArray(o.optString("trapMask", "[]"))
            val players = JSONArray(o.optString("players", "[]"))
            val riddles = JSONArray(o.optString("riddles", "[]"))
            val offsetList = (0 until offsets.length()).map { i ->
                val off = offsets.optJSONObject(i)
                floatArrayOf(
                    off.optDouble("x", 0.0).toFloat(),
                    off.optDouble("y", 0.0).toFloat(),
                    off.optDouble("z", 0.0).toFloat()
                )
            }
            val session = GameDataManager.SavedSession(
                id = "current",
                savedAt = GameDataManager.get(ctx).todayString(),
                slotName = "Partita corrente",
                players = (0 until players.length()).map { players.optString(it) },
                eggCount = o.optInt("eggCount", offsetList.size),
                riddles = (0 until riddles.length()).map { riddles.optString(it) },
                eggOffsets = offsetList,
                eggColors = (0 until colors.length()).map { colors.optInt(it) },
                eggShapes = (0 until shapes.length()).map { shapes.optString(it) },
                trapMask = (0 until traps.length()).map { traps.optBoolean(it) },
                safeType = o.optString("safeType", "classic"),
                turnMode = o.optString("turnMode", "sequential")
            )
            GameDataManager.get(ctx).upsertSaveSlot(session)

            val activity = ctx as? android.app.Activity
            val roomCode = ctx.getSharedPreferences("mp_room", Context.MODE_PRIVATE)
                .getString("room_code", "") ?: ""
            if (roomCode.isNotBlank() && activity?.intent?.getBooleanExtra("room_is_host", false) == true) {
                val eggs = offsetList.mapIndexed { i, off ->
                    IndoorSessionManager.IndoorEggData(
                        idx = i,
                        dx = off[0], dy = off[1], dz = off[2],
                        colorIdx = if (i < colors.length()) colors.optInt(i) else 0,
                        shape = if (i < shapes.length()) shapes.optString(i) else "sphere",
                        isTrap = if (i < traps.length()) traps.optBoolean(i) else false
                    )
                }
                IndoorSessionManager.saveEggSetup(
                    roomCode,
                    IndoorSessionManager.SafeData(safeType = session.safeType),
                    eggs
                )
            }
            true
        } catch (_: Exception) {
            false
        }
    }

    /** Segna un uovo come trovato: MP su Firebase indoor_rooms (se room attiva). */
    @JvmStatic
    fun indoorMarkEggFound(eggIdx: Int, eggsFound: Int, totalMs: Long): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        val prefs = ctx.getSharedPreferences("mp_room", Context.MODE_PRIVATE)
        val roomCode = prefs.getString("room_code", "") ?: return false
        if (roomCode.isBlank()) return false
        val activity = ctx as? android.app.Activity
        val playerName = activity?.intent?.getStringExtra("current_player") ?: "Giocatore"
        val uid = com.google.firebase.auth.FirebaseAuth.getInstance().currentUser?.uid ?: return false
        IndoorSessionManager.markEggFound(roomCode, eggIdx, uid, playerName, eggsFound, totalMs)
        return true
    }

    /** Conclude la partita indoor: run locale (GameDataManager.addRun) + finish MP (se room). */
    @JvmStatic
    fun indoorFinishGame(json: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        return try {
            val o = JSONObject(json)
            val playerName = o.optString("playerName", "Giocatore")
            val eggsFound = o.optInt("eggsFound", 0)
            val totalMs = o.optLong("totalMs", 0L)
            val eggCount = o.optInt("eggCount", 0)
            val stats = JSONArray(o.optString("eggStats", "[]"))
            val eggStats = (0 until stats.length()).map { i ->
                val s = stats.optJSONObject(i)
                GameDataManager.EggStat(s.optInt("eggNumber"), s.optLong("timeMs"))
            }
            val gdm = GameDataManager.get(ctx)
            gdm.addRun(GameDataManager.GameRun(gdm.newRunId(), playerName, gdm.todayString(), eggCount, eggStats, totalMs))

            val prefs = ctx.getSharedPreferences("mp_room", Context.MODE_PRIVATE)
            val roomCode = prefs.getString("room_code", "") ?: ""
            val uid = com.google.firebase.auth.FirebaseAuth.getInstance().currentUser?.uid
            if (roomCode.isNotBlank() && uid != null) {
                IndoorSessionManager.finishGame(roomCode, uid, playerName, totalMs, eggsFound)
                IndoorRoomManager.finishGame(roomCode)
            }
            true
        } catch (_: Exception) {
            false
        }
    }

    // ─── Mini-giochi (Fase 3) ─────────────────────────────────────
    /** Stato progressi di un gioco (livello/stelle/best/obiettivo/regole), JSON. */
    @JvmStatic
    fun getMiniGameState(gameId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val rule = GameRules.rule(gameId)
            JSONObject().apply {
                put("gameId", gameId)
                put("label", rule.label)
                put("emoji", rule.emoji)
                put("level", MiniGameManager.getLevel(ctx, gameId))
                put("target", MiniGameManager.getLevelTarget(ctx, gameId))
                put("best", MiniGameManager.getBestScore(ctx, gameId))
                put("totalStars", MiniGameManager.getTotalStars(ctx, gameId))
                put("stars", JSONArray().apply {
                    for (l in 1..GameLevels.MAX_LEVELS) put(MiniGameManager.getStars(ctx, gameId, l))
                })
                put("difficulty", MiniGameManager.levelDifficulty(ctx, gameId).toDouble())
                put("mode", GameLevels.def(gameId).mode.name)
                put("unit", GameLevels.def(gameId).unit)
                put("desc", rule.desc)
                put("howTo", rule.howTo)
                put("goal", rule.goal)
                put("dailySummary", MiniGameManager.dailySummary(ctx))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Conclude una partita: livelli/stelle/best/premi via MiniGameManager.completePlay. JSON esito. */
    @JvmStatic
    fun completeMiniGame(
        gameId: String, score: Int, mvc: Int, xp: Int,
        label: String, isWin: Boolean, giftEggRarityId: String?
    ): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val r = MiniGameManager.completePlay(
                ctx, gameId, score,
                mvc = mvc, xp = xp, label = label, isWin = isWin,
                giftEggRarityId = if (giftEggRarityId.isNullOrEmpty()) null else giftEggRarityId
            )
            JSONObject().apply {
                put("gameId", r.gameId)
                put("level", r.level)
                put("target", r.target)
                put("score", r.score)
                put("stars", r.stars)
                put("cleared", r.cleared)
                put("levelUp", r.levelUp)
                put("mvc", r.mvc)
                put("xp", r.xp)
                put("gems", r.gems)
                put("starsText", MiniGameManager.starsText(r.stars))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    // ─── Uova / schiusa (Fase 4) ──────────────────────────────────────

    private fun rarityJson(r: EggRarity): JSONObject = JSONObject().apply {
        put("id", r.id)
        put("name", r.displayName)
        put("emoji", r.emoji)
        put("colorHex", r.colorHex)
        put("glowColorHex", r.glowColorHex)
        put("xpReward", r.xpReward)
        put("power", r.basePower)
    }

    /** Panoramica completa della sezione Uova (termoculle, schiusura, da schiudere, collezione). */
    @JvmStatic
    fun getEggHatchOverview(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val termocullas = TermocullaManager.getTermocullas(ctx)
            val activeEggs = TermocullaManager.getActiveEggs(ctx)
            val pending = SavedManager.getPendingEggs(ctx)
            val hatched = SavedManager.getHatchedEggs(ctx)

            JSONObject().apply {
                put("totalKm", DistanceTracker.getTotalKm(ctx).toDouble())
                put("sessionSteps", DistanceTracker.getSessionSteps(ctx))

                val termoArr = JSONArray()
                termocullas.forEach { inc ->
                    val activeEgg = activeEggs.firstOrNull { it.termocullaId == inc.id }
                    termoArr.put(JSONObject().apply {
                        put("id", inc.id)
                        put("type", inc.type)
                        put("usiRimanenti", inc.usiRimanenti)
                        put("name", inc.name)
                        put("isIllimitato", inc.isIllimitato)
                        put("isBroken", inc.isBroken)
                        put("status", when {
                            inc.isBroken && activeEgg == null -> "broken"
                            activeEgg != null && activeEgg.isReady -> "ready"
                            activeEgg != null -> "hatching"
                            else -> "free"
                        })
                        if (activeEgg != null) put("activeEggIndex", activeEggs.indexOf(activeEgg))
                    })
                }
                put("termocullas", termoArr)

                val activeArr = JSONArray()
                activeEggs.forEach { egg ->
                    activeArr.put(JSONObject().apply {
                        put("istanzaId", egg.istanzaId)
                        put("termocullaId", egg.termocullaId)
                        put("rarityId", egg.rarityId)
                        put("distanceRequired", egg.distanceRequired.toDouble())
                        put("distanceWalked", egg.distanceWalked.toDouble())
                        put("progress", egg.progress.toDouble())
                        put("isReady", egg.isReady)
                        put("remainingKm", egg.remainingKm.toDouble())
                        put("fantasyName", egg.fantasyName)
                        put("distanceLabel", TermocullaManager.distanceLabelForRarity(egg.rarity))
                        put("rarity", rarityJson(egg.rarity))
                    })
                }
                put("activeEggs", activeArr)

                val pendingArr = JSONArray()
                pending.forEach { item ->
                    val rarity = item.rarity
                    pendingArr.put(JSONObject().apply {
                        put("istanzaId", item.istanzaId)
                        put("eggId", item.eggId)
                        put("rarityId", item.rarityId)
                        put("fantasyName", item.fantasyName)
                        put("power", item.power)
                        put("xpReward", item.xpReward)
                        put("distanceLabel", TermocullaManager.distanceLabelForRarity(rarity))
                        put("rarity", rarityJson(rarity))
                    })
                }
                put("pendingEggs", pendingArr)

                val hatchedArr = JSONArray()
                hatched.take(20).forEach { egg ->
                    val creature = SurpriseCreature.getById(egg.creatureId)
                    hatchedArr.put(JSONObject().apply {
                        put("istanzaId", egg.istanzaId)
                        put("sourceRarityId", egg.sourceRarityId)
                        put("creatureId", egg.creatureId)
                        put("hatchedAt", egg.hatchedAt)
                        put("emoji", creature?.emoji ?: "🐣")
                        put("displayName", creature?.name ?: egg.creatureId)
                        put("level", egg.level)
                    })
                }
                put("hatchedEggs", hatchedArr)

                put("inventoryCount", EggInventoryManager.getInventoryCount(ctx))
                put("inventoryMax", EggInventoryManager.MAX_INVENTORY)
                put("teamCount", EggInventoryManager.getBattleTeamCount(ctx))
                put("teamMax", EggInventoryManager.MAX_BATTLE_TEAM)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Avvia la schiusa in una termoculla, rimuovendo l'uovo dai "da schiudere". */
    @JvmStatic
    fun startHatch(istanzaId: String, termocullaId: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        val item = SavedManager.getPendingEggs(ctx).firstOrNull { it.istanzaId == istanzaId } ?: return false
        if (!TermocullaManager.startSchiusa(ctx, item, termocullaId)) return false
        SavedManager.removePendingEgg(ctx, istanzaId)
        return true
    }

    /** Raccoglie un uovo pronto: crea la creatura (borsa + collezione) e ritorna i dati per l'animazione. */
    @JvmStatic
    fun hatchReadyEgg(istanzaId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val egg = TermocullaManager.collectHatchedEgg(ctx, istanzaId) ?: return "{}"
            val rarity = EggRarity.fromId(egg.rarityId)
            val creature = SurpriseCreature.pickForHatch(egg.rarityId, ZoneType.UNKNOWN, WeatherType.CLEAR)
            val owned = SurpriseManager.addCreatureToInventory(ctx, creature.id, egg.rarityId)
            SavedManager.addHatchedEgg(ctx, HatchedEgg(
                istanzaId = egg.istanzaId,
                sourceRarityId = egg.rarityId,
                hatchedAt = System.currentTimeMillis(),
                creatureId = creature.id
            ))
            EggInventoryManager.removeEgg(ctx, egg.istanzaId)

            JSONObject().apply {
                put("istanzaId", egg.istanzaId)
                put("fantasyName", egg.fantasyName)
                put("rarityId", egg.rarityId)
                put("rarity", rarityJson(rarity))
                put("xpReward", rarity.xpReward)
                put("creatureId", creature.id)
                put("creatureName", creature.name)
                put("creatureEmoji", creature.emoji)
                put("description", creature.description)
                put("baseHp", creature.baseHp)
                put("baseAttack", creature.baseAttack)
                put("baseDefense", creature.baseDefense)
                put("baseSpeed", creature.baseSpeed)
                put("specialMoveName", creature.specialMoveName)
                put("specialMoveEmoji", creature.specialMoveEmoji)
                put("specialMoveDamage", creature.specialMoveDamage)
                put("ownedId", owned.id)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Info upgrade rarità (successiva + probabilità + pity) per il bottone "Potenzia". */
    @JvmStatic
    fun getHatchUpgradeInfo(rarityId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val rarity = EggRarity.fromId(rarityId)
            val next = UpgradeChanceManager.getNextRarity(rarity) ?: return "{}"
            val chance = UpgradeChanceManager.getCurrentChance(ctx, rarity)
            JSONObject().apply {
                put("nextRarityId", next.id)
                put("nextRarity", rarityJson(next))
                put("chance", chance.toDouble())
                put("chanceText", UpgradeChanceManager.formatChance(chance))
                put("pity", UpgradeChanceManager.getPityCount(ctx, rarity))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Tenta l'upgrade di rarità (pity system). Ritorna l'esito. */
    @JvmStatic
    fun upgradeHatchRarity(rarityId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val result = UpgradeChanceManager.attemptUpgrade(ctx, EggRarity.fromId(rarityId))
            JSONObject().apply {
                put("success", result.success)
                put("oldRarityId", result.oldRarity.id)
                put("newRarityId", result.newRarity.id)
                put("newRarity", rarityJson(result.newRarity))
                put("chanceUsed", result.chanceUsed.toDouble())
                put("pityCount", result.pityCount)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    // ── Profilo / Gestionale (Fase 5) ────────────────────────────

    private fun localProfileOrNull(ctx: Context): PlayerProfile? {
        PlayerProfileManager.myProfile?.let { return it }
        val p = ctx.getSharedPreferences("world_game_prefs", Context.MODE_PRIVATE)
        val id = p.getString("world_player_id", null) ?: return null
        val name = p.getString("world_player_name", null) ?: "Cacciatore"
        return PlayerProfile(playerId = id, name = name)
    }

    /** Stato profilo (locale): stats, MVC, livelli — per l'hub impostazioni Unity. */
    @JvmStatic
    fun getProfileState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val profile = localProfileOrNull(ctx)
            val mvc = SavedManager.getMvcBalance(ctx)
            JSONObject().apply {
                if (profile != null) {
                    put("playerId", profile.playerId)
                    put("name", profile.name)
                    put("level", profile.level)
                    put("xp", profile.xp)
                    put("xpProgressInLevel", profile.xpProgressInLevel)
                    put("xpNeededForNextLevel", profile.xpNeededForNextLevel)
                    put("levelProgressPercent", profile.levelProgressPercent)
                    put("power", profile.power)
                    put("gems", profile.gems)
                    put("strength", profile.strength)
                    put("energy", profile.energy)
                    put("eggsFound", profile.eggsFound)
                    put("gymTrainings", profile.gymTrainings)
                    put("weeklyXp", profile.weeklyXp)
                    put("totalLoginDays", profile.totalLoginDays)
                    put("teamId", profile.teamId)
                    put("playerGender", profile.playerGender)
                    put("equippedAvatarFrameId", profile.equippedAvatarFrameId)
                }
                put("mvcBalance", mvc.toLong())
                put("mvcBalanceText", if (mvc >= 1_000_000) "%.2fM".format(mvc / 1_000_000.0) else mvc.toLong().toString())
                put("totalMvcEarned", SavedManager.getTotalEarned(ctx).toLong())
                put("canCheckInToday", SavedManager.canCheckInToday(ctx))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Riscuote il check-in giornaliero MVC. */
    @JvmStatic
    fun doDailyCheckIn(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            if (!SavedManager.canCheckInToday(ctx)) {
                return JSONObject().apply { put("success", false); put("mvc", 0) }.toString()
            }
            val mvc = SavedManager.doDailyCheckIn(ctx)
            JSONObject().apply { put("success", true); put("mvc", mvc.toLong()) }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Impostazioni (huntix_settings): suoni/musica/notifiche. */
    @JvmStatic
    fun getSettingsState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val p = ctx.getSharedPreferences("huntix_settings", Context.MODE_PRIVATE)
            JSONObject().apply {
                put("sound", p.getBoolean("sound", true))
                put("music", p.getBoolean("music", true))
                put("notifications", p.getBoolean("notifications", true))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    @JvmStatic
    fun setSettingsState(json: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        return try {
            val o = JSONObject(json)
            val e = ctx.getSharedPreferences("huntix_settings", Context.MODE_PRIVATE).edit()
            if (o.has("sound")) e.putBoolean("sound", o.optBoolean("sound"))
            if (o.has("music")) e.putBoolean("music", o.optBoolean("music"))
            if (o.has("notifications")) e.putBoolean("notifications", o.optBoolean("notifications"))
            e.apply()
            true
        } catch (_: Exception) { false }
    }

    @JvmStatic
    fun renamePlayer(newName: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        if (newName.isBlank()) return false
        val profile = PlayerProfileManager.myProfile ?: return false
        profile.name = newName.take(20)
        ctx.getSharedPreferences("world_game_prefs", Context.MODE_PRIVATE)
            .edit().putString("world_player_name", profile.name).apply()
        PlayerProfileManager.persistMyProfile()
        return true
    }

    /** Codex: rarità + tutte le creature con conteggi possedute/schiuso. */
    @JvmStatic
    fun getCodexState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val owned = SurpriseManager.getAll(ctx)
            val hatched = SavedManager.getHatchedEggs(ctx)
            val rarityArr = JSONArray()
            val creaturesArr = JSONArray()
            for (rar in EggRarity.values()) {
                val creatures = SurpriseCreature.ALL.filter { it.rarityId == rar.id }
                var rarityOwned = 0
                for (c in creatures) {
                    val cOwned = owned.count { it.creatureId == c.id }
                    val cHatched = hatched.count { it.creatureId == c.id }
                    rarityOwned += cOwned
                    creaturesArr.put(JSONObject().apply {
                        put("id", c.id); put("name", c.name); put("emoji", c.emoji)
                        put("rarityId", c.rarityId); put("description", c.description)
                        put("ownedCount", cOwned); put("hatchedCount", cHatched)
                        put("locked", cOwned == 0 && cHatched == 0)
                    })
                }
                rarityArr.put(JSONObject().apply {
                    put("id", rar.id); put("name", rar.displayName); put("emoji", rar.emoji)
                    put("colorHex", rar.colorHex); put("ownedCount", rarityOwned)
                })
            }
            JSONObject().apply {
                put("rarities", rarityArr)
                put("creatures", creaturesArr)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Streak giornaliero (DailyStreakManager, prefs daily_streak_v1). */
    @JvmStatic
    fun getStreakState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            DailyStreakManager.resetIfBroken(ctx)
            val s = DailyStreakManager.getStatus(ctx)
            val nextDay = s.currentStreak + 1
            JSONObject().apply {
                put("currentStreak", s.currentStreak)
                put("longestStreak", s.longestStreak)
                put("todayClaimed", s.todayClaimed)
                put("canClaimToday", s.canClaimToday)
                put("shieldsAvailable", s.shieldsAvailable)
                put("totalClaims", s.totalClaims)
                val days = JSONArray()
                s.claimedDays.sorted().forEach { days.put(it) }
                put("claimedDays", days)
                put("todayReward", DailyStreakManager.rewardForDay(nextDay))
                put("todayLabel", DailyStreakManager.dayLabel(nextDay))
                put("isMilestone", DailyStreakManager.isMilestone(nextDay))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Riscuote lo streak di oggi (credita MVC). */
    @JvmStatic
    fun claimStreak(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val (ok, reward) = DailyStreakManager.claimToday(ctx)
            if (ok) SavedManager.addMvc(ctx, reward.toDouble())
            JSONObject().apply {
                put("success", ok)
                put("mvc", reward)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Missioni ricerca: daily + weekly (ResearchTaskManager). */
    @JvmStatic
    fun getMissionState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            ResearchTaskManager.refreshIfNeeded(ctx)
            val dailyArr = JSONArray()
            ResearchTaskManager.getDailyTasks(ctx).forEach { dailyArr.put(it.toJson()) }
            val weeklyArr = JSONArray()
            ResearchTaskManager.getWeeklyTasks(ctx).forEach { weeklyArr.put(it.toJson()) }
            JSONObject().apply {
                put("daily", dailyArr)
                put("weekly", weeklyArr)
                put("totalCompleted", ResearchTaskManager.getCompletedCount(ctx))
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    @JvmStatic
    fun claimMission(taskId: String): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val res = ResearchTaskManager.claimReward(ctx, taskId)
            if (res != null) SavedManager.addMvc(ctx, res.first.toDouble())
            JSONObject().apply {
                put("success", res != null)
                put("mvc", res?.first ?: 0)
                put("xp", res?.second ?: 0)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    /** Borsa: creature possedute (SurpriseManager, prefs surprise_inventory_v1). */
    @JvmStatic
    fun getBagState(): String {
        val ctx = UnityPlayer.currentActivity ?: return "{}"
        return try {
            val items = SurpriseManager.getAll(ctx)
            val arr = JSONArray()
            items.forEach { o ->
                val c = o.creature
                arr.put(JSONObject().apply {
                    put("id", o.id)
                    put("creatureId", o.creatureId)
                    put("name", c?.name ?: "???")
                    put("emoji", o.displayEmoji)
                    put("nickname", o.nickname)
                    put("level", o.level)
                    put("rarityId", o.rarityId)
                    put("rarityName", c?.rarity?.displayName ?: EggRarity.fromId(o.rarityId).displayName)
                    put("hp", o.scaledHp())
                    put("attack", o.scaledAttack())
                    put("defense", o.scaledDefense())
                    put("speed", o.scaledSpeed())
                    put("fidato", o.isFidato)
                })
            }
            JSONObject().apply {
                put("count", items.size)
                put("items", arr)
            }.toString()
        } catch (_: Exception) { "{}" }
    }

    @JvmStatic
    fun setFidato(ownedId: String): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        return try {
            SurpriseManager.setFidato(ctx, ownedId)
            true
        } catch (_: Exception) { false }
    }

    /** Logout: signOut Firebase + pulizia profilo/settings locali. */
    @JvmStatic
    fun logout(): Boolean {
        val ctx = UnityPlayer.currentActivity ?: return false
        return try {
            com.google.firebase.auth.FirebaseAuth.getInstance().signOut()
            PlayerProfileManager.clearMyProfile()
            ctx.getSharedPreferences("huntix_settings", Context.MODE_PRIVATE).edit().clear().apply()
            true
        } catch (_: Exception) { false }
    }

    @JvmStatic
    fun onUnityMessage(eventName: String, jsonData: String) {
        when (eventName) {
            "Catch", "CatchRequest" -> {
                val id = extractJsonField(jsonData, "id")
                    ?: extractJsonField(jsonData, "storeId")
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
        }
    }

    @JvmStatic
    fun tryCatch(storeId: String) {
        val ctx = UnityPlayer.currentActivity ?: return
        val outdoor = OutdoorManager.get(ctx)
        val repo = PoiRepository(ctx)
        val controller = CatchController(outdoor, repo)
        controller.attemptCatch(storeId) { outcome ->
            outcome ?: return@attemptCatch
            val res = outcome.toJson(storeId)
            PoiUnityBridge.sendEvent("CatchResult", res)
        }
    }

    private fun extractJsonField(json: String, key: String): String? =
        "\"$key\"\\s*:\\s*\"([^\"]*)\"".toRegex().find(json)?.groupValues?.get(1)
}
