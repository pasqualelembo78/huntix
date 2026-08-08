using UnityEngine;

namespace Huntix.Outdoor
{
    /// <summary>
    /// Base per i marker di gameplay Esplora (uova e palestre).
    /// Il tap è instradato qui da ExploreInputHandler prima dei marker POI OSM.
    /// </summary>
    public abstract class GameplayMarker : MonoBehaviour
    {
        public abstract void OnTap();
    }
}
