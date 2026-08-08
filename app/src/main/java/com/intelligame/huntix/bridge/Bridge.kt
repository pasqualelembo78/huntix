package com.intelligame.huntix.bridge

import android.content.Context
import android.content.Intent
import android.widget.Toast
import com.intelligame.huntix.legacy.poi.data.PoiRepository
import com.intelligame.huntix.legacy.poi.gps.OutdoorManager
import com.intelligame.huntix.legacy.poi.game.CatchController
import com.intelligame.huntix.legacy.poi.unity.PoiUnityBridge
import com.intelligame.huntix.EggInventoryManager
import com.intelligame.huntix.PlayerProfileManager
import com.intelligame.huntix.gamification.LiveEventManager
import com.intelligame.huntix.manager.OutdoorManager as EngineOutdoorManager
import com.intelligame.huntix.managers.SavedManager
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

    /** Apre una Activity Android per nome classe (invocato da Unity). */
    @JvmStatic
    fun openAndroidActivity(className: String) {
        val ctx = UnityPlayer.currentActivity ?: return
        try {
            val clazz = Class.forName(className)
            ctx.startActivity(Intent(ctx, clazz).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        } catch (e: Exception) {
            showToast("Activity non trovata: $className")
        }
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
