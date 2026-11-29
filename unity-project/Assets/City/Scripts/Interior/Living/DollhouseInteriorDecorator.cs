using System;
using UnityEngine;

namespace City.Interior.Living
{
    /// <summary>
    /// CITTÀ VIVA (Fase 1) — livello ADDITIVO che arreda l'interno con i
    /// modelli DOLLHOUSE FREE (ForgeWorks) se l'utente li ha importati in
    /// Resources/CityLiving/Dollhouse/. Nessun builder esistente viene
    /// sostituito: si innesta DOPO UniversalInteriorBuilder e i decorator
    /// Visit/Victorian, sul solo Floor_0.
    ///
    /// I mobili di tipo "contenitore" mantengono nomi riconosciuti da
    /// ContainerEgg (cassetto, forno, armadio...), quindi le uova continuano
    /// a essere rivelate e catturate dal mini-gioco canonico, con bridge
    /// EggCapturedInCity invariato.
    ///
    /// Se i prefab non sono importati, il decorator NON crea nulla: i livelli
    /// esistenti (CC0 + SENDU + universale) restano intatti.
    /// </summary>
    public static class DollhouseInteriorDecorator
    {
        /// <summary> Chiamato alla fine di InteriorGenerator.BuildInterior. </summary>
        public static void Decorate(Transform parent, string type, float w,
            float d, float floorH)
        {
            // Solo edifici abitativi: negozi/uffici hanno già i loro arredi.
            string t = (type ?? "").ToLowerInvariant();
            bool home = t == "casa" || t == "appartamento" || t == "house" ||
                t == "home" || t == "hotel" || string.IsNullOrEmpty(t);
            if (!home) return;

            GameObject drawer = CityLivingAssets.DollhousePrefab("drawer");
            GameObject cabinet = CityLivingAssets.DollhousePrefab("cabinet");
            GameObject oven = CityLivingAssets.DollhousePrefab("oven");
            if (drawer == null && cabinet == null && oven == null) return;

            Transform floor = FindFloor(parent, 0);
            if (floor == null) return;

            // Tre contenitori uovo, in posizioni diverse della stanza. I nomi
            // dei GameObject sono quelli già riconosciuti da ContainerEgg.
            Place(drawer, floor, "CassettoDollhouse", new Vector3(-w * 0.28f,
                0f, -d * 0.26f));
            Place(cabinet, floor, "ArmadioDollhouse", new Vector3(w * 0.30f,
                0f, -d * 0.20f));
            Place(oven, floor, "FornoDollhouse", new Vector3(w * 0.10f,
                0f, d * 0.30f));

            CityLivingAssets.NoteImported("dollhouse",
                floor.TransformPoint(new Vector3(0f, 0.5f, 0f)));
            Debug.Log("[CityLiving] DOLLHOUSE: arredi aggiunti in interno " + type);
        }

        private static void Place(GameObject prefab, Transform floor,
            string name, Vector3 localPos)
        {
            if (prefab == null) return;
            GameObject go;
            try
            {
                go = UnityEngine.Object.Instantiate(prefab, floor, false);
            }
            catch (Exception e)
            {
                Debug.LogWarning("[CityLiving] prefab " + prefab.name +
                    " non istanziato: " + e.Message);
                return;
            }
            go.name = name;
            go.transform.localPosition = localPos;
            go.transform.localRotation = Quaternion.identity;
            go.transform.localScale = Vector3.one;

            // Nessun collider: i mobili non devono bloccare il giocatore in
            // terza persona (regola già applicata ai decorator esistenti).
            var colliders = go.GetComponentsInChildren<Collider>(true);
            for (int i = 0; i < colliders.Length; i++)
                UnityEngine.Object.Destroy(colliders[i]);
        }

        private static Transform FindFloor(Transform parent, int index)
        {
            string wanted = "Floor_" + index;
            Transform[] all = parent.GetComponentsInChildren<Transform>(true);
            for (int i = 0; i < all.Length; i++)
                if (all[i] != null && all[i].name == wanted) return all[i];
            return parent;
        }
    }
}
