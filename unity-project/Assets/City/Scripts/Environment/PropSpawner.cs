using System;
using System.Collections.Generic;
using UnityEngine;
using City.OSM;
using City.Interior;

namespace City.Environment
{
    /// <summary>
    /// Arredo urbano interattivo deterministico per chunk (stesso schema di
    /// NPCPopulator): panchine/fontanelle/cestini campionati lungo i lati dei
    /// marciapiedi + POI commerciali ricavati dai nomi/tipo degli edifici OSM
    /// (bar, farmacie, banche/ATM). Tutto tappabile via TouchInputHandler.
    /// </summary>
    public static class PropSpawner
    {
        private const float Y_SIDEWALK = 0.12f;
        private const float SIDEWALK_W = 1.8f;
        private const int MaxPoisPerChunk = 6;
        // distanza minima di spawn dai portali d'ingresso: le panchine
        // (collider solidi) non devono mai bloccare l'accesso a una porta.
        private const float PORTA_RADIUS = 4f;
        private const float PORTA_RADIUS2 = PORTA_RADIUS * PORTA_RADIUS;

        private static float GroundY(ChunkData chunk, Vector3 local)
        {
            return TileElevation.HeightAtWorld(
                chunk.root.transform.position + new Vector3(local.x, 0f, local.z));
        }

        private static readonly HashSet<string> UrbanHw = new HashSet<string>
        {
            "primary", "secondary", "tertiary", "residential",
            "unclassified", "living_street", "service", "pedestrian"
        };

        public static void Populate(ChunkData chunk,
            Func<GeoLL, Vector3> toLocal, Rect bounds)
        {
            if (chunk.geo == null || chunk.root == null) return;
            int seed = chunk.index.x * 92837111 ^ chunk.index.y * 689287499;
            var rng = new System.Random(seed);

            var root = new GameObject("Props");
            root.transform.SetParent(chunk.root.transform, false);

            // raccoglie le posizioni dei portali d'ingresso gia' costruiti
            // nella sezione EDIFICI: i prop solidi non devono spawnare nell'
            // area davanti alle porte (bloccherebbero l'accesso).
            List<Vector3> portaPos = CollectDoorPositions(chunk);

            int n = 0;
            n += SpawnStreetProps(chunk, rng, root.transform, toLocal, portaPos);
            n += SpawnBuildingPois(chunk, rng, root.transform, toLocal, bounds, portaPos);
            if (n > 0)
                OsmDiag.Log("[Props] " + chunk.key + ": " + n + " oggetti");
        }

        private static List<Vector3> CollectDoorPositions(ChunkData chunk)
        {
            var list = new List<Vector3>();
            if (chunk.buildingsGo == null) return list;
            var entrances = chunk.buildingsGo.GetComponentsInChildren<BuildingEntrance>(true);
            for (int i = 0; i < entrances.Length; i++)
                list.Add(entrances[i].transform.position);
            return list;
        }

        // ── panchine / fontanelle / cestini ─────────────────────

        private static int SpawnStreetProps(ChunkData chunk,
            System.Random rng, Transform parent, Func<GeoLL, Vector3> toLocal,
            List<Vector3> portaPos)
        {
            var roads = chunk.geo.roads;
            if (roads == null || roads.Length == 0) return 0;

            var points = new List<Vector3>();
            var dirs = new List<Vector3>();

            foreach (var road in roads)
            {
                if (road?.pts == null || road.pts.Length < 2) continue;
                string hw = road.hw ?? "";
                if (!UrbanHw.Contains(hw)) continue;

                for (int i = 0; i < road.pts.Length - 1; i++)
                {
                    GeoLL A = road.pts[i], B = road.pts[i + 1];
                    Vector3 a = toLocal(A);
                    Vector3 b = toLocal(B);
                    Vector3 seg = b - a;
                    seg.y = 0f;
                    float len = seg.magnitude;
                    if (len < 8f) continue;
                    Vector3 dir = seg / len;
                    // normale del lato sinistro della strada
                    Vector3 side = new Vector3(-dir.z, 0f, dir.x);
                    // La carreggiata NON e' larga 1.8 m: residential e' 6 m,
                    // primary 10 m. Il vecchio offset fisso (SIDEWALK_W+0.55)
                    // piazzava panchine e cestini SULL'ASFALTO. Ora il punto
                    // e' al centro del marciapiede reale disegnato dal
                    // RoadRenderer: meta carreggiata + gap cordolo + meta
                    // marciapiede, con lo stesso gap (0.15f) del renderer.
                    float roadHalf = RoadRenderer.RoadWidth(road.hw) * 0.5f;
                    float curbGap = 0.15f;
                    float sidewalkOffset = roadHalf + curbGap + SIDEWALK_W * 0.5f;

                    for (float t = 15f; t < len - 6f; t += 32f)
                    {
                        Vector3 p = a + dir * t + side * sidewalkOffset;
                        if (!FarFromDoors(p, portaPos)) continue;
                        p.y = Y_SIDEWALK + GroundY(chunk, p);
                        points.Add(p);
                        dirs.Add(-side);
                    }
                }
            }
            if (points.Count == 0) return 0;

            int placed = 0;
            int benches = rng.NextDouble() < 0.6 ? 1 + rng.Next(2) : 0;
            int bins = rng.NextDouble() < 0.65 ? 1 + rng.Next(2) : 0;
            int fountains = rng.NextDouble() < 0.18 ? 1 : 0;
            placed += Take(points, dirs, rng, benches, parent, BuildBench);
            placed += Take(points, dirs, rng, bins, parent, BuildBin);
            placed += Take(points, dirs, rng, fountains, parent, BuildFountain);
            City.Cinematic.CinematicGraphics.PlaceLamps(parent, points, dirs);
            City.Cinematic.CinematicGraphics.PlaceRawProps(parent, points, dirs);
            return placed;
        }

        private static int Take(List<Vector3> pts, List<Vector3> dirs,
            System.Random rng, int count, Transform parent,
            Func<Transform, Vector3, Quaternion, GameObject> builder)
        {
            int placed = 0;
            for (int k = 0; k < count && pts.Count > 0; k++)
            {
                int idx = rng.Next(pts.Count);
                Vector3 fwd = dirs[idx];
                fwd.y = 0f;
                if (fwd.sqrMagnitude < 0.001f) fwd = Vector3.forward;
                GameObject go = builder(parent, pts[idx],
                    Quaternion.LookRotation(fwd, Vector3.up));
                placed++;
                    pts.RemoveAt(idx);
                    dirs.RemoveAt(idx);
                }
            return placed;
        }

        /// <summary>Vero se il punto e' a piu' di PORTA_RADIUS (in pianta, x/z)
        /// da ogni portale d'ingresso: i prop solidi non bloccano le porte.</summary>
        private static bool FarFromDoors(Vector3 p, List<Vector3> portaPos)
        {
            if (portaPos == null) return true;
            for (int i = 0; i < portaPos.Count; i++)
            {
                float dx = p.x - portaPos[i].x;
                float dz = p.z - portaPos[i].z;
                if (dx * dx + dz * dz < PORTA_RADIUS2) return false;
            }
            return true;
        }

        // ── POI dagli edifici OSM ───────────────────────────────

        private static int SpawnBuildingPois(ChunkData chunk,
            System.Random rng, Transform parent,
            Func<GeoLL, Vector3> toLocal, Rect bounds,
            List<Vector3> portaPos)
        {
            var buildings = chunk.geo.buildings;
            if (buildings == null) return 0;

            int placed = 0;
            foreach (var b in buildings)
            {
                if (placed >= MaxPoisPerChunk) break;
                if (b?.c == null || b.c.Length < 2 || b.d == null || b.d.Length < 2)
                    continue;

                InteractableProp.Kind? kind = Classify(b.t, b.nm, rng);
                if (kind == null) continue;

                try
                {
                    var ll = new GeoLL { a = b.c[0], o = b.c[1] };
                    Vector3 p = toLocal(ll);
                    if (!bounds.Contains(new Vector2(p.x, p.z))) continue;

                    // davanti all'edificio lungo l'asse profondita', ruotato
                    Vector3 front = Quaternion.Euler(0f, b.r, 0f) *
                        Vector3.forward * (b.d[1] * 0.5f + 1.5f);
                    Vector3 pos = p + front;
                    pos.y = 0.05f + GroundY(chunk, pos);
                    Quaternion facing = Quaternion.Euler(0f, b.r + 180f, 0f);

                    // Il punto centrale della facciata è dove BuildingPlacer
                    // mette il portale d'ingresso: un POI SOLIDO proprio li'
                    // (a 1.5 m dal muro) la rende inavvicinabile. Se cade nel
                    // raggio porta lo sposto a lato della facciata (lato
                    // deterministico da b.id); se l'edificio è troppo stretto
                    // per spostarlo senza ostruire comunque la porta, il
                    // collider diventa trigger (non solido) e l'accesso resta
                    // libero.
                    if (!FarFromDoors(pos, portaPos))
                    {
                        float halfW = Mathf.Max(b.d[0], 1.5f) * 0.5f;
                        float side = (b.id % 2) == 0 ? -1f : 1f;
                        // a filo col bordo della facciata: porta sempre libera
                        float sideX = halfW - 0.85f;
                        if (sideX >= 2.6f)
                        {
                            Vector3 shifted = pos +
                                Quaternion.Euler(0f, b.r, 0f) *
                                Vector3.right * side * sideX;
                            if (bounds.Contains(new Vector2(shifted.x, shifted.z)))
                            {
                                BuildPoi(parent, shifted, facing, kind.Value, true);
                                placed++;
                                continue;
                            }
                        }
                        BuildPoi(parent, pos, facing, kind.Value, false);
                        placed++;
                        continue;
                    }

                    BuildPoi(parent, pos, facing, kind.Value, true);
                    placed++;
                }
                catch (Exception)
                {
                    // un dato anomalo non costa il chunk
                }
            }
            return placed;
        }

        private static InteractableProp.Kind? Classify(string type, string nm,
            System.Random rng)
        {
            string s = (nm ?? "").ToLowerInvariant();
            if (s.Contains("farmacia") || s.Contains("parafarm") ||
                s.Contains("pharmacy"))
                return InteractableProp.Kind.Pharmacy;
            if (s.Contains("banca") || s.Contains("bancomat") ||
                s.Contains("atm") || s.Contains("poste") || type == "bank")
                return InteractableProp.Kind.Atm;
            if (s.StartsWith("bar") || s.Contains(" bar ") ||
                s.Contains("caff") || s.Contains("cafe") ||
                s.Contains("pub") || s.Contains("ristorant") ||
                s.Contains("pizzeria") || s.Contains("gelater") ||
                s.Contains("trattoria"))
                return InteractableProp.Kind.Cafe;
            return null;
        }

        // ── costruttori dei prop ────────────────────────────────

        private static GameObject BuildBench(Transform parent, Vector3 pos,
            Quaternion rot)
        {
            var go = Base("Bench", pos, rot, false);
            AddBox(go, new Vector3(1.7f, 0.95f, 0.65f), new Vector3(0f, 0.47f, 0f));

            Part(go, new Vector3(1.7f, 0.09f, 0.55f),
                new Vector3(0f, 0.45f, 0f),
                new Color(0.55f, 0.38f, 0.22f));
            Part(go, new Vector3(1.7f, 0.5f, 0.07f),
                new Vector3(0f, 0.75f, -0.26f),
                new Color(0.55f, 0.38f, 0.22f));
            Tag(go, InteractableProp.Kind.Bench, "\ud83e\ude91 Panchina", "Siediti");
            Attach(parent, go);
            return go;
        }

        private static GameObject BuildBin(Transform parent, Vector3 pos,
            Quaternion rot)
        {
            var go = Base("Bin", pos, rot, true);
            var body = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
            UnityEngine.Object.Destroy(body.GetComponent<Collider>());
            body.transform.SetParent(go.transform, false);
            body.transform.localScale = new Vector3(0.55f, 0.45f, 0.55f);
            body.transform.localPosition = new Vector3(0f, 0.45f, 0f);
            Paint(body, new Color(0.16f, 0.35f, 0.25f));
            Tag(go, InteractableProp.Kind.Bin,
                "\ud83d\uddd1\ufe0f Cestino", "Butta i rifiuti");
            Attach(parent, go);
            return go;
        }

        private static GameObject BuildFountain(Transform parent, Vector3 pos,
            Quaternion rot)
        {
            var go = Base("Fountain", pos, rot, true);
            var base_ = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
            UnityEngine.Object.Destroy(base_.GetComponent<Collider>());
            base_.transform.SetParent(go.transform, false);
            base_.transform.localScale = new Vector3(1f, 0.4f, 1f);
            base_.transform.localPosition = new Vector3(0f, 0.4f, 0f);
            Paint(base_, new Color(0.6f, 0.62f, 0.65f));

            var water = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
            UnityEngine.Object.Destroy(water.GetComponent<Collider>());
            water.transform.SetParent(go.transform, false);
            water.transform.localScale = new Vector3(0.78f, 0.36f, 0.78f);
            water.transform.localPosition = new Vector3(0f, 0.42f, 0f);
            Paint(water, new Color(0.25f, 0.55f, 0.9f, 0.9f));

            Tag(go, InteractableProp.Kind.Fountain,
                "Fontanella", "Bevi (+8 energia)");
            Attach(parent, go);
            return go;
        }

        private static void BuildPoi(Transform parent, Vector3 pos,
            Quaternion rot, InteractableProp.Kind kind, bool solid)
        {
            string name = kind == InteractableProp.Kind.Cafe ? "Cafe"
                : kind == InteractableProp.Kind.Pharmacy ? "Pharmacy" : "Atm";
            // solido=false (edificio troppo stretto, non si può spostare il
            // POI lontano dalla porta): il collider resta un trigger, così il
            // POI è ancora tappabile ma non blocca l'ingresso.
            var go = Base(name, pos, rot, !solid);

            var pole = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
            UnityEngine.Object.Destroy(pole.GetComponent<Collider>());
            pole.transform.SetParent(go.transform, false);
            pole.transform.localScale = new Vector3(0.12f, 0.9f, 0.12f);
            pole.transform.localPosition = new Vector3(0f, 0.9f, 0f);

            Color c;
            string title, action;
            if (kind == InteractableProp.Kind.Cafe)
            {
                c = new Color(0.95f, 0.62f, 0.15f);
                title = "Bar";
                action = "Caff\u00e8 2\u20ac \u00b7 Aperitivo 5\u20ac";
            }
            else if (kind == InteractableProp.Kind.Pharmacy)
            {
                c = new Color(0.85f, 0.2f, 0.25f);
                title = "Farmacia";
                action = "Kit 8\u20ac (+25 energia)";
            }
            else
            {
                c = new Color(0.2f, 0.45f, 0.9f);
                title = "\ud83c\udfe6 ATM";
                action = "Gestisci denaro";
            }

            var disc = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
            UnityEngine.Object.Destroy(disc.GetComponent<Collider>());
            disc.transform.SetParent(go.transform, false);
            disc.transform.localScale = new Vector3(0.7f, 0.05f, 0.7f);
            disc.transform.localPosition = new Vector3(0f, 1.85f, 0f);
            Paint(disc, c);
            Paint(pole, new Color(0.75f, 0.76f, 0.78f));

            // vetrina rompibile davanti al cartello (solo bar/farmacia) e
            // collider: solo la variante solida li mette, quella trigger no
            if (solid)
            {
                AddBox(go, new Vector3(1.6f, 2.4f, 1.6f), new Vector3(0f, 1.2f, 0f));
                if (kind == InteractableProp.Kind.Cafe ||
                    kind == InteractableProp.Kind.Pharmacy)
                {
                    var win = GameObject.CreatePrimitive(PrimitiveType.Cube);
                    UnityEngine.Object.Destroy(win.GetComponent<Collider>());
                    win.transform.SetParent(go.transform, false);
                    win.transform.localPosition = new Vector3(0f, 1.15f, 0.55f);
                    win.transform.localScale = new Vector3(1.7f, 1.35f, 0.07f);
                    var bw = win.AddComponent<City.Environment.BreakableWindow>();
                    go.GetComponent<InteractableProp>().Window = bw;
                }
            }
            else
            {
                var col = go.GetComponent<BoxCollider>();
                col.isTrigger = true;
                col.size = new Vector3(1.6f, 2.4f, 1.6f);
                col.center = new Vector3(0f, 1.2f, 0f);
            }

            Tag(go, kind, title, action);
            Attach(parent, go);

            // CITTÀ VIVA (Fase 2): un piccolo oggetto REALE degli asset FREE
            // accanto all'insegna (menu/stampellato). Solo sui POI solidi,
            // spostato di lato rispetto alla porta e senza collider, quindi
            // l'ingresso resta percorribile come prima.
            if (solid && (kind == InteractableProp.Kind.Cafe ||
                          kind == InteractableProp.Kind.Pharmacy))
            {
                try
                {
                    City.Interior.Living.StoreAssetDecorator.PlaceExteriorProp(
                        parent, pos, rot,
                        kind == InteractableProp.Kind.Pharmacy);
                }
                catch (Exception e)
                {
                    Debug.LogWarning("[CityLiving] prop esterno non caricato: " +
                        e.Message);
                }
            }
        }

        // ── helper ──────────────────────────────────────────────

        private static GameObject Base(string name, Vector3 pos, Quaternion rot,
            bool triggerCollider)
        {
            var go = new GameObject(name);
            go.transform.position = pos;
            go.transform.rotation = rot;
            var col = go.AddComponent<BoxCollider>();
            col.isTrigger = triggerCollider;
            col.size = triggerCollider
                ? new Vector3(1.5f, 2.2f, 1.5f)
                : new Vector3(1.7f, 0.95f, 0.65f);
            col.center = triggerCollider
                ? new Vector3(0f, 1.1f, 0f)
                : new Vector3(0f, 0.47f, 0f);
            return go;
        }

        private static void AddBox(GameObject go, Vector3 size, Vector3 center)
        {
            var col = go.GetComponent<BoxCollider>();
            if (col == null) col = go.AddComponent<BoxCollider>();
            col.isTrigger = false;
            col.size = size;
            col.center = center;
        }

        private static void Tag(GameObject go, InteractableProp.Kind kind,
            string title, string action)
        {
            var ip = go.AddComponent<InteractableProp>();
            ip.kind = kind;
            ip.title = title;
            ip.action = action;
        }

        private static void Attach(Transform parent, GameObject go)
        {
            // true: preserva la posizione mondiale gia' impostata
            if (parent != null) go.transform.SetParent(parent, true);
        }

        private static GameObject Part(GameObject parentGo, Vector3 scale,
            Vector3 localPos, Color c)
        {
            var cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
            UnityEngine.Object.Destroy(cube.GetComponent<Collider>());
            cube.transform.SetParent(parentGo.transform, false);
            cube.transform.localScale = scale;
            cube.transform.localPosition = localPos;
            Paint(cube, c);
            return cube;
        }

        private static void Paint(GameObject go, Color c)
        {
            var r = go.GetComponent<Renderer>();
            if (r == null) return;
            var mats = r.sharedMaterials;
            for (int i = 0; i < mats.Length; i++)
            {
                Material m = new Material(Shader.Find("Sprites/Default"));
                m.color = c;
                mats[i] = m;
            }
            r.sharedMaterials = mats;
        }
    }
}
