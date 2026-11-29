using System;
using System.Collections.Generic;
using UnityEngine;
using City.Diagnostics;
using City.UI;

namespace City.OSM
{
    /// <summary>
    /// CITTÀ VIVA — edifici reali differenziati (29/11/2026). Dodici
    /// prefab costruiti con i modelli CC0 del Downtown City MegaKit e con le
    /// texture 2K originali, non con cubi procedurali: casa, bar, pizzeria,
    /// panificio, scuola, ospedale, cinema, dentista, officina, sale giochi,
    /// scommesse e autorimessa. La scelta e' deterministica (id OSM + nome),
    /// quindi la stessa città ricaricata sempre uguale.
    ///
    /// Ponte bidirezionale: CityLivingBuildingsChanged -> Android salva la
    /// preferenza in huntix_prefs; BridgeActivity la rimanda a Unity in
    /// setMode (RestoreFromAndroid). Riflesso uova: primo edificio di ogni
    /// tipo lascia un uovo con luogo testuale e coordinate nel canale
    /// canonico FeatureEggHidden -> EggCapturedInCity.
    /// </summary>
    public static class CityLivingBuildings
    {
        public const string PrefKey = "huntix_city_living_buildings";
        public const string BridgeEvent = "CityLivingBuildingsChanged";
        public const string PlaceRoot = "città→edifici→";

        // Ordine usato anche dagli editor tools e dai test statici.
        public static readonly string[] Types =
        {
            "Casa", "Bar", "Pizzeria", "Panificio", "Scuola", "Ospedale",
            "Cinema", "Dentista", "Officina", "SalaGiochi", "Scommesse",
            "Autorimessa"
        };

        private static readonly string[] Interiors =
        {
            "house", "bar", "bar", "shop", "school", "hospital",
            "shop", "hospital", "repair", "shop", "shop", "garage"
        };

        private static readonly Dictionary<string, GameObject> _cache =
            new Dictionary<string, GameObject>();
        private static readonly HashSet<string> _eggs = new HashSet<string>();
        private static bool _initialized;
        private static bool _enabled;

        /// <summary>Nuova funzionalita' attiva di default: e' cio' che rende
        /// visibile la differenziazione richiesta senza toccare i valori
        /// predefiniti dei sistemi esistenti (stile Kenney, lotti ibridi,
        /// mondo reale).
        /// </summary>
        public static bool Enabled
        {
            get { Initialize(); return _enabled; }
        }

        public static void Initialize()
        {
            if (_initialized) return;
            _initialized = true;
            _enabled = PlayerPrefs.GetInt(PrefKey, 1) == 1;
        }

        public static void SetEnabled(bool on, bool notify)
        {
            Initialize();
            bool changed = _enabled != on;
            _enabled = on;
            PlayerPrefs.SetInt(PrefKey, on ? 1 : 0);
            PlayerPrefs.Save();
            if (SessionTelemetry.Instance != null)
                SessionTelemetry.Instance.Mark("city-living-buildings=%s", on ? "on" : "off");
            if (notify)
            {
                SendState(on);
                if (UIManager.Instance != null)
                    UIManager.Instance.ShowToast(on
                        ? "Edifici reali: bar, negozi e servizi differenziati"
                        : "Edifici Huntix originali (ricarico i quartieri)");
                ReloadWorld();
            }
            else if (changed && UIManager.Instance != null && on)
            {
                UIManager.Instance.ShowToast("Edifici differenziati ripristinati da Android");
            }
        }

        /// <summary>Ripristino passivo dallo SharedPreferences Android.</summary>
        public static void RestoreFromAndroid(bool on)
        {
            Initialize();
            if (_enabled == on) return;
            _enabled = on;
            PlayerPrefs.SetInt(PrefKey, on ? 1 : 0);
            PlayerPrefs.Save();
        }

        private static void ReloadWorld()
        {
            try
            {
                var cw = CityChunkedWorld.Instance;
                if (cw == null || !cw.PlayerSpawned || cw.Manager == null) return;
                var game = Game.Instance;
                if (game != null && game.IsDriving) return;
                if (Interior.InteriorManager.Instance != null &&
                    Interior.InteriorManager.Instance.IsInside) return;
                cw.Manager.UnloadAll();
            }
            catch (Exception e)
            {
                OsmDiag.Log("[CityLiving] reload non riuscito: " + e.Message);
            }
        }

        private static void SendState(bool on)
        {
            try
            {
                string json = "{\"enabled\":" + (on ? "true" : "false") +
                    ",\"place\":\"" + PlaceRoot + "edifici reali\"}";
                Huntix.Bridge.UnityBridge.SendMessageToAndroid(BridgeEvent, json);
            }
            catch (Exception e)
            {
                OsmDiag.Log("[CityLiving] bridge: " + e.Message);
            }
        }

        /// <summary>Sceglie il prefab reale per il record OSM. Le case
        /// configurate nel registro visite restano intatte (hanno gia' un
        /// guscio eroe e coordinate Android dedicate).</summary>
        public static bool TryPick(TileBuildingRec b, out string kind,
            out string interior, out GameObject prefab)
        {
            kind = null;
            interior = null;
            prefab = null;
            if (!Enabled || b == null) return false;
            if (City.Interior.Visit.VisitInteriorRegistry.IsConfigured(b.id)) return false;

            int index = PickIndex(b);
            if (index < 0 || index >= Types.Length) return false;
            kind = Types[index];
            interior = Interiors[index];
            GameObject go;
            if (!_cache.TryGetValue(kind, out go))
            {
                go = Resources.Load<GameObject>("CityLiving/Buildings/" + kind);
                _cache[kind] = go;
                OsmDiag.LogDebug("[CityLiving] prefab " + kind + " trovato=" + (go != null));
            }
            prefab = go;
            return prefab != null;
        }

        private static int PickIndex(TileBuildingRec b)
        {
            string name = b.nm ?? "";
            // Il nome della via/attività e' l'indizio piu' forte: una
            // "Pizzeria Da..." deve davvero diventare una pizzeria.
            if (Has(name, "pizz")) return 2;
            if (Has(name, "panific", "forno", "bakery")) return 3;
            if (Has(name, "bar", "caff", "cafe", "trattoria", "ristorante")) return 1;
            if (Has(name, "scuola", "liceo", "universit")) return 4;
            if (Has(name, "osped", "clinic", "ambulator")) return 5;
            if (Has(name, "cinema", "teatr")) return 6;
            if (Has(name, "dentist")) return 7;
            if (Has(name, "officin", "riparaz", "car repair")) return 8;
            if (Has(name, "sala giochi", "game")) return 9;
            if (Has(name, "scommess", "bet")) return 10;
            if (Has(name, "autorimess", "garage", "parchegg")) return 11;
            if (Has(name, "casa", "residen", "via", "viale", "piazza")) return 0;

            string t = b.t ?? "";
            if (Has(t, "hospital", "clinic")) return 5;
            if (Has(t, "school", "university", "college")) return 4;
            if (Has(t, "commercial", "retail", "shop")) return 1 + (int)(Hash(b.id) % 3);
            if (Has(t, "industrial", "warehouse")) return 8;
            if (Has(t, "garage", "parking")) return 11;

            // Quartiere vivo: la maggioranza sono case, il resto sono
            // attività. La ripartizione e' stabile per id OSM.
            int v = (int)(Hash(b.id) % 100);
            if (v < 42) return 0;
            if (v < 54) return 1;
            if (v < 62) return 2;
            if (v < 68) return 3;
            if (v < 74) return 8;
            if (v < 79) return 11;
            if (v < 83) return 10;
            if (v < 87) return 9;
            if (v < 91) return 7;
            if (v < 95) return 6;
            if (v < 98) return 4;
            return 5;
        }

        private static bool Has(string value, params string[] keys)
        {
            if (string.IsNullOrEmpty(value)) return false;
            for (int i = 0; i < keys.Length; i++)
                if (value.IndexOf(keys[i], StringComparison.OrdinalIgnoreCase) >= 0) return true;
            return false;
        }

        private static uint Hash(long id)
        {
            uint x = (uint)id;
            x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
            return x;
        }

        public static string Label(string kind, long id)
        {
            if (string.IsNullOrEmpty(kind)) return "Casa " + id;
            switch (kind)
            {
                case "Bar": return "Bar " + id;
                case "Pizzeria": return "Pizzeria " + id;
                case "Panificio": return "Panificio " + id;
                case "Scuola": return "Scuola " + id;
                case "Ospedale": return "Ospedale " + id;
                case "Cinema": return "Cinema " + id;
                case "Dentista": return "Studio dentistico " + id;
                case "Officina": return "Officina " + id;
                case "SalaGiochi": return "Sala giochi " + id;
                case "Scommesse": return "Agenzia scommesse " + id;
                case "Autorimessa": return "Autorimessa " + id;
                default: return "Casa " + id;
            }
        }

        public static float SuggestedHeight(string kind, float w, float d, float fallback)
        {
            float m = Mathf.Min(w, d);
            if (kind == "Scuola" || kind == "Ospedale") return Mathf.Max(fallback, 17f + m * 0.2f);
            if (kind == "Cinema" || kind == "Autorimessa") return Mathf.Max(fallback, 14f + m * 0.15f);
            if (kind == "Casa") return Mathf.Max(fallback, 6f + m * 0.15f);
            return Mathf.Max(fallback, 9f + m * 0.18f);
        }

        /// <summary>Riflesso uova: un solo uovo per tipo di edificio per
        /// sessione, piazzato DAVANTI ALL'EDIFICIO REALE (non accanto al
        /// player). Luogo e coordinate viaggiano su FeatureEggHidden.</summary>
        public static void NoteSpawned(string kind, TileBuildingRec b, Vector3 at)
        {
            if (string.IsNullOrEmpty(kind) || !_eggs.Add(kind)) return;
            if (Game.Instance == null) return;
            string key = "city-living->" + kind.ToLowerInvariant();
            if (!VegetationFeatureBridge.MarkEgg(key)) return;
            string street = b != null && !string.IsNullOrEmpty(b.nm) ? b.nm : "via OSM";
            string place = PlaceRoot + kind.ToLowerInvariant() + "→" + street;
            Game.Instance.GrantVegetationEgg(key, "Uovo del " + Label(kind, 0), at, place);
            if (SessionTelemetry.Instance != null)
                SessionTelemetry.Instance.Mark("city-living egg=%s", kind);
        }
    }
}
