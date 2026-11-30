using UnityEngine;

namespace City.Events
{
    /// <summary>
    /// Composizione reale dell'Olympic Park Handball Stadium (KCISA, asset Store
    /// 288707): i 42 prefab e i transform qui sotto sono estratti dalla scena
    /// Demo_SKS inclusa nel pacchetto, non ricostruiti a mano. Niente giocatori
    /// animati che girano in circolo: la simulazione resta sugli eventi. I
    /// materiali Built-in vengono convertiti a URP/Lit una sola volta da
    /// VenueMaterials.Apply. Se i prefab non sono importati il builder ritorna 0
    /// e il direttore usa il fallback procedurale esistente.
    /// </summary>
    public static class KcisaStadiumBuilder
    {
        private struct Piece
        {
            public readonly string Name;
            public readonly Vector3 Pos;
            public readonly Quaternion Rot;
            public readonly float Scale;

            public Piece(string name, float px, float py, float pz,
                float rx, float ry, float rz, float rw, float scale)
            {
                Name = name;
                Pos = new Vector3(px, py, pz);
                Rot = new Quaternion(rx, ry, rz, rw);
                Scale = scale;
            }
        }

        private const string Folder = "EventVenues/KcisaStadium/";

        private static readonly Piece[] Pieces =
        {
            new Piece("SM_013_Seat_5_1", -22.82588f, 8.462568f, 22.172966f, 0f, 0.866025f, 0f, -0.5f, 1f),
            new Piece("SM_013_Seat_5_2", -17.084181f, 8.45111f, 24.982111f, 0f, 0.811251f, 0f, -0.584698f, 1f),
            new Piece("SM_013_Seat_5_3", -13.561471f, 12.745764f, 35.841114f, 0f, 0.7693f, 0f, -0.638887f, 1f),
            new Piece("SM_013_Seat_5_4", -4.366024f, 8.452131f, 27.196482f, 0f, 0.734546f, 0f, -0.678558f, 1f),
            new Piece("SM_013_Seat_5_5", 3.259842f, 8.397328f, 27.213037f, 0f, 0.684091f, 0f, -0.729397f, 1f),
            new Piece("SM_014_Seat_6_1", 14.419246f, 12.715318f, 35.716034f, 0f, 0.63264f, 0f, -0.774446f, 1f),
            new Piece("SM_014_Seat_6_2", 17.05261f, 8.410506f, 24.914957f, 0f, 0.590078f, 0f, -0.807346f, 1f),
            new Piece("SM_014_Seat_6_3", -19.437401f, 3.45011f, 19.812761f, 0f, 0.511779f, 0f, 0.859117f, 1.5f),
            new Piece("SM_014_Seat_6_4", -12.715035f, 8.441891f, 30.227468f, 0f, 0.638278f, 0f, 0.769806f, 1.5f),
            new Piece("SM_014_Seat_6_5", 12.853562f, 8.347053f, 30.272398f, 0f, 0.760383f, 0f, 0.649475f, 1.5f),
            new Piece("SM_141_Stadium_Field_Fix1", 0f, 0f, 0f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_1", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_10", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_11", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_2", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_3", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_4", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_5", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_6", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_7", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_8", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_185_Outfloor_9", 0f, 0f, -0.1f, 0f, 0.707107f, 0f, 0.707107f, 1f),
            new Piece("SM_192_Entrance_Window_01_01", 52.994678f, 1.016936f, -6.330308f, -0.500001f, 0.499999f, -0.499999f, 0.500001f, 1f),
            new Piece("SM_192_Entrance_Window_01_02", 53.050575f, 1.120238f, -6.358375f, -0.500001f, 0.499999f, -0.499999f, 0.500001f, 1f),
            new Piece("SM_192_Entrance_Window_02_01", 50.088135f, 4.529035f, -0.017415f, 0f, 0f, -0.707107f, 0.707107f, 1f),
            new Piece("SM_192_Entrance_Window_02_02", 50.099308f, 4.529035f, -0.004726f, 0f, 0f, -0.707107f, 0.707107f, 1f),
            new Piece("SM_192_Entrance_Window_03_01", 40.51886f, 4.532212f, 27.163128f, -0.210002f, 0.210002f, 0.675203f, -0.675203f, 1f),
            new Piece("SM_192_Entrance_Window_03_02", 40.51535f, 4.641728f, 27.169147f, -0.210002f, 0.210002f, 0.675203f, -0.675203f, 1f),
            new Piece("SM_192_Entrance_Window_04_01", 0.110345f, 4.530801f, 53.081318f, -0.499985f, 0.499985f, 0.500015f, -0.500015f, 1f),
            new Piece("SM_192_Entrance_Window_04_02", 0.107005f, 4.64052f, 53.080952f, -0.499985f, 0.499985f, 0.500015f, -0.500015f, 1f),
            new Piece("SM_192_Entrance_Window_05_01", -42.024147f, 4.529644f, 28.078775f, -0.675676f, 0.675676f, 0.208477f, -0.208477f, 1f),
            new Piece("SM_192_Entrance_Window_05_02", -42.024158f, 4.637969f, 28.078787f, -0.675676f, 0.675676f, 0.208477f, -0.208477f, 1f),
            new Piece("SM_192_Entrance_Window_06_01", -50.262325f, 4.441916f, 0.030193f, -0.707107f, 0.707107f, 0f, 0f, 1f),
            new Piece("SM_192_Entrance_Window_06_02", -50.262684f, 4.441916f, 0.034098f, -0.707107f, 0.707107f, 0f, 0f, 1f),
            new Piece("SM_192_Entrance_Window_07_01", -42.524967f, 0.025071f, -19.985989f, -0.691646f, 0.691649f, -0.14705f, 0.14705f, 1f),
            new Piece("SM_192_Entrance_Window_07_02", -42.517555f, 0.13479f, -19.993872f, -0.691646f, 0.691649f, -0.14705f, 0.14705f, 1f),
            new Piece("SM_192_Entrance_Window_08_01", -36.047195f, 0.752674f, -36.026356f, -0.652963f, 0.652994f, -0.271321f, 0.271334f, 1f),
            new Piece("SM_192_Entrance_Window_08_02", -36.051346f, 0.840057f, -36.022675f, -0.652963f, 0.652994f, -0.271321f, 0.271334f, 1f),
            new Piece("SM_192_Entrance_Window_09_01", -0.285948f, 0.739003f, -50.511593f, 0.500019f, -0.499987f, 0.500013f, -0.499981f, 1f),
            new Piece("SM_192_Entrance_Window_09_02", -0.281778f, 0.739003f, -50.49617f, 0.500019f, -0.499987f, 0.500013f, -0.499981f, 1f),
            new Piece("SM_192_Entrance_Window_10_01", 35.780777f, 0.764163f, -35.919991f, 0.264273f, -0.264261f, 0.655871f, -0.655866f, 1f),
            new Piece("SM_192_Entrance_Window_10_02", 35.782528f, 0.851353f, -35.918522f, 0.264273f, -0.264261f, 0.655871f, -0.655866f, 1f),
        };

        /// <summary>Ritorna il numero di pezzi reali istanziati.</summary>
        public static int Build(Transform parent)
        {
            if (parent == null) return 0;
            int built = 0;
            for (int i = 0; i < Pieces.Length; i++)
            {
                Piece piece = Pieces[i];
                // Fase 6: su WebGL i prefab arrivano dal pacco remoto; su
                // Android HuntixVenuePack ricade su questo stesso Resources.Load.
                GameObject prefab = HuntixVenuePack.Get(piece.Name);
                if (prefab == null) continue;
                GameObject go = Object.Instantiate(prefab, parent, false);
                go.name = "KCISA_" + piece.Name;
                go.transform.localPosition = piece.Pos;
                go.transform.localRotation = piece.Rot;
                go.transform.localScale = Vector3.one * piece.Scale;
                VenueMaterials.Apply(go);
                built++;
            }
            return built;
        }
    }
}
