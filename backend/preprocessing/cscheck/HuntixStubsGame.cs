// Stub residui: classi reali ANCORA escluse dal check (vedi EXCL in check.sh).
// Game.cs e UIManager.cs ora compilano davvero: i loro stub sono stati tolti.
using UnityEngine;

namespace City.World
{
    // stub di World/InteractDoor.cs (escluso dal check). Namespace e API
    // allineati al file reale: Game.cs chiama Initialize() all'avvio.
    public class InteractDoor : MonoBehaviour
    {
        public bool IsFocused => false;
        public string label = "";
        public bool useDoorLatch;
        public static void Initialize() {}
        public static void SetLatchAll(bool on) {}
        public void Interact() {}
    }
}

namespace City.Economy
{
    // stub di EggController.cs (escluso dal check)
    public class EggController : MonoBehaviour
    {
        public enum Rarity { Common, Uncommon, Rare, Epic, Legendary }
        public enum EggType { Strada, Parco, Bosco, Albero, Edificio, Terra, Acqua, Aria, Sabbia, Fango, Breccia, Lavoro, Consegna, Budget }
        public Rarity rarity;
        public EggType eggType;
        public int value = 10;
        public float captureMultiplier = 1f;
        // Campi del riflesso uova (uovo nel cassetto): usati da ContainerEgg/Game.
        public string placeHint = "";
        public string containerEggKey = "";
        public bool Captured => false;
        public bool PlayerNearCanRadar => true;
        public void OnCaptured() {}
        public void StartCapture() {}
        public void Init(UnityEngine.Vector3 position, Rarity r, EggType t = EggType.Strada) { rarity = r; eggType = t; }
    }
}

namespace City.UI
{
    // stub di UI/DynamicJoystick.cs (escluso dal check)
    public class DynamicJoystick : MonoBehaviour
    {
        public float radius = 120f;
        public Vector2 Value => Vector2.zero;
        public void Configure(RectTransform root, RectTransform baseRt, RectTransform handleRt) {}
    }

    // stub di UI/OrbitZone.cs (escluso dal check)
    public class OrbitZone : MonoBehaviour
    {
        public System.Action<Vector2> OnLookDelta;
    }

    // stub di UI/LegalManager.cs (escluso dal check)
    public class LegalManager : MonoBehaviour
    {
        public bool IsVisible => false;
        public void Init(UnityEngine.UI.Canvas parentCanvas, RectTransform parentRoot) {}
        public void Show() {}
        public void Hide() {}
    }

    public class ScreenFader : UnityEngine.MonoBehaviour
    {
        public float duration = 0.4f;
        public UnityEngine.UI.Image image;
        public void FadeToBlack(System.Action done) {}
        public void FadeFromBlack(System.Action done) {}
        public static void FadeToBlackGlobal(System.Action done) {}
        public static void FadeFromBlackGlobal(System.Action done) {}
    }
}

namespace UnityEngine.InputSystem.UI
{
    // stub del pacchetto Input System usato da UIManager
    public class InputSystemUIInputModule : MonoBehaviour
    {
        public void AssignDefaultActions() {}
    }
}
