using System.Collections;
using System.Collections.Generic;
using UnityEngine;
#if UNITY_WEBGL
using UnityEngine.AddressableAssets;
using UnityEngine.ResourceManagement.AsyncOperations;
#endif

namespace City.Events
{
    /// <summary>
    /// Fase 6 — pacco venue remoto. Su WebGL i prefab dello stadio di calcio
    /// (pack CC0 "Football Soccer Stadium and Club Grounds") non sono nel primo
    /// download: vengono presi dal gruppo Addressables remoto e tenuti in cache
    /// per la sessione. Su Android il percorso storico Resources.Load resta
    /// quello di default e non viene mai toccato.
    ///
    /// Riflesso uova: quando il pacco remoto si carica, VenueDirector costruisce
    /// lo stadio reale e GrantEggs registra ingresso, tribuna e centro campo
    /// con posizione e coordinate nello stesso EggWhereLog di Android.
    /// </summary>
    public static class HuntixVenuePack
    {
        private const string Label = "venue_stadium";

        private static readonly Dictionary<string, GameObject> Prefabs =
            new Dictionary<string, GameObject>(64);
#if UNITY_WEBGL
        private static AsyncOperationHandle<IList<GameObject>> _handle;
        private static Host _host;
#if UNITY_WEBGL && !UNITY_EDITOR
        [System.Runtime.InteropServices.DllImport("__Internal__")]
        private static extern void HuntixWebProgress(float progress, string phase);
#else
        private static void HuntixWebProgress(float progress, string phase) { }
#endif
#endif

        /// <summary>True quando il tentativo di caricamento e' terminato, anche
        /// in caso di fallimento (cosi' il direttore non resta in attesa).</summary>
        public static bool Settled { get; private set; }

        public static bool RemoteReady { get; private set; }

        public static int Count { get { return Prefabs.Count; } }

        /// <summary>Avvia il preload una sola volta. Chiamato da VenueDirector
        /// all'avvio; su Android non fa nulla (Resources resta sincrono).</summary>
        public static void BeginPreload()
        {
#if UNITY_WEBGL
            if (Settled || _host != null) return;
            var go = new GameObject("HuntixVenuePack");
            Object.DontDestroyOnLoad(go);
            _host = go.AddComponent<Host>();
            _host.StartCoroutine(_host.Load());
#else
            Settled = true;
#endif
        }

        /// <summary>Sostituisce il Resources.Load dei pezzi dello stadio: usa la
        /// cache remota solo se il bundle e' pronto, altrimenti ricade sul
        /// percorso esistente. Nessun sistema veniva rimosso o disattivato.</summary>
        public static GameObject Get(string folder, string name)
        {
#if UNITY_WEBGL
            GameObject prefab;
            if (Prefabs.TryGetValue(name, out prefab)) return prefab;
#endif
            return Resources.Load<GameObject>("EventVenues/" + folder + "/" + name);
        }

#if UNITY_WEBGL
        private static void Release()
        {
            if (_handle.IsValid() &&
                (_handle.Status == AsyncOperationStatus.Succeeded ||
                 _handle.Status == AsyncOperationStatus.Failed))
                Addressables.Release(_handle);
            Prefabs.Clear();
            _host = null;
        }

        private class Host : MonoBehaviour
        {
            public IEnumerator Load()
            {
                float t0 = Time.realtimeSinceStartup;
                _handle = Addressables.LoadAssetsAsync<GameObject>(Label, null);
                // Barra del browser: avanzamento del bundle remoto (Fase 6).
                // Si aggiorna solo sui cambi >=1% per non intasare il canale.
                float lastSent = -1f;
                HuntixWebProgress(0f, "remote");
                while (!_handle.IsDone)
                {
                    float p = _handle.PercentComplete;
                    if (p > lastSent + 0.01f)
                    {
                        HuntixWebProgress(p, "remote");
                        lastSent = p;
                    }
                    yield return null;
                }

                using (City.Diagnostics.PerfProbe.Measure("remote-pack"))
                {
                    if (_handle.Status == AsyncOperationStatus.Succeeded &&
                        _handle.Result != null)
                    {
                        var list = _handle.Result;
                        for (int i = 0; i < list.Count; i++)
                        {
                            if (list[i] == null) continue;
                            Prefabs[list[i].name] = list[i];
                        }
                        RemoteReady = Prefabs.Count > 0;
                    }
                    else
                    {
                        RemoteReady = false;
                    }
                }

                Settled = true;
                HuntixWebProgress(1f, "done");
                float seconds = Time.realtimeSinceStartup - t0;
                string esito = RemoteReady
                    ? "pronto pezzi=" + Count
                    : "non disponibile — fallback procedurale";
                City.OSM.OsmDiag.Log("[HuntixVenuePack] pacco remoto " + esito +
                            " in " + seconds.ToString("F2") + "s");
                City.Diagnostics.SessionTelemetry.Ensure().Mark(
                    "PACK remoto {0} in {1:F2}s (uova stadio con posizione)",
                    esito, seconds);
            }

            private void OnDestroy()
            {
                Release();
            }
        }
#endif
    }
}
