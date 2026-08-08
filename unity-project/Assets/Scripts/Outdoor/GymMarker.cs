using UnityEngine;

namespace Huntix.Outdoor
{
    public class GymMarker : GameplayMarker
    {
        public string poiId;
        public long cooldownMs;

        public override void OnTap()
        {
            if (EsploraGameplayManager.Instance != null)
                EsploraGameplayManager.Instance.OnGymTapped(this);
        }
    }
}
