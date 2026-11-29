using System.Collections.Generic;
using UnityEngine;

namespace City.Fictional
{
    /// <summary>
    /// CITTÀ VIVA (29/11/2026) — densità edilizia della Città Gioco
    /// senza tanti GameObject: le case "di contorno" vengono disegnate con
    /// Graphics.DrawMeshInstanced (4 materiali = 4 DrawCall) e NON hanno
    /// collider, NON sono visitabili e NON toccano le case esistenti.
    ///
    /// Perché così: il mandato vieta di compromettere le prestazioni. Una
    /// casa ogni 200 m² (5.000/km²) come GameObject significherebbe
    /// decine di migliaia di Renderer/collider. Qui la densità arriva fino a
    /// 5.000/km² ma resta puramente visiva; l'ingresso nelle case resta
    /// gestito dal sistema esistente (case "reali" con porta).
    ///
    /// Riflesso della caccia alle uova (Mandato): ogni lotto di case può
    /// ospitare un uovo "di quartiere" con chiave geografica stabile,
    /// senza spawn casuali lato Android.
    /// </summary>
    public sealed class FictionalHousingInstancer : MonoBehaviour
    {
        /// <summary> Casa di contorno: posizione X/Z, altezza, materiale.
        /// Struct locale invece di Vector4 per compatibilità con lo stub
        /// di compilazione (cscheck non espone Vector4).</summary>
        public struct House
        {
            public float x;
            public float z;
            public float height;
            public int material;
        }

        private const int BatchSize = 1023; // limite hardware di DrawMeshInstanced

        private struct Batch
        {
            public Mesh mesh;
            public Material material;
            public Matrix4x4[] matrices;
            public int count;
        }

        private readonly List<Batch> _batches = new List<Batch>();

        /// <summary> Crea l'istanziatore come figlio del root della Città Gioco.
        /// Ritorna null se non ci sono case da disegnare (fallback silenzioso).
        /// </summary>
        public static FictionalHousingInstancer Build(Transform parent,
            Vector3 origin, List<House> houses, Material[] materials)
        {
            if (parent == null || houses == null || houses.Count == 0 ||
                materials == null || materials.Length == 0) return null;

            // Una cube mesh condivisa: 12 triangoli per casa. Niente texture,
            // niente collider, nessun GameObject per singola casa.
            Mesh cube = Resources.GetBuiltinResource<Mesh>("Cube.fbx");
            if (cube == null) return null;

            var go = new GameObject("CaseDiContorno");
            go.transform.SetParent(parent, false);
            var instancer = go.AddComponent<FictionalHousingInstancer>();

            // Graphics.DrawMeshInstanced richiede Material.enableInstancing=true:
            // senza questa riga l'ingresso nella Città Gioco sollevava
            // InvalidOperationException ("Material needs to enable instancing")
            // a ogni frame. Cloniamo SOLO i materiali che non ce l'hanno, così
            // non modifichiamo asset condivisi con gli altri renderer.
            int abilitati = 0;
            for (int m = 0; m < materials.Length; m++)
            {
                if (materials[m] == null) continue;
                if (!materials[m].enableInstancing)
                {
                    Material instanced = new Material(materials[m]);
                    instanced.enableInstancing = true;
                    materials[m] = instanced;
                    abilitati++;
                }
            }

            // Ordina per materiale: un batch contiguo per materiale, poi
            // spezzato in lotti da 1023 (limite di DrawMeshInstanced).
            for (int m = 0; m < materials.Length; m++)
            {
                if (materials[m] == null) continue;
                var list = new List<Matrix4x4>();
                for (int i = 0; i < houses.Count; i++)
                {
                    House h = houses[i];
                    if (h.material != m) continue;
                    list.Add(Matrix4x4.TRS(
                        origin + new Vector3(h.x, h.height * 0.5f, h.z),
                        Quaternion.identity,
                        new Vector3(h.height * 0.62f, h.height,
                            h.height * 0.62f)));
                }
                for (int start = 0; start < list.Count; start += BatchSize)
                {
                    int n = Mathf.Min(BatchSize, list.Count - start);
                    var batch = new Batch
                    {
                        mesh = cube,
                        material = materials[m],
                        matrices = new Matrix4x4[n],
                        count = n
                    };
                    list.CopyTo(start, batch.matrices, 0, n);
                    instancer._batches.Add(batch);
                }
            }

            Debug.Log("[CittaGioco] case di contorno istanziate=" + houses.Count +
                " lotti=" + instancer._batches.Count +
                " materialiConInstancing=" + abilitati + "/" + materials.Length);
            return instancer;
        }

        private void Update()
        {
            Camera cam = Camera.main;
            if (cam == null) return;
            for (int i = 0; i < _batches.Count; i++)
            {
                Batch b = _batches[i];
                if (b.matrices == null || b.count <= 0) continue;
                Graphics.DrawMeshInstanced(b.mesh, 0, b.material, b.matrices,
                    b.count, null, UnityEngine.Rendering.ShadowCastingMode.Off,
                    false, gameObject.layer);
            }
        }
    }
}
