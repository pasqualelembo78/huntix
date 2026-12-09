#pragma once

#include "CoreMinimal.h"

/**
 * Luoghi demo condivisi tra GameMode (spawn/teleport del pedone) e
 * WorldBuilder (esclusione degli edifici OSM sovrapposti).
 *
 * Tenere qui i valori evita che le due parti vadano fuori sincrono.
 */
namespace HuntixPlaces
{
	/** Edificio civico entrabile di Via Silvio Pellico (Foggia). */
	constexpr double LandmarkLat = 41.45631;
	constexpr double LandmarkLng = 15.53770;

	/**
	 * Raggio (metri) attorno al landmark in cui non generare edifici OSM.
	 * Senza questa esclusione il cubo di collisione invisibile di un edificio
	 * OSM puo' riempire la stanza demo e bloccare il pedone sulla porta.
	 */
	constexpr double LandmarkClearRadiusM = 14.0;

	/** Distanza (cm) a sud della porta in cui posizionare il pedone. */
	constexpr double LandmarkDoorOffsetCm = 800.0;

	/** Casa di partenza del player (spawn + punto salvataggio), vicino al landmark. */
	constexpr double StarterHouseLat = 41.45636;
	constexpr double StarterHouseLng = 15.53784;
	constexpr double StarterHouseClearRadiusM = 18.0;

	// ── Sgombero per IMPRONTA della villa e del vicinato ─────────────────────
	// La villa non e' un punto: e' 26 x 16 m. L'esclusione per solo centro
	// (StarterHouseClearRadiusM) lasciava passare i blocchi OSM grandi, il cui
	// centro sta a 25-60 m ma il cui cubo di collisione entra in casa: il pawn
	// finiva per camminare sui TETTI degli edifici cittadini (Z casa +81 cm).
	// Qui si descrive l'impronta reale e la si testa contro quella degli
	// edifici (separating axis theorem, vedi HuntixWorldBuilder).
	constexpr double StarterHouseHalfWidthM = 13.0;   // 26 m / 2
	constexpr double StarterHouseHalfDepthM = 8.0;    // 16 m / 2
	/** Margine di sicurezza attorno alla villa (gronda, plinto, sporgenze). */
	constexpr double StarterHouseFootprintPadM = 2.5;

	/** Vicinato demo: offset dal centro villa (cm, gia' usati dal GameMode). */
	struct FStarterNeighborFootprint
	{
		double OffsetXM;   // est
		double OffsetYM;   // nord
		double HalfWidthM;
		double HalfDepthM;
	};

	inline const FStarterNeighborFootprint* StarterNeighborFootprints(int32& OutCount)
	{
		// Stessi offset di AHuntixGameMode::SpawnStarterHouse (Quaternius,
		// Kenney, Loafbrr): 6 x 6 m ciascuna.
		static const FStarterNeighborFootprint Neighbors[3] = {
			{  26.0,  0.0, 3.0, 3.0 },
			{ -26.0,  0.0, 3.0, 3.0 },
			{   0.0, 19.0, 3.0, 3.0 },
		};
		OutCount = 3;
		return Neighbors;
	}
}
