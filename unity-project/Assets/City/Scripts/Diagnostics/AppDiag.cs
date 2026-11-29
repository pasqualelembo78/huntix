// Huntix — diagnostica centralizzata verso AppLog Android.
// Solo log: nessuna modifica alla logica di gioco. I messaggi vengono scritti
// una sola volta: Debug.Log/LogWarning passa da ErrorSurface, che sopprime il
// re-forward Android; il tag categorizzato arriva via UnityBridge.LogToAndroid.
using System.Collections.Generic;
using System.Globalization;
using UnityEngine;
using Huntix.Bridge;
using Huntix.Core;

namespace Huntix.Diagnostics
{
    public static class AppDiag
    {
        /// <summary>Prefisso richiesto per tutta la diagnostica abitazioni.</summary>
        public const string HousePrefix = "[HOUSE_DIAG]";
        public const string HouseTag = "HOUSE_DIAG";

        private static readonly Dictionary<string, float> OnceSent =
            new Dictionary<string, float>();

        /// <summary>Log generale (categoria esplicita, es. "GameLifecycle").</summary>
        public static void Log(string category, string msg)
        {
            Emit(category, msg, 0);
        }

        public static void Warn(string category, string msg)
        {
            Emit(category, msg, 1);
        }

        public static void Error(string category, string msg)
        {
            Emit(category, msg, 2);
        }

        /// <summary>Log abitazioni: tag e prefisso [HOUSE_DIAG] in AppLog.</summary>
        public static void House(string msg)
        {
            Emit(HouseTag, msg, 0);
        }

        public static void HouseWarn(string msg)
        {
            Emit(HouseTag, msg, 1);
        }

        public static void HouseError(string msg)
        {
            Emit(HouseTag, msg, 2);
        }

        /// <summary>Evento ripetibile ma utile: al massimo una riga ogni
        /// [intervalSec] per chiave. Nessun log per-frame.</summary>
        public static void Once(string key, string category, string msg,
            float intervalSec = 10f)
        {
            float now = Time.realtimeSinceStartup;
            float last;
            if (OnceSent.TryGetValue(key, out last) && now - last < intervalSec)
                return;
            OnceSent[key] = now;
            if (OnceSent.Count > 256)
            {
                // bounded: in una sessione lunga non cresce all'infinito
                var oldestKey = "";
                float oldest = float.MaxValue;
                foreach (var kv in OnceSent)
                {
                    if (kv.Value < oldest) { oldest = kv.Value; oldestKey = kv.Key; }
                }
                if (!string.IsNullOrEmpty(oldestKey)) OnceSent.Remove(oldestKey);
            }
            Emit(category, msg, 0);
        }

        private static void Emit(string category, string msg, int severity)
        {
            if (string.IsNullOrEmpty(category)) category = "Unity";
            string text = msg ?? "";
            string line = "[" + category + "] " + text;

            // Evita il doppio invio: ErrorSurface inoltra i Debug.Log ad Android.
            ErrorSurface.SuppressNextAndroid();
            if (severity == 2) Debug.LogError(line);
            else if (severity == 1) Debug.LogWarning(line);
            else Debug.Log(line);

            try { UnityBridge.LogToAndroid(category, text); }
            catch (System.Exception) { }
        }

        public static string F(Vector3 v)
        {
            if (v == Vector3.zero) return "0,0,0";
            return v.x.ToString("F2", CultureInfo.InvariantCulture) + "," +
                   v.y.ToString("F2", CultureInfo.InvariantCulture) + "," +
                   v.z.ToString("F2", CultureInfo.InvariantCulture);
        }

        public static string F2(float v)
        {
            return v.ToString("F2", CultureInfo.InvariantCulture);
        }

        /// <summary>Percorso hierarchy (fino a 8 livelli), con instance id per
        /// distinguere due prefab con lo stesso nome nella stessa scena.</summary>
        public static string Path(Transform t)
        {
            if (t == null) return "null";
            var parts = new List<string>();
            for (int i = 0; t != null && i < 8; i++, t = t.parent)
                parts.Add(t.name + "#" + t.GetInstanceID().ToString(CultureInfo.InvariantCulture));
            parts.Reverse();
            return string.Join("/", parts.ToArray());
        }

        public static string Components(GameObject go)
        {
            if (go == null) return "null";
            var parts = new List<string>();
            // GetComponentsInChildren(false) include i componenti del GameObject
            // stesso (e dei figli attivi): basta per riconoscere l'oggetto.
            var comps = go.GetComponentsInChildren<Component>(false);
            for (int i = 0; i < comps.Length; i++)
                if (comps[i] != null) parts.Add(comps[i].GetType().Name);
            return string.Join("+", parts.ToArray());
        }

        /// <summary>Descrizione di un collider/trigger: tipo, path, flag e
        /// dimensioni. Usata solo su eventi rari (ingresso/uscita).</summary>
        public static string Collider(Collider c)
        {
            if (c == null) return "null";
            string s = c.GetType().Name + ":" + Path(c.transform) +
                       " trig=" + c.isTrigger + " on=" + c.enabled;
            var b = c as BoxCollider;
            if (b != null) s += " size=" + F(b.size) + " center=" + F(b.center);
            var sp = c as SphereCollider;
            if (sp != null) s += " r=" + F2(sp.radius);
            var cp = c as CapsuleCollider;
            if (cp != null) s += " r=" + F2(cp.radius) + " h=" + F2(cp.height);
            var mc = c as MeshCollider;
            if (mc != null) s += " mesh=" + (mc.sharedMesh != null ? mc.sharedMesh.name : "null");
            return s;
        }

        /// <summary>Elenco dei collider sovrapposti al punto: serve a capire se
        /// più trigger hanno ricevuto lo stesso ingresso o si sono attivati in
        /// sequenza nello stesso frame.</summary>
        public static string Overlaps(Vector3 worldPos, float radius)
        {
            var hits = Physics.OverlapSphere(worldPos, radius, ~0,
                QueryTriggerInteraction.Collide);
            if (hits == null || hits.Length == 0) return "nessuno";
            var parts = new List<string>();
            int limit = hits.Length < 8 ? hits.Length : 8;
            for (int i = 0; i < limit; i++)
                parts.Add(hits[i].GetType().Name + ":" + hits[i].name +
                          (hits[i].isTrigger ? "[trigger]" : "[solid]"));
            if (hits.Length > limit) parts.Add("..." + (hits.Length - limit) + " altri");
            return string.Join(", ", parts.ToArray());
        }

        /// <summary>Primi nodi dell'interno (fino a [limit]): permette di
        /// riconoscere l'ambiente attivo senza aprire la scena nell'editor.</summary>
        public static string Tree(Transform root, int limit)
        {
            if (root == null) return "null";
            var parts = new List<string>();
            var all = root.GetComponentsInChildren<Transform>(true);
            int n = all.Length < limit ? all.Length : limit;
            for (int i = 0; i < n; i++)
                parts.Add(all[i].name + (all[i].gameObject.activeSelf ? "" : "(off)"));
            if (all.Length > n) parts.Add("..." + (all.Length - n) + " nodi");
            return string.Join(", ", parts.ToArray());
        }

        public static string Counts(Transform root)
        {
            if (root == null) return "null";
            int tr = root.GetComponentsInChildren<Transform>(true).Length;
            int meshes = root.GetComponentsInChildren<MeshFilter>(true).Length;
            int rends = root.GetComponentsInChildren<Renderer>(true).Length;
            var cs = root.GetComponentsInChildren<Collider>(true);
            int cols = cs.Length, triggers = 0;
            for (int j = 0; j < cs.Length; j++) if (cs[j].isTrigger) triggers++;
            int lights = root.GetComponentsInChildren<Light>(true).Length;
            return "nodi=" + tr + " mesh=" + meshes + " renderer=" + rends +
                   " collider=" + cols + " trigger=" + triggers + " luci=" + lights;
        }

        /// <summary>Identifica l'ambito visivo effettivamente caricato nella tasca.</summary>
        public static string InteriorSource(Transform root)
        {
            if (root == null) return "NESSUNO";
            var all = root.GetComponentsInChildren<Transform>(true);
            for (int i = 0; i < all.Length; i++)
            {
                string n = all[i].name;
                if (n == "CountryHouse_Interior_AssetStore" ||
                    n == "mainIndoor01")
                    return "AssetStore/mainIndoor01 (Сountry House FREE)";
                if (n == "Villa300mqTreLivelli") return "HUNTIX Villa300mqTreLivelli";
                if (n == "VillaVittorianaCompleta") return "HUNTIX VillaVittorianaCompleta";
            }
            return "fallback primitive HUNTIX";
        }
    }
}
