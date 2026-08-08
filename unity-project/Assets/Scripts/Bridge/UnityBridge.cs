using UnityEngine;
using System.Collections;
using System.Collections.Generic;

namespace Huntix.Bridge
{
    public static class UnityBridge
    {
        private const string BridgeClass = "com.intelligame.huntix.bridge.Bridge";

        // Tutti i comandi passano dai metodi @JvmStatic dell'object Kotlin Bridge:
        // nessun getBridge() su istanza (il metodo non esiste in BridgeActivity).

        public static void Init()
        {
            // Non necessario: i metodi sono statici lato Android.
        }

        // Modalità con cui è stata lanciata l'Activity Unity (extra "unity_mode"
        // di BridgeActivity: esplora/outdoor/indoor/reallife/minigames/uova/raid/
        // chat/social/profilo/negozio/squadra/classifica/impostazioni/codex/missioni/altro).
        // Vuota se assente.
        public static string GetMode()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var unityPlayer = new AndroidJavaClass("com.unity3d.player.UnityPlayer"))
                using (var activity = unityPlayer.GetStatic<AndroidJavaObject>("currentActivity"))
                using (var intent = activity.Call<AndroidJavaObject>("getIntent"))
                {
                    return intent.Call<string>("getStringExtra", "unity_mode") ?? "";
                }
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[UnityBridge] GetMode: " + e.Message);
            }
            #endif
            return "";
        }

        public static string GetParams()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var unityPlayer = new AndroidJavaClass("com.unity3d.player.UnityPlayer"))
                using (var activity = unityPlayer.GetStatic<AndroidJavaObject>("currentActivity"))
                using (var intent = activity.Call<AndroidJavaObject>("getIntent"))
                {
                    return intent.Call<string>("getStringExtra", "unity_params") ?? "";
                }
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[UnityBridge] GetParams: " + e.Message);
            }
            #endif
            return "";
        }

        public static void SaveData(string json)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("saveData", json);
            #endif
        }

        public static string LoadData()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("loadData");
            #endif
            return "{}";
        }

        public static void ShowToast(string message)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("showToast", message);
            #endif
        }

        public static string GetSharedPreference(string key)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getSharedPreference", key);
            #endif
            return "";
        }

        public static void SetSharedPreference(string key, string value)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("setSharedPreference", key, value);
            #endif
        }

        public static void SendMessageToAndroid(string eventName, string jsonData)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            var jc = new AndroidJavaClass(BridgeClass);
            jc.CallStatic("onUnityMessage", eventName, jsonData);
            #endif
        }

        public static void QuitToAndroid()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            // Chiude l'Activity Unity → si torna alla Home nativa.
            CallStatic("quitToAndroid");
            #endif
        }

        // ── Huntix POI (clone rewrite, Kotlin bridge) ──────────────
        // Coordinate corrente (reale o mock-walk) della mappa 3D.
        // Ritorna JSON: {"lat":..,"lng":..,"mock":bool,"acc":float}
        public static string GetCurrentLocation()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass("com.intelligame.huntix.bridge.StoreUnityBridge"))
            {
                return jc.CallStatic<string>("getCurrentLocation") ?? "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}";
            }
            #endif
            return "{\"lat\":0.0,\"lng\":0.0,\"mock\":false}";
        }

        // Attiva/disattiva la simulazione di camminata (levetta "cammina senza muoversi").
        public static void SetMockWalk(bool enable)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("setMockWalk", enable);
            #endif
        }

        // Cattura la creatura/POI con storeId (chiamato ad es. da AR proximity).
        // La risposta arriva Unity → Android via Bridge.tryCatch, che a sua volta
        // riconosce con GameManager.SendMessage("OnEvent", "CatchResult|{json}")
        public static void TryCatch(string storeId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("tryCatch", storeId);
            #endif
        }

        // ── Esplora gameplay (motore app-root manager.OutdoorManager) ──
        // Stato completo: posizione giocatore + uova attive + POI outdoor.
        // JSON: {"lat":..,"lng":..,"mock":bool,"eggs":[{...}],"pois":[{...}]}
        public static string GetOutdoorState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getOutdoorState");
            #endif
            return "{}";
        }

        // Stato giocatore: MVC, livello/XP, inventario, meteo, zona, evento live.
        public static string GetPlayerState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getPlayerState");
            #endif
            return "{}";
        }

        // Cattura uovo tramite il motore app-root. Ritorna JSON:
        // {"success":bool,"message":"...","egg":{...}} (egg presente se success).
        public static string TryCatchEgg(string eggId, float foodBonus)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("tryCatchEgg", eggId, foodBonus);
            #endif
            return "{\"success\":false,\"message\":\"Editor mode\"}";
        }

        // Spinnata POI (palestra/stop). Ritorna JSON:
        // {"success":bool,"message":"...","gems":N,"xp":N,"cooldownMs":N}
        public static string SpinPoi(string poiId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("spinPoi", poiId);
            #endif
            return "{\"success\":false,\"message\":\"Editor mode\"}";
        }

        // Levetta analogica: camminata continua (x=est+, y=nord+), [-1,1].
        public static void SetWalkVector(float x, float y)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("setWalkVector", x, y);
            #endif
        }

        public static void StopWalk()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("stopWalk");
            #endif
        }

        // Levetta "avvicinati": sposta il giocatore verso l'obiettivo più vicino.
        public static string SimulateApproach()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("simulateApproach");
            #endif
            return "";
        }

        // Avvia/arresta il motore uova/POI (spawn, GPS, weather) per la sessione Esplora.
        public static void StartOutdoorEngine()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("startOutdoorEngine");
            #endif
        }

        public static void StopOutdoorEngine()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            CallStatic("stopOutdoorEngine");
            #endif
        }

        // ── Esplora: richiede POI OSM intorno a (lat,lng) entro [radiusMeters]. ──
        // Il risultato arriva da Android via UnitySendMessage("GameManager",
        // "OnPoisReceived", "{\"pois\":[...],\"count\":N,...}").
        public static void RequestPoisNearby(double lat, double lng, int radiusMeters)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass("com.intelligame.huntix.bridge.StoreUnityBridge"))
            {
                jc.CallStatic("requestPoisNearby", lat, lng, radiusMeters);
            }
            #endif
        }

        // Apre la pagina del POI (custom JSON / web / JSON sintetico OSM).
        public static void OpenPoiPage(string osmId, string name, string buildingType,
                                       string poiType, string pageType, string url,
                                       double lat, double lng, string category)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass("com.intelligame.huntix.bridge.StoreUnityBridge"))
            {
                jc.CallStatic("openPoiPage", osmId, name, buildingType, poiType,
                              url, pageType, lat, lng, category);
            }
            #endif
        }

        // ── Eventi live (Fase 1 passo 4) ─────────────────────────────
        // Evento live attivo da Android (gamification.LiveEventManager).
        // Ritorna JSON evento o "" se nessun evento attivo.
        public static string GetLiveEvent()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getLiveEvent");
            #endif
            return "";
        }

        // ── Meteo + giorno/notte (Fase 1 passo 5) ────────────────────
        // Ritorna JSON: {"weather":"RAIN","zone":"MOUNTAIN","hourOfDay":14.5,"isDay":true}
        public static string GetWeatherState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getWeatherState");
            #endif
            return "{}";
        }

        // ── Inventario uova + squadra + termoculle (Fase 1 passo 6) ──
        // Inventario completo (max 300) con battle team (max 3).
        public static string GetEggInventory()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getEggInventory");
            #endif
            return "{}";
        }

        // Aggiunge/rimuove un uovo dalla squadra battle (max 3).
        public static bool ToggleBattleTeam(string istanzaId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("toggleBattleTeam", istanzaId);
            #endif
            return false;
        }

        // Termoculle + uova in schiusa attive.
        public static string GetTermocullas()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getTermocullas");
            #endif
            return "{}";
        }

        // Avvia la schiusa di un uovo in una termoculla libera.
        public static bool TryStartHatch(string istanzaId, string termocullaId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("tryStartHatch", istanzaId, termocullaId);
            #endif
            return false;
        }

        // Ritira un uovo schiuso; ritorna JSON o "{}".
        public static string CollectHatchedEgg(string istanzaId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("collectHatchedEgg", istanzaId);
            #endif
            return "{}";
        }

        // ── Raid sui POI (Fase 1 passo 7) ─────────────────────────────
        // Raid attivi vicino al giocatore (managers.RaidManager).
        // Ritorna JSON array di raid (RaidInstance.toJson) o "{}".
        public static string GetNearbyRaids()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getNearbyRaids");
            #endif
            return "{}";
        }

        // Infligge danno a un raid. Ritorna JSON RaidInstance + "completed".
        public static string DamageRaid(string raidId, int damage)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("damageRaid", raidId, damage);
            #endif
            return "{}";
        }

        // Numero totale di raid completati in carriera.
        public static int GetCompletedRaids()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticInt("getCompletedRaids");
            #endif
            return 0;
        }

        // ── Indoor: nascondi-e-cerca (Fase 2) ──────────────────────────
        // Stato sessione indoor persistita (GameDataManager "current") + info MP.
        public static string GetIndoorState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getIndoorState");
            #endif
            return "{}";
        }

        // Salva il setup della stanza (sessione locale +, se host MP, Firebase).
        public static bool SaveIndoorSetup(string json)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("saveIndoorSetup", json);
            #endif
            return false;
        }

        // Segna un uovo come trovato (sync MP se room attiva).
        public static bool IndoorMarkEggFound(int eggIdx, int eggsFound, long totalMs)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("indoorMarkEggFound", eggIdx, eggsFound, totalMs);
            #endif
            return false;
        }

        // Conclude la partita indoor: run locale + finish MP (se room).
        public static bool IndoorFinishGame(string json)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("indoorFinishGame", json);
            #endif
            return false;
        }

        // ── Mini-giochi (Fase 3) ────────────────────────────────────
        // Stato progressi di un gioco (livello/stelle/best/obiettivo/regole).
        // Ritorna JSON da MiniGameManager (prefs minigames_v1) o "{}".
        public static string GetMiniGameState(string gameId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getMiniGameState", gameId);
            #endif
            return "{}";
        }

        // Conclude una partita: livelli/stelle/best/premi (MiniGameManager).
        // Ritorna JSON LevelResult. giftEggRarityId "" = nessun uovo regalo.
        public static string CompleteMiniGame(string gameId, int score, int mvc, int xp,
                                              string label, bool isWin, string giftEggRarityId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("completeMiniGame", gameId, score, mvc, xp, label, isWin, giftEggRarityId);
            #endif
            return "{}";
        }

        // ── Uova / schiusa (Fase 4) ─────────────────────────────────
        // Panoramica sezione Uova: termoculle, schiusura, da schiudere,
        // collezione, squadra + distanza. Ritorna JSON o "{}".
        public static string GetEggHatchOverview()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getEggHatchOverview");
            #endif
            return "{}";
        }

        // Avvia la schiusa in una termoculla (rimuove l'uovo dai "da schiudere").
        public static bool StartHatch(string istanzaId, string termocullaId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("startHatch", istanzaId, termocullaId);
            #endif
            return false;
        }

        // Raccoglie un uovo pronto e crea la creatura (borsa + collezione).
        // Ritorna JSON HatchResult per l'animazione di apertura, o "{}".
        public static string HatchReadyEgg(string istanzaId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("hatchReadyEgg", istanzaId);
            #endif
            return "{}";
        }

        // Info upgrade rarità (successiva + probabilità + pity) o "{}".
        public static string GetHatchUpgradeInfo(string rarityId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getHatchUpgradeInfo", rarityId);
            #endif
            return "{}";
        }

        // Tenta l'upgrade di rarità (pity system). Ritorna JSON esito o "{}".
        public static string UpgradeHatchRarity(string rarityId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("upgradeHatchRarity", rarityId);
            #endif
            return "{}";
        }

        // ── Profilo / Gestionale (Fase 5) ────────────────────────────
        // Stato profilo (stats, MVC, livelli) o "{}".
        public static string GetProfileState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getProfileState");
            #endif
            return "{}";
        }

        // Riscuote il check-in giornaliero MVC. Ritorna {"success":bool,"mvc":int}.
        public static string DoDailyCheckIn()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("doDailyCheckIn");
            #endif
            return "{}";
        }

        // Impostazioni (suoni/musica/notifiche). Ritorna JSON o "{}".
        public static string GetSettingsState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getSettingsState");
            #endif
            return "{}";
        }

        public static bool SetSettingsState(string json)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("setSettingsState", json);
            #endif
            return false;
        }

        public static bool RenamePlayer(string newName)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("renamePlayer", newName);
            #endif
            return false;
        }

        // Codex: rarità + creature con conteggi. Ritorna JSON o "{}".
        public static string GetCodexState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getCodexState");
            #endif
            return "{}";
        }

        // Streak giornaliero. Ritorna JSON o "{}".
        public static string GetStreakState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getStreakState");
            #endif
            return "{}";
        }

        public static string ClaimStreak()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("claimStreak");
            #endif
            return "{}";
        }

        // Missioni ricerca (daily+weekly). Ritorna JSON o "{}".
        public static string GetMissionState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getMissionState");
            #endif
            return "{}";
        }

        public static string ClaimMission(string taskId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("claimMission", taskId);
            #endif
            return "{}";
        }

        // Borsa: creature possedute. Ritorna JSON o "{}".
        public static string GetBagState()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticString("getBagState");
            #endif
            return "{}";
        }

        public static bool SetFidato(string ownedId)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("setFidato", ownedId);
            #endif
            return false;
        }

        public static bool Logout()
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            return CallStaticBool("logout");
            #endif
            return false;
        }

        private static bool CallStaticBool(string method, params object[] args)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var jc = new AndroidJavaClass(BridgeClass))
                {
                    return jc.CallStatic<bool>(method, args);
                }
            }
            catch { }
            #endif
            return false;
        }

        private static int CallStaticInt(string method, params object[] args)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            try
            {
                using (var jc = new AndroidJavaClass(BridgeClass))
                {
                    return jc.CallStatic<int>(method, args);
                }
            }
            catch { }
            #endif
            return 0;
        }

        private static void CallStatic(string method, params object[] args)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass(BridgeClass))
            {
                jc.CallStatic(method, args);
            }
            #endif
        }

        private static string CallStaticString(string method, params object[] args)
        {
            #if UNITY_ANDROID && !UNITY_EDITOR
            using (var jc = new AndroidJavaClass(BridgeClass))
            {
                return jc.CallStatic<string>(method, args);
            }
            #endif
            return "";
        }
    }
}