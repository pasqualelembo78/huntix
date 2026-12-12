#include "HuntixNeedsComponent.h"

#include "HuntixAndroidBridge.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FString NeedsEscapeJson(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		return Out;
	}
}

UHuntixNeedsComponent::UHuntixNeedsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = 1.0f;
}

void UHuntixNeedsComponent::BeginPlay()
{
	Super::BeginPlay();
	// Nessuna notifica iniziale: lo snapshot salvato arriva da Android dopo
	// questa BeginPlay. Notificare qui i valori di default sovrascriverebbe
	// il salvataggio prima ancora di poterlo applicare.
}

void UHuntixNeedsComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Decadimento lento. Se fame o sete sono a zero l'energia cala piu' in fretta.
	Hunger = FMath::Clamp(Hunger - 0.020f * DeltaTime, 0.f, 100.f);
	Thirst = FMath::Clamp(Thirst - 0.028f * DeltaTime, 0.f, 100.f);
	Hygiene = FMath::Clamp(Hygiene - 0.010f * DeltaTime, 0.f, 100.f);
	const float EnergyDrain = (Hunger <= 0.f || Thirst <= 0.f) ? 0.045f : 0.015f;
	Energy = FMath::Clamp(Energy - EnergyDrain * DeltaTime, 0.f, 100.f);

	NeedNotifyAccum += DeltaTime;
	if (NeedNotifyAccum >= 5.f)
	{
		NeedNotifyAccum = 0.f;
		NotifyNeeds(false);
	}
}

void UHuntixNeedsComponent::ModifyNeed(const FString& Need, float Delta)
{
	if (Need.Equals(TEXT("hunger"), ESearchCase::IgnoreCase)) Hunger = FMath::Clamp(Hunger + Delta, 0.f, 100.f);
	else if (Need.Equals(TEXT("thirst"), ESearchCase::IgnoreCase)) Thirst = FMath::Clamp(Thirst + Delta, 0.f, 100.f);
	else if (Need.Equals(TEXT("energy"), ESearchCase::IgnoreCase)) Energy = FMath::Clamp(Energy + Delta, 0.f, 100.f);
	else if (Need.Equals(TEXT("hygiene"), ESearchCase::IgnoreCase)) Hygiene = FMath::Clamp(Hygiene + Delta, 0.f, 100.f);
	NotifyNeeds(true);
}

float UHuntixNeedsComponent::GetNeed(const FString& Need) const
{
	if (Need.Equals(TEXT("hunger"), ESearchCase::IgnoreCase)) return Hunger;
	if (Need.Equals(TEXT("thirst"), ESearchCase::IgnoreCase)) return Thirst;
	if (Need.Equals(TEXT("energy"), ESearchCase::IgnoreCase)) return Energy;
	if (Need.Equals(TEXT("hygiene"), ESearchCase::IgnoreCase)) return Hygiene;
	return 0.f;
}

void UHuntixNeedsComponent::AddInventory(const FString& Item, int32 Count)
{
	if (Item.IsEmpty() || Count == 0) return;
	int32& Slot = Inventory.FindOrAdd(Item);
	Slot = FMath::Max(0, Slot + Count);
	if (Slot == 0) Inventory.Remove(Item);
	NotifyInventory();
}

bool UHuntixNeedsComponent::ConsumeInventory(const FString& Item, int32 Count)
{
	int32* Slot = Inventory.Find(Item);
	if (Slot == nullptr || *Slot < Count) return false;
	*Slot -= Count;
	if (*Slot <= 0) Inventory.Remove(Item);
	NotifyInventory();
	return true;
}

int32 UHuntixNeedsComponent::GetInventory(const FString& Item) const
{
	const int32* Slot = Inventory.Find(Item);
	return Slot ? *Slot : 0;
}

void UHuntixNeedsComponent::ApplyNeedsSnapshot(const FString& Json)
{
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return;
	double V = 0.0;
	if (Obj->TryGetNumberField(TEXT("hunger"), V)) Hunger = (float)V;
	if (Obj->TryGetNumberField(TEXT("thirst"), V)) Thirst = (float)V;
	if (Obj->TryGetNumberField(TEXT("energy"), V)) Energy = (float)V;
	if (Obj->TryGetNumberField(TEXT("hygiene"), V)) Hygiene = (float)V;
	Hunger = FMath::Clamp(Hunger, 0.f, 100.f);
	Thirst = FMath::Clamp(Thirst, 0.f, 100.f);
	Energy = FMath::Clamp(Energy, 0.f, 100.f);
	Hygiene = FMath::Clamp(Hygiene, 0.f, 100.f);
}

void UHuntixNeedsComponent::ApplyInventorySnapshot(const FString& Json)
{
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid()) return;
	Inventory.Reset();
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Obj->Values)
	{
		int32 Amount = 0;
		if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Amount))
		{
			if (Amount > 0) Inventory.Add(Pair.Key, Amount);
		}
	}
}

void UHuntixNeedsComponent::NotifyNeeds(bool bForce)
{
	if (!bForce
		&& FMath::Abs(Hunger - LastSentHunger) < 1.f
		&& FMath::Abs(Thirst - LastSentThirst) < 1.f
		&& FMath::Abs(Energy - LastSentEnergy) < 1.f
		&& FMath::Abs(Hygiene - LastSentHygiene) < 1.f)
	{
		return;
	}
	LastSentHunger = Hunger;
	LastSentThirst = Thirst;
	LastSentEnergy = Energy;
	LastSentHygiene = Hygiene;
	const FString Json = FString::Printf(
		TEXT("{\"hunger\":%.1f,\"thirst\":%.1f,\"energy\":%.1f,\"hygiene\":%.1f}"),
		Hunger, Thirst, Energy, Hygiene);
	FHuntixAndroidBridge::SendToAndroid(TEXT("HouseNeedsChanged"), Json);
}

void UHuntixNeedsComponent::NotifyInventory()
{
	FString Body;
	for (const TPair<FString, int32>& Pair : Inventory)
	{
		if (!Body.IsEmpty()) Body += TEXT(",");
		Body += FString::Printf(TEXT("\"%s\":%d"), *NeedsEscapeJson(Pair.Key), Pair.Value);
	}
	FHuntixAndroidBridge::SendToAndroid(TEXT("HouseInventoryChanged"),
		FString::Printf(TEXT("{%s}"), *Body));
}
