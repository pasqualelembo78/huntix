using System;
using System.Collections.Generic;
using UnityEngine;
using City.Diagnostics;

namespace City.Interior.Living
{
    /// <summary>
    /// CITTÀ VIVA (29/11/2026) — adapter additivo per gli asset FREE scelti:
    ///  - DOLLHOUSE FREE (ForgeWorks): arredi interni;
    ///  - City Traffic Lights Pack (Tarbo Studios): semafori;
    ///  - Wooden Park Bench (NobleSavageLLC): panchine.
    ///
    /// Gli asset sono stati acquisiti con l'account Unity dell'utente e
    /// importati nei rispettivi folder sorgente; qui nella cartella Resources
    /// ci sono solo prefab wrapper con GUID propri. Il codice li carica da
    /// Resources e usa SEMPRE un fallback procedurale leggero: il gioco resta
    /// giocabile anche se l'import venisse rimosso. Nessun asset viene
    /// redistribuito: vedi THIRD_PARTY_NOTICES.md.
    ///
    /// Cartelle usate:
    ///   Resources/CityLiving/Dollhouse/  (arredi ForgeWorks)
    ///   Resources/CityLiving/Traffic/    (semafori Tarbo Studios)
    ///   Resources/CityLiving/Bench/      (panchina NobleSavageLLC)
    ///
    /// Riflesso della caccia alle uova (Mandato): i mobili "contenitore"
    /// (cassetto/forno/armadio) mantengono il nome riconosciuto da
    /// ContainerEgg, che continua a rivelare e catturare le uova col
    /// mini-gioco canonico. Nessun nuovo evento Android.
    /// </summary>
    public static class CityLivingAssets
    {
        private const string Root = "CityLiving/";
        private const string DollhouseFolder = Root + "Dollhouse/";
        private const string TrafficFolder = Root + "Traffic/";
        private const string BenchFolder = Root + "Bench/";
        private const string CartoonFolder = Root + "Cartoon/";
        private const string ShopsFolder = Root + "Shops/";
        private const string DinerFolder = ShopsFolder + "RetroDiner/";
        private const string FastFoodFolder = ShopsFolder + "FastFood/";
        private const string TavernFolder = ShopsFolder + "Tavern/";

        // Parole chiave per il match dei prefab DOLLHOUSE (nomi non noti
        // finché l'asset non viene importato: match case-insensitive).
        private static readonly string[] DollhouseKeywords =
        {
            "drawer", "cabinet", "oven", "chair", "table", "bed",
            "sofa", "shelf", "counter", "bar", "lamp", "fridge",
            "cassetto", "armadio", "forno", "sedia", "tavolo", "letto",
            "light", "lamp",
        };

        private static readonly HashSet<string> _eggs = new HashSet<string>();
        private static GameObject[] _dollhouse;
        private static GameObject[] _traffic;
        private static GameObject[] _bench;
        private static GameObject[] _cartoonProps;
        private static GameObject[] _cartoonBuildings;
        private static GameObject[] _diner;
        private static GameObject[] _fastFood;
        private static GameObject[] _tavern;
        private static bool _loaded;

        private static void LoadAll()
        {
            if (_loaded) return;
            _loaded = true;
            _dollhouse = Resources.LoadAll<GameObject>(DollhouseFolder);
            _traffic = Resources.LoadAll<GameObject>(TrafficFolder);
            _bench = Resources.LoadAll<GameObject>(BenchFolder);
            _cartoonProps = Resources.LoadAll<GameObject>(CartoonFolder + "Props/");
            _cartoonBuildings = Resources.LoadAll<GameObject>(CartoonFolder + "Buildings/");
            _diner = Resources.LoadAll<GameObject>(DinerFolder);
            _fastFood = Resources.LoadAll<GameObject>(FastFoodFolder);
            _tavern = Resources.LoadAll<GameObject>(TavernFolder);
            Debug.Log("[CityLiving] prefab trovati DOLLHOUSE=" +
                (_dollhouse == null ? 0 : _dollhouse.Length) +
                " semafori=" + (_traffic == null ? 0 : _traffic.Length) +
                " panchine=" + (_bench == null ? 0 : _bench.Length));
        }

        /// <summary> Restituisce un prefab DOLLHOUSE il cui nome contiene una
        /// delle parole chiave; null se l'asset non è stato importato.</summary>
        public static GameObject DollhousePrefab(string hint)
        {
            LoadAll();
            if (_dollhouse == null || _dollhouse.Length == 0) return null;
            if (!string.IsNullOrEmpty(hint))
            {
                for (int i = 0; i < _dollhouse.Length; i++)
                {
                    if (_dollhouse[i] != null &&
                        _dollhouse[i].name.IndexOf(hint,
                            StringComparison.OrdinalIgnoreCase) >= 0)
                        return _dollhouse[i];
                }
            }
            for (int i = 0; i < DollhouseKeywords.Length; i++)
                for (int k = 0; k < _dollhouse.Length; k++)
                    if (_dollhouse[k] != null &&
                        _dollhouse[k].name.IndexOf(DollhouseKeywords[i],
                            StringComparison.OrdinalIgnoreCase) >= 0)
                        return _dollhouse[k];
            return _dollhouse[0];
        }

        public static GameObject TrafficPrefab()
        {
            LoadAll();
            if (_traffic == null || _traffic.Length == 0) return null;
            return _traffic[0];
        }

        public static GameObject BenchPrefab()
        {
            LoadAll();
            if (_bench == null || _bench.Length == 0) return null;
            return _bench[0];
        }

        /// <summary> CITTÀ VIVA: prefab reale di Cartoon City FREE (ithappy)
        /// per arredi urbani e palazzi di contorno. Hint = nome del modello
        /// ("Fountain", "Bus_Stop", "Eco_Building"...); null se non importato.
        /// </summary>
        public static GameObject CartoonPrefab(string hint)
        {
            LoadAll();
            if (string.IsNullOrEmpty(hint)) return null;
            GameObject[][] groups = { _cartoonProps, _cartoonBuildings };
            for (int g = 0; g < groups.Length; g++)
            {
                GameObject[] group = groups[g];
                if (group == null) continue;
                for (int i = 0; i < group.Length; i++)
                    if (group[i] != null &&
                        group[i].name.IndexOf(hint,
                            StringComparison.OrdinalIgnoreCase) >= 0)
                        return group[i];
            }
            return null;
        }

        /// <summary> Prefab reale dei tre locali FREE (Retro Diner, Fast Food
        /// Restaurant Kit, Stylized Cozy Tavern). group = diner|fastfood|tavern,
        /// hint = parte del nome del modello. Null se l'asset non e' importato:
        /// i decorator lasciano allora intatti i livelli procedurali esistenti.
        /// </summary>
        public static GameObject ShopPrefab(string group, string hint)
        {
            LoadAll();
            string g = (group ?? "").ToLowerInvariant();
            GameObject[] family;
            if (g == "diner" || g == "bar") family = _diner;
            else if (g == "fastfood" || g == "ristorante") family = _fastFood;
            else if (g == "tavern" || g == "pub") family = _tavern;
            else family = null;
            if (family == null || family.Length == 0) return null;
            if (!string.IsNullOrEmpty(hint))
            {
                for (int i = 0; i < family.Length; i++)
                    if (family[i] != null && family[i].name.IndexOf(hint,
                            StringComparison.OrdinalIgnoreCase) >= 0)
                        return family[i];
            }
            return family[0];
        }

        /// <summary> Istanza un modello Store senza collider (il giocatore in
        /// terza persona deve poter passare) e con materiali convertiti a
        /// URP/Lit: i tre asset dichiarano il Built-in,_non_ URP. La conversione
        /// e' condivisa e una tantum, come per lo stadio di calcio.</summary>
        public static GameObject PlaceModel(GameObject prefab, Transform parent,
            string name, Vector3 pos, Quaternion rot, Vector3 scale, bool worldSpace)
        {
            if (prefab == null || parent == null) return null;
            GameObject go;
            try
            {
                go = UnityEngine.Object.Instantiate(prefab, parent, false);
            }
            catch (Exception e)
            {
                Debug.LogWarning("[CityLiving] prefab " + prefab.name +
                    " non istanziato: " + e.Message);
                return null;
            }
            go.name = name;
            if (worldSpace)
            {
                go.transform.position = pos;
                go.transform.rotation = rot;
            }
            else
            {
                go.transform.localPosition = pos;
                go.transform.localRotation = rot;
            }
            go.transform.localScale = scale;
            var colliders = go.GetComponentsInChildren<Collider>(true);
            for (int i = 0; i < colliders.Length; i++)
                UnityEngine.Object.Destroy(colliders[i]);
            City.Events.VenueMaterials.Apply(go);
            return go;
        }

        /// <summary> Riflesso della caccia alle uova (Mandato): un solo uovo
        /// per tipologia di asset Store, piazzato dove l'oggetto reale e'
        /// stato messo, non addosso al player. Place e coordinate viaggiano
        /// su FeatureEggHidden; la cattura resta EggCapturedInCity.</summary>
        public static void NoteImported(string kind, Vector3 at)
        {
            if (string.IsNullOrEmpty(kind) || !_eggs.Add(kind)) return;
            if (Game.Instance == null) return;
            string key = "store-asset->" + kind;
            if (!VegetationFeatureBridge.MarkEgg(key)) return;
            string nome = kind == "dollhouse" ? "Uovo dell'arredamento" :
                kind == "traffic" ? "Uovo del semaforo" :
                kind == "cartoon" ? "Uovo del quartiere animato" :
                kind == "diner-store" ? "Uovo del ristorante" :
                kind == "fastfood-store" ? "Uovo del fast food" :
                kind == "tavern-store" ? "Uovo della taverna" :
                kind == "farmacia-store" ? "Uovo della farmacia" :
                "Uovo della panchina";
            string place = kind == "diner-store" || kind == "fastfood-store" ||
                kind == "tavern-store" || kind == "farmacia-store"
                ? "città→negozio→" + kind + "→via OSM"
                : "città→arredo→" + kind + "→via OSM";
            Game.Instance.GrantVegetationEgg(key, nome, at, place);
            if (SessionTelemetry.Instance != null)
                SessionTelemetry.Instance.Mark("store asset egg=%s", kind);
        }

        /// <summary> Fallback semaforo: palo + testa + tre luci, senza
        /// texture e senza collider (non blocca il giocatore). Usato solo
        /// quando il prefab importato manca.</summary>
        public static GameObject BuildFallbackSignal(Transform parent, Vector3 pos)
        {
            var root = new GameObject("SemaforoFallback");
            root.transform.SetParent(parent, false);
            root.transform.position = pos;
            Primitive("Palo", root.transform, new Vector3(0f, 2.2f, 0f),
                new Vector3(0.12f, 4.4f, 0.12f), new Color(0.18f, 0.19f, 0.20f));
            Primitive("Testa", root.transform, new Vector3(0f, 4.5f, 0f),
                new Vector3(0.34f, 0.9f, 0.30f), new Color(0.12f, 0.13f, 0.14f));
            Primitive("Rosso", root.transform, new Vector3(0f, 4.78f, 0.16f),
                new Vector3(0.16f, 0.16f, 0.03f), new Color(0.85f, 0.13f, 0.11f));
            Primitive("Giallo", root.transform, new Vector3(0f, 4.50f, 0.16f),
                new Vector3(0.16f, 0.16f, 0.03f), new Color(0.92f, 0.75f, 0.12f));
            Primitive("Verde", root.transform, new Vector3(0f, 4.22f, 0.16f),
                new Vector3(0.16f, 0.16f, 0.03f), new Color(0.16f, 0.68f, 0.24f));
            return root;
        }

        /// <summary> Fallback panchina: seduta e schienale, nessun collider.
        /// La panchina è arredo decorativo: non deve bloccare la camminata.</summary>
        public static GameObject BuildFallbackBench(Transform parent, Vector3 pos,
            float yaw)
        {
            var root = new GameObject("PanchinaFallback");
            root.transform.SetParent(parent, false);
            root.transform.position = pos;
            root.transform.rotation = Quaternion.Euler(0f, yaw, 0f);
            Color legno = new Color(0.42f, 0.28f, 0.16f);
            Primitive("Seduta", root.transform, new Vector3(0f, 0.48f, 0f),
                new Vector3(1.6f, 0.08f, 0.48f), legno);
            Primitive("Schienale", root.transform, new Vector3(0f, 0.82f, -0.2f),
                new Vector3(1.6f, 0.62f, 0.08f), legno);
            Primitive("GambaSX", root.transform, new Vector3(-0.65f, 0.24f, 0f),
                new Vector3(0.09f, 0.48f, 0.40f), new Color(0.20f, 0.20f, 0.22f));
            Primitive("GambaDX", root.transform, new Vector3(0.65f, 0.24f, 0f),
                new Vector3(0.09f, 0.48f, 0.40f), new Color(0.20f, 0.20f, 0.22f));
            return root;
        }

        private static void Primitive(string name, Transform parent,
            Vector3 pos, Vector3 scale, Color color)
        {
            GameObject go = GameObject.CreatePrimitive(PrimitiveType.Cube);
            go.name = name;
            go.transform.SetParent(parent, false);
            go.transform.localPosition = pos;
            go.transform.localScale = scale;
            var col = go.GetComponent<Collider>();
            if (col != null) UnityEngine.Object.Destroy(col);
            var rend = go.GetComponent<Renderer>();
            if (rend != null)
            {
                var mat = new Material(Shader.Find("Universal Render Pipeline/Lit"));
                mat.color = color;
                rend.sharedMaterial = mat;
            }
        }
    }
}
