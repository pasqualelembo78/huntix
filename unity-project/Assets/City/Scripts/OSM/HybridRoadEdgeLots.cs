// MODALITÀ IBRIDA (29/11/2026) — LAYER ADDITIVO, DISATTIVATO DI DEFAULT.
// Il mondo reale resta la fonte di verità per STRADE, CIVICI, POI e DEM;
// solo i VOLUMI ABITATIVI vengono generati lungo il ciglio (~500 mq, 4 piani).
// Nessun tile/geo/graph viene modificato: i record sintetici vivono solo in
// memoria durante il build del chunk. Le case OSM restano nei dati e tornano
// a comparire spegnendo questa opzione (FictionalCityWorld e il mondo reale
// non vengono né sostituiti né disattivati).
using System;
using System.Collections.Generic;
using UnityEngine;
using Huntix.Bridge;
using City.Diagnostics;
using City.UI;

namespace City.OSM
{
    /// <summary>
    /// Strade vere OSM + palazzi grandi generati sul ciglio. Chiave stabile
    /// (tile + via + progressivo), bridge bidirezionale con Android e uovo con
    /// posizione testuale/coordinate nel salone del primo lotto del chunk.
    /// </summary>
    public static class HybridRoadEdgeLots
    {
        public const string PrefKey = "huntix_hybrid_lots";
        public const string BridgeEvent = "HybridLotsChanged";
        public const string PlaceRoot = "città→ibrido→";

        // Lotto ~22 x 24 m = 528 mq: un solo volume grande invece di decine
        // di scatole da 6-20 mq. La porta resta sul lato strada.
        public const float LotWidthM = 22f;
        public const float LotDepthM = 24f;
        public const float StepM = 27f;
        public const float EndMarginM = 14f;
        public const float SetbackM = 1.5f;
        public const float CoversRadiusM = 17f;
        public const float ParkAvoidRadiusM = 42f;
        public const int MaxLotsPerChunk = 40;
        public const int MaxEnterablePerChunk = 24;

        public sealed class Lot
        {
            public TileBuildingRec rec;
            public Vector3 pos;
            public string street = "";
            public string civic = "";
            public string eggKey = "";
        }

        private static bool _initialized;
        private static bool _enabled;

        /// <summary>Default spento: nessun cambiamento ai comportamenti
        /// esistenti finché il giocatore non attiva esplicitamente l'opzione.</summary>
        public static bool Enabled
        {
            get { Initialize(); return _enabled; }
        }

        public static void Initialize()
        {
            if (_initialized) return;
            _initialized = true;
            _enabled = PlayerPrefs.GetInt(PrefKey, 0) == 1;
        }

        /// <summary>Attivazione dal menu (notify=true) o ripristino da Android
        /// (notify=false). Il ripristino non manda eventi e non regala uova.</summary>
        public static void SetEnabled(bool on, bool notify)
        {
            Initialize();
            bool changed = _enabled != on;
            _enabled = on;
            PlayerPrefs.SetInt(PrefKey, on ? 1 : 0);
            PlayerPrefs.Save();

            if (SessionTelemetry.Instance != null)
                SessionTelemetry.Instance.Mark("hybrid-lots=%s", on ? "on" : "off");

            if (notify)
            {
                SendState(on);
                if (UIManager.Instance != null)
                    UIManager.Instance.ShowToast(on
                        ? "Mondo ibrido: strade reali, case grandi (ricarico i quartieri)"
                        : "Mondo reale: case OSM originali (ricarico i quartieri)");
                ReloadLoadedWorld();
            }
            else if (changed && UIManager.Instance != null && on)
            {
                UIManager.Instance.ShowToast("Mondo ibrido ripristinato da Android");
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

        private static void ReloadLoadedWorld()
        {
            try
            {
                var game = Game.Instance;
                var cw = CityChunkedWorld.Instance;
                if (cw == null || !cw.PlayerSpawned || cw.Manager == null) return;
                // Non smontare il mondo mentre si è in auto o dentro una casa:
                // il player finirebbe fuori dal collision delle case aperte.
                if (game != null && game.IsDriving) return;
                if (Interior.InteriorManager.Instance != null &&
                    Interior.InteriorManager.Instance.IsInside) return;
                cw.Manager.UnloadAll();
            }
            catch (System.Exception e)
            {
                OsmDiag.Log("[Ibrido] reload non riuscito: " + e.Message);
            }
        }

        private static void SendState(bool on)
        {
            string lat = "0", lng = "0";
            if (WorldOrigin.Initialized)
            {
                var g = WorldOrigin.ToGeo(Vector3.zero);
                lat = g.lat.ToString("F6", System.Globalization.CultureInfo.InvariantCulture);
                lng = g.lng.ToString("F6", System.Globalization.CultureInfo.InvariantCulture);
            }
            string json = "{\"enabled\":" + (on ? "true" : "false") +
                ",\"place\":\"" + Escape(PlaceRoot + "strade reali") +
                "\",\"lat\":\"" + lat + "\",\"lng\":\"" + lng +
                "\",\"tsMt\":" + DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() + "}";
            try { UnityBridge.SendMessageToAndroid(BridgeEvent, json); }
            catch (System.Exception e) { OsmDiag.Log("[Ibrido] bridge failed: " + e.Message); }
        }

        /// <summary>Genera i lotti per IL CHUNK CORRENTE. Nessun Video/
        /// network: solo le polilinee già presenti nel geo-document.</summary>
        public static List<Lot> Build(TileGeoDoc geo, Func<GeoLL, Vector3> toLocal,
            Vector3 originWorld, Rect bounds, List<Vector3> poiSpots,
            List<Vector3> protectedSpots, string chunkKey,
            TerrainHeightField heights)
        {
            var lots = new List<Lot>();
            if (!Enabled || geo == null || geo.roads == null || toLocal == null)
                return lots;

            var blocked = new List<Vector3>();
            if (protectedSpots != null) blocked.AddRange(protectedSpots);
            if (poiSpots != null) blocked.AddRange(poiSpots);

            // Parchi/giardini OSM: Centroide del poligono, con raggio piu'
            // largo (un lotto non deve mangiare un parco anche se il centro
            // e' lontano dal ciglio). Nessun file geo viene modificato.
            var parkSpots = new List<Vector3>();
            if (geo.parks != null)
                foreach (var park in geo.parks)
                {
                    if (park == null || park.poly == null || park.poly.Length == 0) continue;
                    Vector3 sum = Vector3.zero;
                    int n = 0;
                    foreach (var v in park.poly)
                    {
                        if (v == null) continue;
                        sum += toLocal(v); n++;
                    }
                    if (n > 0) parkSpots.Add(sum / n);
                }

            using (PerfProbe.Measure("hybrid"))
            {
                for (int r = 0; r < geo.roads.Length && lots.Count < MaxLotsPerChunk; r++)
                {
                    var road = geo.roads[r];
                    if (road == null || road.pts == null || road.pts.Length < 2 ||
                        string.IsNullOrEmpty(road.hw)) continue;
                    // Viadotti/gallerie: niente case appese sull'impalcato.
                    if ((road.br || road.tu) && road.dh) continue;
                    if (!SupportedHighway(road.hw)) continue;

                    float width = RoadRenderer.RoadWidth(road.hw);
                    float ciglio = width * 0.5f + 0.15f + 1.8f + SetbackM;
                    string street = string.IsNullOrEmpty(road.nm) ? "strada OSM" : road.nm;

                    for (int s = 0; s < road.pts.Length - 1 && lots.Count < MaxLotsPerChunk; s++)
                    {
                        Vector3 a = toLocal(road.pts[s]);
                        Vector3 b = toLocal(road.pts[s + 1]);
                        Vector3 dir = b - a;
                        dir.y = 0f;
                        float len = dir.magnitude;
                        if (len < 30f) continue;
                        dir /= len;
                        Vector3 side = new Vector3(-dir.z, 0f, dir.x);
                        int count = Mathf.FloorToInt((len - 2f * EndMarginM) / StepM);
                        if (count <= 0) continue;

                        for (int k = 0; k < count && lots.Count < MaxLotsPerChunk; k++)
                        {
                            float t = EndMarginM + (k + 0.5f) * StepM;
                            int seed = Hash32(r * 7919 + s * 131 + k * 17);
                            bool right = (seed & 1) == 0;
                            // `sign` punta VERSO IL LOTTO, `face` verso la strada:
                            // la porta del prefab è sul +Z locale, quindi b.r
                            // deve allineare +Z a `face`.
                            Vector3 sign = right ? -side : side;
                            Vector3 face = -sign;
                            float yaw = Mathf.Atan2(face.x, face.z) * Mathf.Rad2Deg;
                            Vector3 center = a + dir * t + sign * (ciglio + LotDepthM * 0.5f);
                            if (!FootprintInside(bounds, center, yaw)) continue;
                            if (TooClose(blocked, center, CoversRadiusM)) continue;
                            if (TooClose(parkSpots, center, ParkAvoidRadiusM)) continue;

                            string civic = NearestCivic(geo, toLocal, center);
                            var g = WorldOrigin.Initialized
                                ? WorldOrigin.ToGeo(originWorld + center)
                                : geo.Center();
                            long id = -(1000000000L + (r + 1) * 100000L +
                                        (s + 1) * 1000L + k + 1L);
                            var rec = new TileBuildingRec
                            {
                                id = id,
                                c = new double[] { g.lat, g.lng },
                                d = new float[] { LotWidthM, LotDepthM },
                                r = Mathf.RoundToInt(yaw),
                                // Tag sintetico: più piani in SuggestQuaterniusHeight,
                                // interno "house" in MapInteriorType (default).
                                t = "hybrid-house",
                                nm = street + (string.IsNullOrEmpty(civic) ? "" : " " + civic)
                            };
                            var lot = new Lot
                            {
                                rec = rec,
                                pos = center,
                                street = street,
                                civic = civic,
                                eggKey = chunkKey + "-" + (r + 1) + "-" + (s + 1) + "-" + (k + 1)
                            };
                            lots.Add(lot);
                            blocked.Add(center);
                        }
                    }
                }
            }

            OsmDiag.Log("[Ibrido] " + chunkKey + " lottiGenerati=" + lots.Count +
                " stradeIn=" + geo.roads.Length +
                " quote=" + (heights != null ? "si" : "no"));
            return lots;
        }

        /// <summary>True se un edificio OSM ordinario cade dentro un lotto
        /// generato: in modalità ibrida viene soppresso SOLO quel guscio
        /// (i record restano nei tile e ritornano spegnendo l'opzione).</summary>
        public static bool CoversPoint(List<Lot> lots, Vector3 local)
        {
            if (lots == null) return false;
            for (int i = 0; i < lots.Count; i++)
            {
                var lot = lots[i];
                if (lot == null) continue;
                float dx = local.x - lot.pos.x;
                float dz = local.z - lot.pos.z;
                if (dx * dx + dz * dz < CoversRadiusM * CoversRadiusM) return true;
            }
            return false;
        }

        /// <summary>Riflesso della caccia alle uova: un uovo per chunk, nel
        /// salone del primo palazzo ibrido. Posizione testuale (via + civico)
        /// e coordinate GPS viaggiano sul canale FeatureEggHidden esistente;
        /// Android lo verserà nel diario con EggCapturedInCity.</summary>
        public static void GrantLotEgg(Lot lot, Vector3 originWorld)
        {
            if (lot == null || Game.Instance == null) return;
            string key = "ibrido→" + lot.eggKey;
            if (!VegetationFeatureBridge.MarkEgg(key)) return;
            string place = PlaceRoot + lot.street +
                (string.IsNullOrEmpty(lot.civic) ? "" : " " + lot.civic) + "→salone";
            Vector3 at = originWorld + lot.pos + Vector3.up * 1f;
            Game.Instance.GrantVegetationEgg(key, "Uovo del salone ibrido", at, place);
            if (SessionTelemetry.Instance != null)
                SessionTelemetry.Instance.Mark("hybrid egg=%s", lot.eggKey);
        }

        private static bool SupportedHighway(string hw)
        {
            return hw == "residential" || hw == "living_street" ||
                   hw == "unclassified" || hw == "service" ||
                   hw == "pedestrian" || hw == "tertiary" || hw == "secondary";
        }

        private static bool FootprintInside(Rect bounds, Vector3 c, float yaw)
        {
            float rad = yaw * Mathf.Deg2Rad;
            float cs = Mathf.Cos(rad), sn = Mathf.Sin(rad);
            Vector3 ax = new Vector3(cs, 0f, -sn); // prefab +X dopo rotazione Y
            Vector3 az = new Vector3(sn, 0f, cs);  // prefab +Z (verso la strada)
            for (int ix = -1; ix <= 1; ix += 2)
                for (int iz = -1; iz <= 1; iz += 2)
                {
                    Vector3 p = c + ax * (ix * LotWidthM * 0.5f) +
                                  az * (iz * LotDepthM * 0.5f);
                    if (!bounds.Contains(new Vector2(p.x, p.z))) return false;
                }
            return true;
        }

        private static bool TooClose(List<Vector3> pts, Vector3 p, float radius)
        {
            if (pts == null) return false;
            float r2 = radius * radius;
            for (int i = 0; i < pts.Count; i++)
            {
                float dx = p.x - pts[i].x, dz = p.z - pts[i].z;
                if (dx * dx + dz * dz < r2) return true;
            }
            return false;
        }

        private static string NearestCivic(TileGeoDoc geo,
            Func<GeoLL, Vector3> toLocal, Vector3 center)
        {
            if (geo.addrs == null) return "";
            float best = 30f * 30f;
            string found = "";
            for (int i = 0; i < geo.addrs.Length; i++)
            {
                var ad = geo.addrs[i];
                if (ad == null || string.IsNullOrEmpty(ad.n)) continue;
                Vector3 p = toLocal(new GeoLL { a = ad.a, o = ad.o });
                float dx = p.x - center.x, dz = p.z - center.z;
                float d2 = dx * dx + dz * dz;
                if (d2 >= best) continue;
                best = d2;
                found = (string.IsNullOrEmpty(ad.s) ? "" : ad.s + " ") + ad.n;
            }
            return found;
        }

        private static int Hash32(int x)
        {
            uint v = (uint)x;
            v ^= v >> 16; v *= 0x7feb352d; v ^= v >> 15;
            v *= 0x846ca68b; v ^= v >> 16;
            return (int)(v & 0x7fffffff);
        }

        private static string Escape(string s)
        {
            if (string.IsNullOrEmpty(s)) return "";
            return s.Replace("\\", "\\\\").Replace("\"", "\\\"")
                .Replace("\n", " ").Replace("\r", " ");
        }
    }
}
