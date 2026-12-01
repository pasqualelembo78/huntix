using UnityEngine;

namespace City.Events
{
    /// <summary>
    /// Stadio di calcio composto con il pack CC0 "Football Soccer Stadium and
    /// Club Grounds" (Assets/Resources/EventVenues/stadium). Sostituisce
    /// l'Olympic Park Handball Stadium KCISA, che era un palazzetto da pallamano
    /// e non uno stadio da calcio.
    ///
    /// Il campo lungo 105 m corre sull'asse Z (come nel modello originale), le
    /// porte stanno sui lati corti a z = +/-52.5 e le tribune fanno il giro
    /// completo: terrazza bassa davanti, sedute dietro, copertura sopra. La
    /// facciata interna di ogni modulo guarda verso il campo (locale +Z), per
    /// questo le tribune laterali ruotano di +/-90 gradi e quelle di fondo di
    /// 0/180. Nessuna texture nuova e nessun asset Store: la licenza resta la
    /// CC0 1.0 gia' documentata in ThirdPartyLicenses.md.
    /// </summary>
    public static class FootballStadiumBuilder
    {
        private const string Folder = "stadium";
        private const float PitchHalfX = 34f;    // 68 m di larghezza
        private const float PitchHalfZ = 52.5f;  // 105 m di lunghezza
        private const float BayWidth = 4f;
        private const int LongBays = 26;         // 104 m per lato lungo
        private const int EndBays = 17;          // 68 m per lato corto

        // Terrazza davanti, sedute dietro e copertura sopra: tre file distinte,
        // cosi' la tribuna non "galleggia" e si vede il gradone dal campo.
        // 36.6/39.0 e 56.1/58.5 sono le quote della scena di riferimento del
        // pack, cosi' sedute e copertura restano allineate.
        private const float LongTerraceX = 36.6f;
        private const float LongSeatX = 39.0f;
        private const float EndTerraceZ = 56.1f;
        private const float EndSeatZ = 58.5f;

        /// <summary>Ritorna il numero di pezzi realmente istanziati.</summary>
        public static int Build(Transform parent)
        {
            if (parent == null) return 0;
            int built = 0;

            // Campo e porte: la lunghezza e' sull'asse Z, quindi le porte
            // restano dritte e si guardano in faccia lungo Z.
            built += Add(parent, "Pitch", new Vector3(0f, 0.02f, 0f), 0f);
            built += Add(parent, "FullSizeOpenNetSoccerGoal",
                new Vector3(0f, 0f, -PitchHalfZ), 0f);
            built += Add(parent, "FullSizeOpenNetSoccerGoal",
                new Vector3(0f, 0f, PitchHalfZ), 180f);

            // Bandierine ai quattro angoli del campo.
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sz = -1; sz <= 1; sz += 2)
                    built += Add(parent, "CornerFlag",
                        new Vector3(sx * PitchHalfX, 0f, sz * PitchHalfZ), 0f);

            // Tribune sui due lati lunghi (Ovest ed Est) e sui due fondi.
            built += BuildLongSide(parent, -1);
            built += BuildLongSide(parent, 1);
            built += BuildEnd(parent, -1);
            built += BuildEnd(parent, 1);

            // Ringhiera perimetrale lungo le due linee laterali: lascia libero
            // lo spazio davanti alle porte e alle tribune di fondo.
            for (int i = 0; i < LongBays; i++)
            {
                float z = -50f + i * BayWidth;
                built += Add(parent, "PitchPerimeterRail",
                    new Vector3(-34.9f, 0f, z), 90f);
                built += Add(parent, "PitchPerimeterRail",
                    new Vector3(34.9f, 0f, z), 90f);
            }

            // Quattro torri faro ai vertici esterni dell'impianto.
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sz = -1; sz <= 1; sz += 2)
                    built += Add(parent, "FourLampFloodlightMast",
                        new Vector3(sx * 44f, 0f, sz * 61f), 0f);

            // Tabellone sopra la copertura del fondo Nord, rivolto al campo.
            built += Add(parent, "ClubNeutralElevatedScoreboard",
                new Vector3(0f, 3.72f, -EndSeatZ), 0f);

            // Panchine sul lato Est, davanti alla terrazza.
            for (int s = -1; s <= 1; s += 2)
                built += Add(parent, "SixSeatTeamDugout",
                    new Vector3(34.4f, 0f, s * 9f), -90f);

            // Ingresso esterno all'angolo Sud-Est: biglietteria, tornelli e
            // transenne per la fila. E' anche il punto dell'uovo d'ingresso.
            built += Add(parent, "GroundEntranceTicketBooth",
                new Vector3(47f, 0f, 62.5f), 180f);
            built += Add(parent, "TripodEntranceTurnstile",
                new Vector3(44.6f, 0f, 62.5f), 0f);
            built += Add(parent, "TripodEntranceTurnstile",
                new Vector3(45.8f, 0f, 62.5f), 0f);
            for (int i = 0; i < 5; i++)
                built += Add(parent, "FreestandingCrowdBarrier",
                    new Vector3(40.5f + i * 2.47f, 0f, 64.8f), 0f);

            // Palla ferma al centro: dettaglio del campo, nessuna fisica.
            built += Add(parent, "FacetedPanelSoccerBall",
                new Vector3(0f, 0.11f, 0f), 0f);

            return built;
        }

        private static int BuildLongSide(Transform parent, int side)
        {
            // side -1 = Ovest, +1 = Est. La facciata locale +Z deve guardare
            // il campo: a Ovest serve +90 gradi, a Est -90 gradi.
            float yaw = side < 0 ? 90f : -90f;
            float terraceX = side * LongTerraceX;
            float seatX = side * LongSeatX;
            int built = 0;

            for (int i = 0; i < LongBays; i++)
            {
                float z = -50f + i * BayWidth;
                built += Add(parent, "ThreeLevelStandingTerrace",
                    new Vector3(terraceX, 0f, z), yaw);
                built += Add(parent, "ThreeRowSeatedStandBay",
                    new Vector3(seatX, 0f, z), yaw);
                built += Add(parent, "CantileverStandRoofBay",
                    new Vector3(seatX, 0f, z), yaw);
            }

            // Scale di accesso alle due estremita' della tribuna.
            built += Add(parent, "StandStairAisle",
                new Vector3(terraceX, 0f, -53.4f), yaw);
            built += Add(parent, "StandStairAisle",
                new Vector3(terraceX, 0f, 53.4f), yaw);
            return built;
        }

        private static int BuildEnd(Transform parent, int side)
        {
            // side -1 = Nord, +1 = Sud. La facciata +Z guarda il campo:
            // a Nord 0 gradi, a Sud 180 gradi.
            float yaw = side < 0 ? 0f : 180f;
            float terraceZ = side * EndTerraceZ;
            float seatZ = side * EndSeatZ;
            int built = 0;

            for (int i = 0; i < EndBays; i++)
            {
                float x = -32f + i * BayWidth;
                built += Add(parent, "ThreeLevelStandingTerrace",
                    new Vector3(x, 0f, terraceZ), yaw);
                built += Add(parent, "ThreeRowSeatedStandBay",
                    new Vector3(x, 0f, seatZ), yaw);
                built += Add(parent, "CantileverStandRoofBay",
                    new Vector3(x, 0f, seatZ), yaw);
            }

            built += Add(parent, "StandStairAisle",
                new Vector3(-35.4f, 0f, terraceZ), yaw);
            built += Add(parent, "StandStairAisle",
                new Vector3(35.4f, 0f, terraceZ), yaw);
            return built;
        }

        private static int Add(Transform parent, string name, Vector3 local, float yaw)
        {
            // Su WebGL i modelli arrivano dal pacco remoto; su Android
            // HuntixVenuePack ricade sul Resources.Load storico.
            GameObject prefab = HuntixVenuePack.Get(Folder, name);
            if (prefab == null)
            {
                City.OSM.OsmDiag.Log("[FootballStadiumBuilder] modello mancante: " +
                    Folder + "/" + name);
                return 0;
            }
            GameObject go = Object.Instantiate(prefab, parent, false);
            go.name = name;
            go.transform.localPosition = local;
            go.transform.localRotation = Quaternion.Euler(0f, yaw, 0f);
            go.transform.localScale = Vector3.one;
            VenueMaterials.Apply(go);
            return 1;
        }
    }
}
