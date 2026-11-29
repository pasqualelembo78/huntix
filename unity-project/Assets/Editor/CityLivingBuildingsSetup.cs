using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Huntix.EditorTools
{
    /// <summary>
    /// Importa davvero il Downtown City MegaKit (CC0, 315 modelli, texture 2K)
    /// e costruisce i prefab differenziati della città viva: bar, pizzeria,
    /// panificio, scuola, ospedale, cinema, dentista, officina, sale giochi,
    /// scommesse, autorimessa e casa. Ogni prefab usa mesh reali del kit e
    /// materiali URP con le texture originali a piena risoluzione: nessun
    /// cubo e nessun fallback procedurale. I file finiscono in Resources,
    /// quindi entrano nell'AAR/APK anche senza reference in scena.
    /// </summary>
    public static class CityLivingBuildingsSetup
    {
        private const string KitModels = "Assets/Resources/CityLiving/Kit/Models/";
        private const string KitTextures = "Assets/Resources/CityLiving/Kit/Textures/";
        private const string MatRoot = "Assets/Resources/CityLiving/Materials/";
        private const string PrefabRoot = "Assets/Resources/CityLiving/Buildings/";

        private sealed class Part
        {
            public string model;
            public Vector3 pos;
            public Vector3 scale = Vector3.one;
            public float yaw;
            public Part(string m, float x, float y, float z) { model = m; pos = new Vector3(x, y, z); }
        }

        private sealed class Kind
        {
            public string name;       // nome prefab / chiave bridge
            public string label;      // insegna e nome porta (italiano)
            public string interior;   // builder interno esistente
            public string baseModel;
            public Part[] parts;
            public Color tint;
            public bool neon;
        }

        private static readonly Kind[] Kinds =
        {
            new Kind { name="Casa", label="CASA", interior="house", baseModel="Building_Small_1",
                tint=new Color(1f,0.93f,0.84f),
                parts=new[]{ new Part("DoorFrame_Wooden",0f,0f,2.4f), new Part("Door_1",0f,0f,2.5f), new Part("Prop_Planter_Single",-4.5f,0f,3.2f), new Part("Prop_Planter_Single",4.5f,0f,3.2f) } },
            new Kind { name="Bar", label="BAR", interior="bar", baseModel="Building_Small_1",
                tint=new Color(0.92f,0.45f,0.30f),
                parts=new[]{ new Part("DoorFrame_Trim",0f,0f,2.4f), new Part("Door_2",0f,0f,2.5f), new Part("Brick_Inset_Window",-4f,0f,2.3f), new Part("Brick_Inset_Window",4f,0f,2.3f), new Part("Prop_ACUnit",-5.8f,5f,2.5f) } },
            new Kind { name="Pizzeria", label="PIZZERIA", interior="bar", baseModel="Building_Medium_2_001",
                tint=new Color(0.86f,0.31f,0.22f),
                parts=new[]{ new Part("DoorFrame_Trim",0f,0f,0.8f), new Part("Door_2",0f,0f,0.9f), new Part("Brick_Inset_Window",-5f,0f,0.7f), new Part("Brick_Inset_Window",5f,0f,0.7f), new Part("Prop_Planter_Single",-6.5f,0f,1.6f), new Part("Prop_Planter_Single",6.5f,0f,1.6f) } },
            new Kind { name="Panificio", label="PANIFICIO", interior="shop", baseModel="Building_Small_1",
                tint=new Color(1f,0.78f,0.32f),
                parts=new[]{ new Part("DoorFrame_Wooden",0f,0f,2.4f), new Part("Door_2",0f,0f,2.5f), new Part("Brick_Inset_Window",-4f,0f,2.3f), new Part("Prop_Planter_Single",4.5f,0f,3.2f) } },
            new Kind { name="Scuola", label="SCUOLA", interior="school", baseModel="Building_Large_2",
                tint=new Color(0.52f,0.70f,0.92f),
                parts=new[]{ new Part("Entrance_Concrete_2x2",0f,0f,1.0f), new Part("Stairs_Entrance_Concrete",0f,0f,1.6f), new Part("Brick_Column_RedBricks",-6f,0f,1f), new Part("Brick_Column_RedBricks",6f,0f,1f), new Part("Brick_Window_Square_Single",-7f,3f,1f), new Part("Brick_Window_Square_Single",7f,3f,1f) } },
            new Kind { name="Ospedale", label="OSPEDALE", interior="hospital", baseModel="Building_Large_2",
                tint=new Color(0.92f,0.96f,1f),
                parts=new[]{ new Part("Entrance_Concrete_2x2",0f,0f,1.0f), new Part("Stairs_Entrance_Concrete",0f,0f,1.6f), new Part("Metal_FirstFloor_Window",-6f,0f,1f), new Part("Metal_FirstFloor_Window",6f,0f,1f), new Part("Prop_ACUnit",8f,7f,1f) } },
            new Kind { name="Cinema", label="CINEMA", interior="shop", baseModel="Building_Medium_2_001",
                tint=new Color(0.45f,0.30f,0.70f), neon=true,
                parts=new[]{ new Part("DoorFrame_Metal_Single",0f,0f,0.8f), new Part("Door_2",0f,0f,0.9f), new Part("Trim_FirstFloor_Window_001",-5f,0f,0.7f), new Part("Trim_FirstFloor_Window_001",5f,0f,0.7f), new Part("Prop_Bollard",-3f,0f,2f), new Part("Prop_Bollard",3f,0f,2f) } },
            new Kind { name="Dentista", label="DENTISTA", interior="hospital", baseModel="Building_Small_1",
                tint=new Color(0.55f,0.86f,0.95f),
                parts=new[]{ new Part("DoorFrame_Trim",0f,0f,2.4f), new Part("Door_2",0f,0f,2.5f), new Part("Metal_FirstFloor_Window",-4f,0f,2.3f), new Part("Metal_FirstFloor_Window",4f,0f,2.3f) } },
            new Kind { name="Officina", label="OFFICINA", interior="repair", baseModel="Building_Medium_2_001",
                tint=new Color(0.72f,0.72f,0.74f),
                parts=new[]{ new Part("Entrance_Concrete_2x2",0f,0f,0.8f), new Part("Metal_FirstFloor_Wall",-5f,0f,0.7f), new Part("Metal_FirstFloor_Wall",5f,0f,0.7f), new Part("Prop_ACUnit",7f,5f,1f) } },
            new Kind { name="SalaGiochi", label="SALA GIOCHI", interior="shop", baseModel="Building_Small_1",
                tint=new Color(0.78f,0.28f,0.72f), neon=true,
                parts=new[]{ new Part("DoorFrame_Metal_Single",0f,0f,2.4f), new Part("Door_2",0f,0f,2.5f), new Part("Trim_FirstFloor_Window_001",-4f,0f,2.3f), new Part("Trim_FirstFloor_Window_001",4f,0f,2.3f) } },
            new Kind { name="Scommesse", label="SCOMMESSE", interior="shop", baseModel="Building_Small_1",
                tint=new Color(0.30f,0.75f,0.42f), neon=true,
                parts=new[]{ new Part("DoorFrame_Trim",0f,0f,2.4f), new Part("Door_2",0f,0f,2.5f), new Part("Metal_FirstFloor_Window",-4f,0f,2.3f), new Part("Prop_Bollard",3f,0f,2.4f) } },
            new Kind { name="Autorimessa", label="AUTORIMESSA", interior="garage", baseModel="Building_Large_2",
                tint=new Color(0.46f,0.49f,0.53f),
                parts=new[]{ new Part("Entrance_Concrete_2x2",0f,0f,1.0f), new Part("Metal_FirstFloor_Wall",-7f,0f,1f), new Part("Metal_FirstFloor_Wall",7f,0f,1f), new Part("Stairs_Entrance_Concrete",-9f,0f,1.4f) } }
        };

        private static readonly Dictionary<string, string> TextureFor =
            new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
        {
            { "MI_RedBrick", "T_RedBrick_BaseColor" },
            { "MI_RedBrick_Pale", "T_RedBrick_BaseColor" },
            { "MI_Trim", "T_Trim_BaseColor" },
            { "MI_Trim_Green", "T_Trim_BaseColor" },
            { "MI_Trim_Dark", "T_Trim_BaseColor" },
            { "MI_Trim_MetalConcrete", "T_MetalConcrete_BaseColor" },
            { "MI_Concrete", "T_Concrete_BaseColor" },
            { "MI_Asphalt", "T_Concrete_Asphalt_BaseColor" },
            { "MI_InteriorWall", "T_Concrete_BaseColor" },
            { "MI_InteriorFloor", "T_MarbleFloor_BaseColor" },
            { "MI_InteriorRoof", "T_MarbleFloor_BaseColor" },
            { "MI_Glass", "T_lit_interior_1" },
            { "MI_FakeInterior", "T_lit_interior_2" },
            { "MI_FakeInterior_1", "T_lit_interior_1" },
            { "MI_FakeInterior_2", "T_lit_interior_2" },
            { "MI_FakeInterior_3", "T_dark_interior" },
            { "MI_FakeInterior_4", "T_lit_interior_2" },
            { "MI_Dirt", "T_Dirt_BaseColor" },
            { "MI_Ornaments", "T_Ornaments_BaseColor" }
        };

        [MenuItem("Huntix/City Living/Genera edifici reali")]
        public static void Run()
        {
            ConfigureImporters();
            Directory.CreateDirectory(PrefabRoot);
            Directory.CreateDirectory(MatRoot);
            int created = 0;
            foreach (Kind k in Kinds)
            {
                GameObject root = Build(k);
                if (root == null) continue;
                string path = PrefabRoot + k.name + ".prefab";
                PrefabUtility.SaveAsPrefabAsset(root, path);
                UnityEngine.Object.DestroyImmediate(root);
                created++;
                Debug.Log("[CityLivingKit] prefab " + k.name + " -> " + path);
            }
            AssetDatabase.SaveAssets();
            AssetDatabase.Refresh();
            Debug.Log("[CityLivingKit] generati " + created + " edifici reali differenziati");
        }

        private static void ConfigureImporters()
        {
            string[] textures = Directory.GetFiles(KitTextures, "*.png");
            foreach (string path in textures)
            {
                var imp = AssetImporter.GetAtPath(path) as TextureImporter;
                if (imp == null) continue;
                bool normal = Path.GetFileName(path).IndexOf("_Normal", StringComparison.OrdinalIgnoreCase) >= 0;
                var target = normal ? TextureImporterType.NormalMap : TextureImporterType.Default;
                if (imp.textureType != target || imp.maxTextureSize != 2048 ||
                    imp.sRGBTexture == normal)
                {
                    imp.textureType = target;
                    imp.sRGBTexture = !normal;
                    imp.maxTextureSize = 2048;
                    imp.textureCompression = TextureImporterCompression.Compressed;
                    imp.SaveAndReimport();
                }
            }
            foreach (string path in Directory.GetFiles(KitModels, "*.fbx"))
            {
                var imp = AssetImporter.GetAtPath(path) as ModelImporter;
                if (imp == null) continue;
                // I materiali del kit sono descritti nel FBX: importali come
                // materiali condivisi (MI_*) così possiamo rimapparli su URP.
                if (imp.materialImportMode != ModelImporterMaterialImportMode.ImportViaMaterialDescription)
                {
                    imp.materialImportMode = ModelImporterMaterialImportMode.ImportViaMaterialDescription;
                    imp.materialLocation = ModelImporterMaterialLocation.InPrefab;
                    imp.SaveAndReimport();
                }
            }
        }

        private static GameObject Build(Kind k)
        {
            GameObject basePrefab = AssetDatabase.LoadAssetAtPath<GameObject>(KitModels + k.baseModel + ".fbx");
            if (basePrefab == null) { Debug.LogError("[CityLivingKit] modello mancante " + k.baseModel); return null; }
            var root = new GameObject("Edificio_" + k.name);

            // Il fronte del kit e' il lato +Z dei bounds del modello base.
            float frontZ = FrontZ(basePrefab);
            AddPart(root, basePrefab, Vector3.zero, Vector3.one, 0f);

            for (int i = 0; i < k.parts.Length; i++)
            {
                Part p = k.parts[i];
                GameObject prefab = AssetDatabase.LoadAssetAtPath<GameObject>(KitModels + p.model + ".fbx");
                if (prefab == null) { Debug.LogWarning("[CityLivingKit] parte mancante " + p.model); continue; }
                AddPart(root, prefab,
                    new Vector3(p.pos.x, p.pos.y, frontZ + p.pos.z), p.scale, p.yaw);
            }

            // Insegna reale in italiano, fissata sopra la porta: e' il segno
            // visibile che distingue le attività in strada, non un'etichetta
            // astratta. La font di sistema e' quella del built-in Unity.
            float topY = TopY(basePrefab);
            var sign = new GameObject("Insegna_" + k.name);
            sign.transform.SetParent(root.transform, false);
            sign.transform.localPosition = new Vector3(0f, Mathf.Min(topY - 0.6f, 7.5f), frontZ + 0.55f);
            var tm = sign.AddComponent<TextMesh>();
            tm.text = k.label;
            tm.anchor = TextAnchor.MiddleCenter;
            tm.alignment = TextAlignment.Center;
            tm.characterSize = 0.45f;
            tm.fontSize = 64;
            tm.font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
            tm.color = new Color(1f, 0.82f, 0.22f);

            // Materiali URP con le texture 2K del kit, condivisi per tipo:
            // una sola copia per edificio di stessa facciata (zero GC runtime).
            var mapped = new Dictionary<Material, Material>();
            foreach (var rend in root.GetComponentsInChildren<Renderer>(true))
            {
                // L'insegna usa il materiale della font: rimapparlo su URP/Lit
                // renderebbe il testo invisibile. Va lasciato intatto.
                if (rend.gameObject == sign) continue;
                var mats = rend.sharedMaterials;
                if (mats == null || mats.Length == 0) continue;
                var copy = new Material[mats.Length];
                for (int i = 0; i < mats.Length; i++)
                {
                    Material src = mats[i];
                    if (src == null) { copy[i] = null; continue; }
                    Material dst;
                    if (!mapped.TryGetValue(src, out dst))
                    {
                        dst = MaterialFor(k, src.name, null, k.tint);
                        mapped[src] = dst;
                    }
                    copy[i] = dst;
                }
                rend.sharedMaterials = copy;
            }
            return root;
        }

        private static void AddPart(GameObject root, GameObject prefab, Vector3 pos,
            Vector3 scale, float yaw)
        {
            var go = PrefabUtility.InstantiatePrefab(prefab) as GameObject;
            if (go == null) go = UnityEngine.Object.Instantiate(prefab) as GameObject;
            go.transform.SetParent(root.transform, false);
            go.transform.localPosition = pos;
            go.transform.localScale = scale;
            go.transform.localRotation = Quaternion.Euler(0f, yaw, 0f);
        }

        private static float FrontZ(GameObject prefab)
        {
            var rs = prefab.GetComponentsInChildren<Renderer>(true);
            float z = float.MinValue;
            foreach (var r in rs)
            {
                var mf = r.GetComponent<MeshFilter>();
                if (mf == null || mf.sharedMesh == null) continue;
                var b = mf.sharedMesh.bounds;
                z = Mathf.Max(z, r.transform.TransformPoint(b.center).z + b.size.z * 0.5f);
            }
            return z > -1000f ? z : 0f;
        }

        private static float TopY(GameObject prefab)
        {
            var rs = prefab.GetComponentsInChildren<Renderer>(true);
            float y = 0f;
            foreach (var r in rs)
            {
                var mf = r.GetComponent<MeshFilter>();
                if (mf == null || mf.sharedMesh == null) continue;
                var b = mf.sharedMesh.bounds;
                y = Mathf.Max(y, r.transform.TransformPoint(b.center).y + b.size.y * 0.5f);
            }
            return y;
        }

        private static Material MaterialFor(Kind k, string source, Material fallback, Color tint)
        {
            string dir = MatRoot + k.name + "/";
            string path = dir + source + ".mat";
            Material m = AssetDatabase.LoadAssetAtPath<Material>(path);
            if (m != null) return m;
            Directory.CreateDirectory(dir);
            Shader shader = Shader.Find("Universal Render Pipeline/Lit");
            if (shader == null) shader = Shader.Find("Standard");
            m = new Material(shader);
            m.name = source;

            string texName;
            if (!TextureFor.TryGetValue(source, out texName)) texName = "T_Trim_BaseColor";
            Texture2D tex = AssetDatabase.LoadAssetAtPath<Texture2D>(KitTextures + texName + ".png");
            if (tex != null && m.HasProperty("_BaseMap")) m.SetTexture("_BaseMap", tex);
            if (tex != null && m.HasProperty("_MainTex")) m.SetTexture("_MainTex", tex);

            string normalName = null, bump = null;
            if (source.IndexOf("RedBrick", StringComparison.OrdinalIgnoreCase) >= 0) normalName = "T_RedBrick_Normal";
            else if (source.IndexOf("Trim", StringComparison.OrdinalIgnoreCase) >= 0) normalName = "T_Trim_Normal";
            else if (source.IndexOf("Concrete", StringComparison.OrdinalIgnoreCase) >= 0) normalName = "T_Concrete_Normal";
            else if (source.IndexOf("Dirt", StringComparison.OrdinalIgnoreCase) >= 0) normalName = "T_Dirt_Normal";
            if (!string.IsNullOrEmpty(normalName))
            {
                var nt = AssetDatabase.LoadAssetAtPath<Texture2D>(KitTextures + normalName + ".png");
                if (nt != null && m.HasProperty("_BumpMap"))
                {
                    m.SetTexture("_BumpMap", nt);
                    m.EnableKeyword("_NORMALMAP");
                    bump = nt.name;
                }
            }

            bool insegna = source.IndexOf("Insegna", StringComparison.OrdinalIgnoreCase) >= 0;
            Color color = insegna ? new Color(0.04f,0.04f,0.05f) : tint;
            if (source.IndexOf("FakeInterior", StringComparison.OrdinalIgnoreCase) >= 0 ||
                source.IndexOf("Glass", StringComparison.OrdinalIgnoreCase) >= 0)
                color = new Color(1f,0.92f,0.72f);
            if (m.HasProperty("_BaseColor")) m.SetColor("_BaseColor", color);
            if (m.HasProperty("_Color")) m.SetColor("_Color", color);
            if (insegna || k.neon)
            {
                Color glow = insegna ? new Color(1f,0.75f,0.25f) : tint * 0.35f;
                if (m.HasProperty("_EmissionColor")) m.SetColor("_EmissionColor", glow);
                m.EnableKeyword("_EMISSION");
            }
            if (source.IndexOf("FakeInterior", StringComparison.OrdinalIgnoreCase) >= 0 ||
                source.IndexOf("Glass", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                if (m.HasProperty("_EmissionColor")) m.SetColor("_EmissionColor", new Color(0.55f,0.45f,0.25f));
                m.EnableKeyword("_EMISSION");
            }
            AssetDatabase.CreateAsset(m, path);
            Debug.Log("[CityLivingKit] materiale " + path + " tex=" +
                (texName ?? "-") + " bump=" + (bump ?? "-"));
            return m;
        }
    }
}
