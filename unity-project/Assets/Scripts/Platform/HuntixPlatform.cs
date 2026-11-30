namespace Huntix.Platform
{
    /// <summary>
    /// Punto unico di accesso alla piattaforma corrente. La scelta è fatta a
    /// compile-time: Android continua a usare il bridge JNI storico, WebGL
    /// usa localStorage + eventi JS. Nessun sistema esistente viene rimosso.
    /// </summary>
    public static class HuntixPlatform
    {
#if UNITY_WEBGL && !UNITY_EDITOR
        private static readonly IHuntixPlatform Instance = new WebHuntixPlatform();
#else
        private static readonly IHuntixPlatform Instance = new AndroidHuntixPlatform();
#endif

        public static IHuntixPlatform Current { get { return Instance; } }
    }
}
