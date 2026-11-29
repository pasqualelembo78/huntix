using System.Collections.Generic;
using UnityEngine;

namespace City.OSM
{
    /// <summary>
    /// Vegetazione e arredo del chunk: alberi Kenney (nature kit) sui punti OSM,
    /// parchi come mesh piatta verde dai poligoni semplificati, semafori come
    /// pali minimi. Tutto deterministico dall'id OSM (stesso albero ad ogni load).
    /// </summary>
    public static class VegetationPlacer
    {
        private static GameObject[] _trees;
        private static Material _parkMat;
        private static Material _waterMat;
        private const int MaxTreesPerChunk = 400;

        private static readonly string[] TreeNames =
        {
            "tree_default", "tree_default_dark", "tree_default_fall",
            "tree_cone", "tree_cone_dark", "tree_cone_fall",
            "tree_oak", "tree_oak_dark", "tree_oak_fall",
            "tree_fat", "tree_detailed", "tree_blocks", "tree_palm",
        };

        private static void LoadPrefabs()
        {
            if (_trees != null) return;
            var list = new List<GameObject>();
            foreach (var n in TreeNames)
            {
                var p = Resources.Load<GameObject>("Nature/" + n);
                if (p != null) list.Add(p);
            }
            if (list.Count == 0)
                foreach (var p in Resources.LoadAll<GameObject>("Nature/"))
                    if (p.name.StartsWith("tree_")) list.Add(p);
            _trees = list.ToArray();
        }

        public static void Build(Transform parent, TileGeoDoc geo,
            System.Func<GeoLL, Vector3> toLocal, Rect localBounds)
        {
            LoadPrefabs();

            int placed = 0;
            if (_trees.Length > 0 && geo.trees != null)
            {
                foreach (var t in geo.trees)
                {
                    if (t == null || placed >= MaxTreesPerChunk) break;
                    var p = toLocal(t);
                    if (!localBounds.Contains(new Vector2(p.x, p.z))) continue;
                    int h = Hash(t.a.GetHashCode() ^ t.o.GetHashCode());
                    var tree = UnityEngine.Object.Instantiate(
                        _trees[h % _trees.Length], parent);
                    float elev = TileElevation.HeightAt(t.a, t.o);
                    tree.transform.localPosition = new Vector3(p.x, elev, p.z);
                    float s = 0.8f + (h % 50) / 100f;
                    tree.transform.localScale = Vector3.one * s;
                    tree.transform.localRotation = Quaternion.Euler(0f, h % 360, 0f);
                    placed++;
                }
            }

            if (geo.parks != null)
            {
                foreach (var park in geo.parks)
                {
                    if (park?.poly == null || park.poly.Length < 3) continue;
                    // il parco appartiene a UN solo chunk: quello del suo centroide,
                    // altrimenti ogni chunk della tile lo duplicherebbe
                    float clat = 0f, clng = 0f;
                    for (int i = 0; i < park.poly.Length; i++)
                    { clat += (float)park.poly[i].a; clng += (float)park.poly[i].o; }
                    var cGeo = new GeoLL
                    { a = clat / park.poly.Length, o = clng / park.poly.Length };
                    var cp = toLocal(cGeo);
                    var expanded = new Rect(localBounds.x - 200f, localBounds.y - 200f,
                        localBounds.width + 400f, localBounds.height + 400f);
                    if (!expanded.Contains(new Vector2(cp.x, cp.z))) continue;
                    BuildPark(parent, park, toLocal);
                    BuildParkBenches(parent, park, cp, toLocal);
                }
            }

            if (geo.signals != null)
            {
                int signals = 0;
                foreach (var s in geo.signals)
                {
                    if (s == null || signals >= 60) break;
                    var p = toLocal(s);
                    if (!localBounds.Contains(new Vector2(p.x, p.z))) continue;
                    p.y = TileElevation.HeightAt(s.a, s.o);
                    BuildSignal(parent, p);
                    signals++;
                }
            }
        }

        private static void BuildPark(Transform parent, TileParkRec park,
            System.Func<GeoLL, Vector3> toLocal)
        {
            if (park?.poly == null || park.poly.Length < 3) return;

            bool isWater = park.kd == "water";
            // Quota media del contorno: per i laghi e' la superficie piatta
            // dell'acqua (l'acqua riempie la depressione, non segue ogni
            // pendenza). Per i parchi e' l'ANCHORA del clamp qui sotto.
            float meanElev = 0f;
            for (int i = 0; i < park.poly.Length; i++)
                meanElev += TileElevation.HeightAt(park.poly[i].a, park.poly[i].o);
            meanElev /= park.poly.Length;

            // Su un pendio ripido i vertici DEM distano anche 60+ m fra loro:
            // drappare ogni vertice alla sua quota produrrebbe una PARETE
            // verde verticale che taglia il giocatore (log: 'Parco 558801208'
            // size.y=65 m). Clamp a [media-3, media+3]: i parchi seguono i
            // pendii dolci ma restano quasi piani su quelli ripidi.
            const float ParkSpread = 3f;
            float minElev = meanElev - ParkSpread;
            float maxElev = meanElev + ParkSpread;

            var verts = new List<Vector3>();
            var tris = new List<int>();
            for (int i = 0; i < park.poly.Length; i++)
            {
                var p = toLocal(park.poly[i]);
                float raw = TileElevation.HeightAt(park.poly[i].a, park.poly[i].o);
                float elev = isWater
                    ? meanElev
                    : Mathf.Clamp(raw, minElev, maxElev);
                verts.Add(new Vector3(p.x, elev + 0.02f, p.z));
            }
            if (verts.Count < 3) return;
            // L'ordine dei vertici OSM e' arbitrario: calcolo l'area firmata
            // e scelgo il winding che guarda in su (come il terreno: orario).
            float area2 = 0f;
            for (int i = 0; i < verts.Count; i++)
            {
                var a = verts[i];
                var b = verts[(i + 1) % verts.Count];
                area2 += a.x * b.z - b.x * a.z;
            }
            bool ccw = area2 > 0f;
            for (int i = 1; i < verts.Count - 1; i++)
            {
                if (ccw) { tris.Add(0); tris.Add(i + 1); tris.Add(i); }
                else { tris.Add(0); tris.Add(i); tris.Add(i + 1); }
            }

            var mesh = new Mesh { name = ChunkData.RuntimeMeshPrefix + "parco" };
            mesh.SetVertices(verts);
            mesh.SetTriangles(tris, 0);
            mesh.RecalculateNormals();
            mesh.RecalculateBounds();

            var go = new GameObject("Parco " + park.id,
                typeof(MeshFilter), typeof(MeshRenderer));
            go.transform.SetParent(parent, false);
            go.GetComponent<MeshFilter>().sharedMesh = mesh;
            if (isWater)
            {
                if (_waterMat == null) _waterMat = TerrainChunk.WaterMaterial();
                go.GetComponent<MeshRenderer>().sharedMaterial = _waterMat;
            }
            else
            {
                if (_parkMat == null) _parkMat = TerrainChunk.ParkMaterial();
                go.GetComponent<MeshRenderer>().sharedMaterial = _parkMat;
            }
        }

        /// <summary>Riaggiorna il materiale parchi quando cambia lo switch PBR.</summary>
        public static void RefreshParkMaterial()
        {
            if (_parkMat == null) return;
            City.Cinematic.CinematicGraphics.ApplyPark(_parkMat);
        }

        /// <summary> CITTÀ VIVA: panchine nei parchi OSM. Una o due per parco,
        /// deterministiche dal centroide. Nessun collider (non bloccano il
        /// passaggio) e nessun dato geo toccato. Prefab importato se presente,
        /// altrimenti fallback procedurale in legno. </summary>
        private static void BuildParkBenches(Transform parent, TileParkRec park,
            Vector3 center, System.Func<GeoLL, Vector3> toLocal)
        {
            if (park == null || park.poly == null || park.poly.Length < 3) return;
            int h = Hash(park.poly.Length + (int)(center.x * 13f) +
                (int)(center.z * 17f));
            int count = (h & 1) == 0 ? 1 : 2;
            for (int i = 0; i < count; i++)
            {
                var v = park.poly[(h + i * 3) % park.poly.Length];
                Vector3 edge = toLocal(v);
                Vector3 pos = Vector3.Lerp(center, edge, 0.62f);
                pos.y = TileElevation.HeightAt(v.a, v.o) + 0.02f;
                float yaw = (h % 360) + i * 90f;
                try
                {
                    GameObject prefab = City.Interior.Living.CityLivingAssets.BenchPrefab();
                    if (prefab != null)
                    {
                        GameObject bench = UnityEngine.Object.Instantiate(prefab);
                        bench.transform.SetParent(parent, false);
                        bench.transform.position = pos;
                        bench.transform.rotation = Quaternion.Euler(0f, yaw, 0f);
                        bench.name = "PanchinaParco";
                        City.Interior.Living.CityLivingAssets.NoteImported(
                            "bench", pos + Vector3.up * 0.5f);
                    }
                    else
                    {
                        City.Interior.Living.CityLivingAssets.BuildFallbackBench(
                            parent, pos, yaw);
                    }
                }
                catch (System.Exception e)
                {
                    Debug.LogWarning("[CityLiving] panchina non caricata: " + e.Message);
                }
            }
            // CITTÀ VIVA: fontana reale di Cartoon City FREE in alcuni parchi.
            // Deterministica dall'id del parco, senza collider né luci.
            if (h % 4 == 0)
                PlaceCartoon(parent, "Fountain", center,
                    h % 360f, "FontanaCartoon");
        }

        /// <summary> Istanzia un prefab urbano di Cartoon City FREE se presente.
        /// Nessun collider e nessuna Light: l'arredo non blocca il passaggio e
        /// non aggiunge costi di illuminazione. Riflesso uova una tantum. </summary>
        private static void PlaceCartoon(Transform parent, string hint,
            Vector3 pos, float yaw, string name)
        {
            try
            {
                GameObject prefab =
                    City.Interior.Living.CityLivingAssets.CartoonPrefab(hint);
                if (prefab == null) return;
                GameObject model = UnityEngine.Object.Instantiate(prefab);
                model.transform.SetParent(parent, false);
                model.transform.position = pos;
                model.transform.rotation = Quaternion.Euler(0f, yaw, 0f);
                model.name = name;
                foreach (var c in model.GetComponentsInChildren<Collider>())
                    c.enabled = false;
                foreach (var l in model.GetComponentsInChildren<Light>())
                    l.enabled = false;
                City.Interior.Living.CityLivingAssets.NoteImported(
                    "cartoon", pos + Vector3.up * 1f);
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[CityLiving] arredo cartoon non caricato: " +
                    e.Message);
            }
        }

        private static void BuildSignal(Transform parent, Vector3 p)
        {
            // p.y e' la quota DEM (gia' sollevata dal chiamante): il palo parte
            // da li' e il "semaforo" e' 1.5 m piu' in alto (altezza del palo).
            var pole = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
            pole.name = "Semaforo";
            pole.transform.SetParent(parent, false);
            pole.transform.localPosition = new Vector3(p.x, p.y + 1.5f, p.z);
            pole.transform.localScale = new Vector3(0.12f, 1.5f, 0.12f);

            var head = GameObject.CreatePrimitive(PrimitiveType.Cube);
            head.name = "SemaforoTesta";
            head.transform.SetParent(pole.transform, false);
            head.transform.localPosition = new Vector3(0f, 0.55f, 0.12f);
            head.transform.localScale = new Vector3(1.6f, 4f, 0.8f);

            // CITTÀ VIVA: se l'utente ha importato il City Traffic Lights Pack
            // lo sovrappone al palo minimo (che resta come fallback). Nessun
            // asset viene redistribuito e nessun geo/graph cambia.
            try
            {
                GameObject prefab = City.Interior.Living.CityLivingAssets.TrafficPrefab();
                if (prefab != null)
                {
                    GameObject model = UnityEngine.Object.Instantiate(prefab);
                    model.transform.SetParent(parent, false);
                    model.transform.position = pole.transform.position;
                    model.transform.rotation = Quaternion.identity;
                    model.name = "SemaforoModello";
                    model.transform.localScale = Vector3.one;
                    City.Interior.Living.CityLivingAssets.NoteImported(
                        "traffic", p + Vector3.up * 2.2f);
                }
            }
            catch (System.Exception e)
            {
                Debug.LogWarning("[CityLiving] semaforo modello non caricato: " + e.Message);
            }
            // Una fermata dell'autobus ogni tanti incroci, deterministicamente
            // dalla posizione: pochi oggetti in scena, sempre senza collider.
            if (Hash((int)(p.x * 19f) + (int)(p.z * 23f)) % 13 == 0)
                PlaceCartoon(parent, "Bus_Stop",
                    p + new Vector3(3f, 0f, 0f), 0f, "FermataCartoon");
        }

        private static int Hash(int x)
        {
            uint u = (uint)x;
            u ^= u >> 16; u *= 0x7feb352d; u ^= u >> 15; u *= 0x846ca68b; u ^= u >> 16;
            return (int)(u & 0x7fffffff);
        }
    }
}
