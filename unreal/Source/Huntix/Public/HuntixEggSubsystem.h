#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HuntixEggTypes.h"
#include "HuntixEggSubsystem.generated.h"

/**
 * Registro delle uova posizionali di Unreal.
 *
 * Riflesso della caccia alle uova (Mandato §4): ogni nuova area 3D ospita
 * uova con luogo e coordinate. Il registro e' l'unico punto che emette gli
 * eventi sul bridge, con gli stessi payload del motore precedente.
 */
UCLASS()
class HUNTIX_API UHuntixEggSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Origine geografica del mondo 3D, inviata da Android all'apertura. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	void SetGeoOrigin(double Lat, double Lng);

	/**
	 * Riflesso uova dello stadio di calcio: ingresso, tribuna ovest e
	 * centro campo, sulle stesse posizioni del builder CC0 di unity-project.
	 * Emette un FeatureEggHidden per ogni uovo.
	 */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	void RegisterStadiumEggs();

	/** Aggiunge un uovo al registro (idempotente) e notifica Android. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	bool AddEgg(const FHuntixEggRecord& Egg);

	/**
	 * Cattura canonica: emette EggCapturedInCity con id stabile, rarita',
	 * premi, coordinate e luogo. Idempotente: un uovo viene contato una sola.
	 */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	bool CollectEgg(const FString& Id);

	/** Snapshot per Android (ripristino bidirezionale Android -> Unreal). */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	FString ExportSnapshot() const;

	/** True se l'uovo e' gia' stato raccolto (anche via snapshot Android). */
	UFUNCTION(BlueprintPure, Category = "Huntix|Uova")
	bool IsEggCollected(const FString& Id) const;

	/** Modalita' richiesta dall'app: outdoor/reallife/indoor/miacitta. */
	UFUNCTION(BlueprintPure, Category = "Huntix|Uova")
	FString GetActiveMode() const { return ActiveMode; }

	/** Eventi ricevuti dal profilo Android. */
	UFUNCTION(BlueprintCallable, Category = "Huntix|Uova")
	void HandleAndroidEvent(const FString& Event, const FString& Json);

	UFUNCTION(BlueprintPure, Category = "Huntix|Uova")
	TArray<FHuntixEggRecord> GetEggs() const { return Eggs; }

private:
	FString RarityId(EHuntixRarity Rarity) const;
	FString FantasyName(EHuntixRarity Rarity) const;
	void SendFeatureEggHidden(const FHuntixEggRecord& Egg);
	void SendEggCaptured(const FHuntixEggRecord& Egg);
	void GeoFromLocal(float LocalX, float LocalY, double& OutLat, double& OutLng) const;

	UPROPERTY()
	TArray<FHuntixEggRecord> Eggs;

	/** Id gia' raccolti secondo lo snapshot Android (uova non ancora in scena). */
	TSet<FString> CollectedIds;

	FString ActiveMode = TEXT("outdoor");
	double OriginLat = 0.0;
	double OriginLng = 0.0;
};
