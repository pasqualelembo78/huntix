using System.Collections.Generic;

namespace Huntix.Minigames
{
    /// <summary>
    /// Definizione di un minigioco nell'hub Unity.
    /// Tutti i giochi sono portati in C# (pannello Unity); il retro-compat verso
    /// le Activity native (nativeNormalCls / nativeArCls) è stato rimosso in
    /// Fase 6: i relativi file nativi sono stati eliminati.
    /// </summary>
    public class MiniGameDef
    {
        public string gameId;
        public string label;
        public string emoji;
        public string unityPanel = "";   // nome del pannello C# (es. "2048", "Snake", "Memory")
    }

    public static class MiniGameDefs
    {
        public static readonly List<MiniGameDef> All = new List<MiniGameDef>
        {
            new MiniGameDef { gameId="memory_game", label="Memory", emoji="\U0001F9E0", unityPanel="Memory" },
            new MiniGameDef { gameId="2048", label="2048", emoji="\U0001F9E9", unityPanel="2048" },
            new MiniGameDef { gameId="snake", label="Snake", emoji="\U0001F40D", unityPanel="Snake" },
        };
    }
}
