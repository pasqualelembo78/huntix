#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HuntixInteractable.h"
#include "HuntixInteractionSubsystem.generated.h"

/**
 * Registro centrale degli oggetti interattivi e ponte di persistenza.
 *
 * - Gli attori interattivi (fixture e prop) si registrano con il proprio id
 *   stabile; se c'e' uno stato salvato arrivato da Android viene applicato
 *   subito, anche se l'attore nasce dopo lo snapshot.
 * - Android -> Unreal: HouseStateSnapshot contiene props, interactables,
 *   bisogni e inventario. Unreal -> Android: ogni cambiamento manda
 *   HouseInteractableChanged / HousePropState / HouseNeedsChanged /
 *   HouseInventoryChanged.
 */
UCLASS()
class HUNTIX_API UHuntixInteractionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void RegisterActor(AActor* Actor, const FString& Id);
	void UnregisterActor(const FString& Id, AActor* Actor);

	void HandleAndroidEvent(const FString& Event, const FString& Json);

	/** Snapshot salvato (stringa JSON) per bisogni/inventario, o stringa vuota. */
	FString GetNeedsSnapshot() const { return PendingNeedsJson; }
	FString GetInventorySnapshot() const { return PendingInventoryJson; }

	/** Kit riparazione forniti da Android (default 1). */
	int32 GetRepairKits() const { return RepairKits; }

	/** Incrementato ogni volta che arriva uno snapshot: il player lo applica. */
	int32 GetSnapshotVersion() const { return SnapshotVersion; }

	/** Chiede ad Android lo snapshot (per rientri senza riavvio Activity). */
	void RequestSnapshot();

private:
	void ApplyPendingTo(AActor* Actor, const FString& Id);
	void ApplySnapshotJson(const FString& Json);
	void ApplyPropJson(const FString& Id, const TSharedPtr<class FJsonObject>& Obj);

	TMap<FString, TWeakObjectPtr<AActor>> Actors;
	TMap<FString, FInteractableState> PendingInteractables;
	TMap<FString, FString> PendingPropsJson;
	FString PendingNeedsJson;
	FString PendingInventoryJson;
	int32 RepairKits = 1;
	int32 SnapshotVersion = 0;
	bool bHasSnapshot = false;
};
