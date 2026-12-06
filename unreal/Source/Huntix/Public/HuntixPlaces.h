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
}
