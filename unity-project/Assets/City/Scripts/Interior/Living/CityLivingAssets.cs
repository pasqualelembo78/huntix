using System;
using System.Collections.Generic;
using UnityEngine;

namespace City.Interior.Living
{
    /// <summary>
    /// CITTÀ VIVA (29/11/2026) — adapter additivo per gli asset FREE scelti:
    ///  - DOLLHOUSE FREE (ForgeWorks): arredi interni;
    ///  - City Traffic Lights Pack (Tarbo Studios): semafori;
    ///  - Wooden Park Bench (NobleSavageLLC): panchine.
    ///
    /// Questi asset NON sono nel repository (richiedono import da My Assets
    /// con account Unity). Il codice li carica da Resources se presenti e
    /// usa SEMPRE un fallback procedurale leggero: il gioco resta giocabile
    /// anche senza importarli. Nessun asset viene redistribuito.
    ///
    /// Cartelle attese (crearle importando i prefab):
    ///   Resources/CityLiving/Dollhouse/
    ///   Resources/CityLiving/Traffic/
    ///   Resources/CityLiving/Bench/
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

        // Parole chiave per il match dei prefab DOLLHOUSE (nomi non noti
        // finché l'asset non viene importato: match case-insensitive).
        private static readonly string[] DollhouseKeywords =
        {
            "drawer", "cabinet", "oven", "chair", "table", "bed",
            "sofa", "shelf", "counter", "bar", "lamp", "fridge",
            "cassetto", "armadio", "forno", "sedia", "tavolo", "letto",
        };

        private static GameObject[] _dollhouse;
        private static GameObject[] _traffic;
        private static GameObject[] _bench;
        private static bool _loaded;

        private static void LoadAll()
        {
            if (_loaded) return;
            _loaded = true;
            _dollhouse = Resources.LoadAll<GameObject>(DollhouseFolder);
            _traffic = Resources.LoadAll<GameObject>(TrafficFolder);
            _bench = Resources.LoadAll<GameObject>(BenchFolder);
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
