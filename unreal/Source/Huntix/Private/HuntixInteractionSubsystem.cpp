#include "HuntixInteractionSubsystem.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixInteractableActor.h"
#include "HuntixPropActor.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void UHuntixInteractionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogHuntix, Log, TEXT("[Interaction] subsystem inizializzato"));
}

void UHuntixInteractionSubsystem::Deinitialize()
{
	Actors.Reset();
	PendingInteractables.Reset();
	PendingPropsJson.Reset();
	Super::Deinitialize();
}

void UHuntixInteractionSubsystem::RegisterActor(AActor* Actor, const FString& Id)
{
	if (!Actor || Id.IsEmpty()) return;
	Actors.Add(Id, Actor);
	ApplyPendingTo(Actor, Id);
}

void UHuntixInteractionSubsystem::UnregisterActor(const FString& Id, AActor* Actor)
{
	if (Id.IsEmpty()) return;
	const TWeakObjectPtr<AActor>* Found = Actors.Find(Id);
	if (Found == nullptr) return;
	if (Actor == nullptr || Found->Get() == Actor)
	{
		Actors.Remove(Id);
	}
}

void UHuntixInteractionSubsystem::ApplyPendingTo(AActor* Actor, const FString& Id)
{
	if (!Actor) return;

	if (const FInteractableState* State = PendingInteractables.Find(Id))
	{
		if (IHuntixInteractable* Inter = Cast<IHuntixInteractable>(Actor))
		{
			Inter->ApplyInteractableState(*State);
		}
	}

	if (const FString* PropJson = PendingPropsJson.Find(Id))
	{
		if (AHuntixPropActor* Prop = Cast<AHuntixPropActor>(Actor))
		{
			FHuntixPropState S;
			S.PropId = Id;
			TSharedPtr<FJsonObject> Obj;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(*PropJson);
			if (FJsonSerializer::Deserialize(Reader, Obj) && Obj.IsValid())
			{
				Obj->TryGetBoolField(TEXT("broken"), S.bBroken);
				Obj->TryGetBoolField(TEXT("collected"), S.bCollected);
				double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0;
				Obj->TryGetNumberField(TEXT("x"), X);
				Obj->TryGetNumberField(TEXT("y"), Y);
				Obj->TryGetNumberField(TEXT("z"), Z);
				Obj->TryGetNumberField(TEXT("yaw"), Yaw);
				S.Location = FVector(X, Y, Z);
				S.Rotation = FRotator(0.f, Yaw, 0.f);
				Prop->ApplyState(S);
			}
		}
	}
}

void UHuntixInteractionSubsystem::HandleAndroidEvent(const FString& Event, const FString& Json)
{
	if (Event == TEXT("HouseStateSnapshot"))
	{
		ApplySnapshotJson(Json);
	}
	else if (Event == TEXT("HouseEconomy"))
	{
		UE_LOG(LogHuntix, Log, TEXT("[Interaction] economia: %s"), *Json);
	}
}

void UHuntixInteractionSubsystem::RequestSnapshot()
{
	FHuntixAndroidBridge::SendToAndroid(TEXT("RequestHouseState"), TEXT("{}"));
}

void UHuntixInteractionSubsystem::ApplySnapshotJson(const FString& Json)
{
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		UE_LOG(LogHuntix, Warning, TEXT("[Interaction] snapshot casa non valido"));
		return;
	}
	bHasSnapshot = true;
	++SnapshotVersion;

	int32 Kits = RepairKits;
	if (Obj->TryGetNumberField(TEXT("repairKits"), Kits)) RepairKits = FMath::Max(0, Kits);

	const TSharedPtr<FJsonObject>* Props = nullptr;
	if (Obj->TryGetObjectField(TEXT("props"), Props) && Props && (*Props).IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Props)->Values)
		{
			if (!Pair.Value.IsValid() || Pair.Value->Type != EJson::Object) continue;
			const TSharedPtr<FJsonObject> PObj = Pair.Value->AsObject();
			if (!PObj.IsValid()) continue;
			// Serializza l'oggetto per conservarlo anche se l'attore nasce dopo.
			FString Serialized;
			const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Serialized);
			FJsonSerializer::Serialize(PObj.ToSharedRef(), Writer);
			PendingPropsJson.Add(Pair.Key, Serialized);
			if (const TWeakObjectPtr<AActor>* Found = Actors.Find(Pair.Key))
			{
				if (AHuntixPropActor* Prop = Cast<AHuntixPropActor>(Found->Get()))
				{
					FHuntixPropState S;
					S.PropId = Pair.Key;
					PObj->TryGetBoolField(TEXT("broken"), S.bBroken);
					PObj->TryGetBoolField(TEXT("collected"), S.bCollected);
					double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0;
					PObj->TryGetNumberField(TEXT("x"), X);
					PObj->TryGetNumberField(TEXT("y"), Y);
					PObj->TryGetNumberField(TEXT("z"), Z);
					PObj->TryGetNumberField(TEXT("yaw"), Yaw);
					S.Location = FVector(X, Y, Z);
					S.Rotation = FRotator(0.f, Yaw, 0.f);
					Prop->ApplyState(S);
				}
			}
		}
	}

	const TSharedPtr<FJsonObject>* Inters = nullptr;
	if (Obj->TryGetObjectField(TEXT("interactables"), Inters) && Inters && (*Inters).IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Inters)->Values)
		{
			if (!Pair.Value.IsValid() || Pair.Value->Type != EJson::Object) continue;
			const TSharedPtr<FJsonObject> IObj = Pair.Value->AsObject();
			if (!IObj.IsValid()) continue;

			FInteractableState State;
			State.Id = Pair.Key;
			int32 Kind = 0;
			IObj->TryGetNumberField(TEXT("kind"), Kind);
			State.Kind = Kind;
			IObj->TryGetBoolField(TEXT("open"), State.bOpen);
			IObj->TryGetBoolField(TEXT("on"), State.bOn);
			IObj->TryGetBoolField(TEXT("locked"), State.bLocked);
			IObj->TryGetBoolField(TEXT("broken"), State.bBroken);
			IObj->TryGetBoolField(TEXT("collected"), State.bCollected);
			IObj->TryGetBoolField(TEXT("running"), State.bRunning);
			int32 Amount = 0;
			IObj->TryGetNumberField(TEXT("amount"), Amount);
			State.Amount = Amount;
			double Value = 0.0, Value2 = 0.0;
			IObj->TryGetNumberField(TEXT("value"), Value);
			IObj->TryGetNumberField(TEXT("value2"), Value2);
			State.Value = (float)Value;
			State.Value2 = (float)Value2;
			double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0;
			IObj->TryGetNumberField(TEXT("x"), X);
			IObj->TryGetNumberField(TEXT("y"), Y);
			IObj->TryGetNumberField(TEXT("z"), Z);
			IObj->TryGetNumberField(TEXT("yaw"), Yaw);
			State.Location = FVector(X, Y, Z);
			State.Rotation = FRotator(0.f, Yaw, 0.f);
			IObj->TryGetStringField(TEXT("extra"), State.Extra);

			PendingInteractables.Add(Pair.Key, State);
			if (const TWeakObjectPtr<AActor>* Found = Actors.Find(Pair.Key))
			{
				if (IHuntixInteractable* Inter = Cast<IHuntixInteractable>(Found->Get()))
				{
					Inter->ApplyInteractableState(State);
				}
			}
		}
	}

	const TSharedPtr<FJsonObject>* Needs = nullptr;
	if (Obj->TryGetObjectField(TEXT("needs"), Needs) && Needs && (*Needs).IsValid())
	{
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&PendingNeedsJson);
		FJsonSerializer::Serialize((*Needs).ToSharedRef(), Writer);
	}

	const TSharedPtr<FJsonObject>* Inventory = nullptr;
	if (Obj->TryGetObjectField(TEXT("inventory"), Inventory) && Inventory && (*Inventory).IsValid())
	{
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&PendingInventoryJson);
		FJsonSerializer::Serialize((*Inventory).ToSharedRef(), Writer);
	}

	UE_LOG(LogHuntix, Log,
		TEXT("[Interaction] snapshot applicato: %d interactables, %d props, kits=%d"),
		PendingInteractables.Num(), PendingPropsJson.Num(), RepairKits);
}
