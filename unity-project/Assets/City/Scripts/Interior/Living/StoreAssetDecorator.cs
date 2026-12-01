using System;
using UnityEngine;

namespace City.Interior.Living
{
    /// <summary>
    /// CITTÀ VIVA (29/11/2026) — livello ADDITIVO che arreda bar, ristoranti e
    /// farmacie con i prefab REALI degli asset FREE importati:
    ///  - Retro Diner (id 391942): banco, tavoli, sedie, freezer;
    ///  - Fast Food Restaurant Kit (id 239419): bancone, cassa, lampade;
    ///  - Stylized Cozy Tavern (id 394336): bar, sgabelli, panchine, cassapanca;
    ///  - DOLLHOUSE FREE (id 411314): frigo, scaffali e armadi per le farmacie,
    ///    in attesa di un asset farmacia completo gratis (non trovato).
    ///
    /// Si innesta ALLA FINE di InteriorGenerator.BuildInterior, dopo i livelli
    /// CC0/universali/DOLLHOUSE: nessun builder viene sostituito, nessun campo
    /// geo/graph cambia e TileClient.CacheVersion resta 5. I modelli sono
    /// istanziati nel solo Floor_0, senza collider (il giocatore in terza
    /// persona deve poter passare) e con materiali convertiti a URP/Lit una
    /// tantum da VenueMaterials.Apply, come per lo stadio di calcio.
    ///
    /// Riflesso della caccia alle uova (Mandato): alcuni oggetti portano nomi
    /// già riconosciuti da ContainerEgg ("Frigo...", "Cassetto...",
    /// "Armadio..."), così il mini-gioco canonico continua a funzionare; in
    /// più CityLivingAssets.NoteImported crea un uovo posizionale una tantum
    /// sul solito canale FeatureEggHidden → EggCapturedInCity del bridge.
    /// </summary>
    public static class StoreAssetDecorator
    {
        private struct Slot
        {
            public readonly string Group;
            public readonly string Hint;
            public readonly string Name;
            public readonly Vector3 Pos;
            public readonly float Scale;

            public Slot(string group, string hint, string name, Vector3 pos,
                float scale)
            {
                Group = group;
                Hint = hint;
                Name = name;
                Pos = pos;
                Scale = scale;
            }
        }

        /// <summary>Chiamato subito dopo DollhouseInteriorDecorator.Decorate.</summary>
        public static void Decorate(Transform parent, string type, float w,
            float d, float floorH)
        {
            string t = (type ?? "").ToLowerInvariant();
            Slot[] slots;
            string[] eggs;

            if (t == "bar" || t == "cafe" || t == "pub" || t == "taverna")
            {
                eggs = new[] { "tavern-store" };
                slots = new[]
                {
                    new Slot("tavern", "Bar Counter", "BancoTavernaStore",
                        new Vector3(0f, 0f, -d * 0.30f), 1f),
                    new Slot("tavern", "Standard Stool", "SgabelloTavernaStore",
                        new Vector3(-w * 0.14f, 0f, -d * 0.10f), 1f),
                    new Slot("tavern", "Long Wooden Bench", "PanchinaTavernaStore",
                        new Vector3(w * 0.28f, 0f, -d * 0.12f), 1f),
                    // Nome "Cassetto..." riconosciuto da ContainerEgg.
                    new Slot("tavern", "Wooden Chest", "CassettoTavernaStore",
                        new Vector3(-w * 0.30f, 0f, d * 0.26f), 0.9f),
                };
            }
            else if (t == "ristorante" || t == "restaurant" ||
                     t == "pizzeria" || t == "trattoria")
            {
                // Due kit reali nello stesso locale: i tavoli Retro Diner e
                // il bancone/cassa del Fast Food Restaurant Kit.
                eggs = new[] { "diner-store", "fastfood-store" };
                slots = new[]
                {
                    new Slot("diner", "Dinner_Table", "TavoloRistoranteStore",
                        new Vector3(-w * 0.18f, 0f, d * 0.08f), 1f),
                    new Slot("diner", "Dinner_Chair 1", "SediaRistoranteStore",
                        new Vector3(-w * 0.18f, 0f, d * 0.22f), 1f),
                    new Slot("fastfood", "FFK_CounterTable_01_01",
                        "BancoRistoranteStore", new Vector3(0f, 0f, -d * 0.30f), 1f),
                    new Slot("fastfood", "FFK_Lamp_Ceiling_01_01",
                        "LampadaRistoranteStore",
                        new Vector3(0f, floorH * 0.72f, -d * 0.05f), 0.8f),
                    // Nome "Frigo..." riconosciuto da ContainerEgg.
                    new Slot("diner", "Freezer", "FrigoRistoranteStore",
                        new Vector3(w * 0.30f, 0f, -d * 0.18f), 0.9f),
                };
            }
            else if (t == "fastfood" || t == "fast food" ||
                     t == "fastfoodkit" || t == "fast food restaurant")
            {
                eggs = new[] { "fastfood-store" };
                slots = new[]
                {
                    new Slot("fastfood", "FFK_CounterTable_01_01",
                        "BancoFastFoodStore", new Vector3(0f, 0f, -d * 0.30f), 1f),
                    new Slot("fastfood", "FFK_Table_01_01", "TavoloFastFoodStore",
                        new Vector3(-w * 0.18f, 0f, d * 0.10f), 1f),
                    new Slot("fastfood", "FFK_Lamp_Ceiling_01_01",
                        "LampadaFastFoodStore",
                        new Vector3(0f, floorH * 0.72f, -d * 0.05f), 0.8f),
                    new Slot("fastfood", "FFK_RegisterTable_01_01",
                        "CassaFastFoodStore", new Vector3(w * 0.26f, 0f, -d * 0.22f), 0.9f),
                };
            }
            else if (t == "farmacia" || t == "pharmacy" || t == "parafarmacia")
            {
                // Nessun asset farmacia completo e gratis trovato: si usano i
                // moduli DOLLHOUSE FREE già importati (frigo medicinali,
                // scaffale, armadio). L'esterno resta quello OSM/Cartoon City.
                eggs = new[] { "farmacia-store" };
                slots = new[]
                {
                    new Slot("dollhouse", "fridge", "FrigoFarmaciaStore",
                        new Vector3(w * 0.28f, 0f, -d * 0.20f), 1f),
                    new Slot("dollhouse", "shelf", "ScaffaleFarmaciaStore",
                        new Vector3(-w * 0.28f, 0f, -d * 0.22f), 1f),
                    new Slot("dollhouse", "cabinet", "ArmadioFarmaciaStore",
                        new Vector3(0f, 0f, d * 0.26f), 1f),
                };
            }
            else
            {
                // Le altre tipologie conservano i loro arredi universali.
                return;
            }

            Transform floor = FindFloor(parent, 0);
            if (floor == null) return;

            int placed = 0;
            for (int i = 0; i < slots.Length; i++)
            {
                Slot slot = slots[i];
                GameObject prefab = slot.Group == "dollhouse"
                    ? CityLivingAssets.DollhousePrefab(slot.Hint)
                    : CityLivingAssets.ShopPrefab(slot.Group, slot.Hint);
                if (prefab == null) continue;
                GameObject go = CityLivingAssets.PlaceModel(prefab, floor,
                    slot.Name, slot.Pos, Quaternion.identity,
                    Vector3.one * slot.Scale, false);
                if (go != null) placed++;
            }
            if (placed == 0) return;

            // Uovo posizionale una tantum: coordina il punto in cui i modelli
            // reali sono stati messi, non il player. Nessun evento Android
            // nuovo: FeatureEggHidden/EggCapturedInCity restano invariati.
            Vector3 at = floor.TransformPoint(new Vector3(0f, 0.8f, 0f));
            for (int i = 0; i < eggs.Length; i++)
                CityLivingAssets.NoteImported(eggs[i], at);
            Debug.Log("[CityLiving] negozio " + type + ": " + placed +
                " modelli FREE aggiunti");
        }

        /// <summary> Un piccolo oggetto reale accanto all'insegna del POI,
        /// sul lato della facciata: nessun collider, nessuna luce e mai davanti
        /// alla porta. Usato da PropSpawner per bar/ristoranti e farmacie. </summary>
        public static void PlaceExteriorProp(Transform parent, Vector3 pos,
            Quaternion rot, bool pharmacy)
        {
            string hint = pharmacy ? "CoffeeBag" : "Dinner_Stand";
            GameObject prefab = CityLivingAssets.ShopPrefab("diner", hint);
            if (prefab == null) return;
            // 1,15 m a lato rispetto all'insegna: la porta resta libera e il
            // prop resta sul marciapiede davanti all'edificio.
            Vector3 at = pos + (rot * Vector3.right) * 1.15f;
            at.y = pos.y;
            string name = pharmacy ? "EspositoreFarmaciaStore" : "MenuBarStore";
            GameObject go = CityLivingAssets.PlaceModel(prefab, parent, name,
                at, rot, Vector3.one * 0.8f, true);
            if (go == null) return;
            CityLivingAssets.NoteImported(pharmacy ? "farmacia-store"
                : "diner-store", at + Vector3.up * 0.5f);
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
