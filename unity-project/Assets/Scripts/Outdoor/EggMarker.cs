using UnityEngine;

namespace Huntix.Outdoor
{
    public class EggMarker : GameplayMarker
    {
        public string eggId;
        public string rarity;
        public int catchRadiusM;

        public override void OnTap()
        {
            if (EsploraGameplayManager.Instance != null)
                EsploraGameplayManager.Instance.OnEggTapped(this);
        }
    }
}
