#pragma once

#include "CoreMinimal.h"

/**
 * Ponte bidirezionale Unreal <-> Android (Mandato §3).
 *
 * I nomi evento e i campi JSON sono gli STESSI del bridge Unity attuale:
 * Android puo' continuare a usare Bridge.onUnityMessage(event, json) senza
 * conoscere il motore grafico che ha generato l'evento.
 */
class HUNTIX_API FHuntixAndroidBridge
{
public:
	/** Unreal -> Android. Su desktop/iOS scrive solo nel log di sviluppo. */
	static bool SendToAndroid(const FString& Event, const FString& Json);

	/** Scrive uno stato del motore nel log disco dell'app (city3d_debug.log). */
	static void Diag(const FString& Message);

	/** Android -> Unreal. Chiamata dal metodo nativo JNI e dal layer di test. */
	/** Rilascia gli eventi arrivati prima della creazione dei subsystem. */
	static bool FlushPending();

	static void DispatchFromAndroid(const FString& Event, const FString& Json);
};
