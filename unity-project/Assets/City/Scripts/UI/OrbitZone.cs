using UnityEngine;
using UnityEngine.EventSystems;
using City.OSM;

namespace City.UI
{
    public class OrbitZone : MonoBehaviour, IPointerDownHandler, IDragHandler, IPointerUpHandler
    {
        private bool active;
        private float lastX;
        private float lastY;

        public bool IsActive { get { return active; } }

        /// <summary>Delta del dito in pixel (X = orbita, Y = sguardo su/giù).
        /// Il vecchio evento solo-X e' stato esteso: la zona destra dello
        /// schermo ora muove la vista in tutte le direzioni.</summary>
        public event System.Action<Vector2> OnLookDelta;

        /// <summary>
        /// Con la mappa espansa aperta lo schermo e' coperto da un overlay
        /// trasparente ai raycast: i tocco sulla mappa non devono ruotare la
        /// camera del personaggio sotto.
        /// </summary>
        private static bool MapOpen()
        {
            return MapSelectUI.Instance != null && MapSelectUI.Instance.IsOpen;
        }

        public void OnPointerDown(PointerEventData eventData)
        {
            if (MapOpen()) return;
            active = true;
            lastX = eventData.position.x;
            lastY = eventData.position.y;
        }

        public void OnDrag(PointerEventData eventData)
        {
            if (!active) return;
            if (MapOpen())
            {
                // l'overlay si e' aperto sotto il dito: non ruotare oltre
                active = false;
                return;
            }
            Vector2 delta = new Vector2(
                eventData.position.x - lastX,
                eventData.position.y - lastY);
            lastX = eventData.position.x;
            lastY = eventData.position.y;
            OnLookDelta?.Invoke(delta);
        }

        public void OnPointerUp(PointerEventData eventData)
        {
            active = false;
        }
    }
}
