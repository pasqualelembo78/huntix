#include "HuntixEggSubsystem.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString SerializeJson(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ParseJson(const FString& Json)
	{
		TSharedPtr<FJsonObject> Object;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Object)) return nullptr;
		return Object;
	}

	int64 NowMs()
	{
		const FDateTime Now = FDateTime::UtcNow();
		return Now.ToUnixTimestamp() * 1000 + Now.GetMillisecond();
	}

	FString LatString(double Lat) { return FString::Printf(TEXT("%.6f"), Lat); }
	FString LngString(double Lng) { return FString::Printf(TEXT("%.6f"), Lng); }
}

void UHuntixEggSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogHuntix, Log, TEXT("Registro uova Unreal pronto (5 rarita', bridge Android)."));
}

void UHuntixEggSubsystem::SetGeoOrigin(double Lat, double Lng)
{
	OriginLat = Lat;
	OriginLng = Lng;
}

void UHuntixEggSubsystem::GeoFromLocal(float LocalX, float LocalY,
	double& OutLat, double& OutLng) const
{
	// Conversione locale, sufficiente per un impianto sportivo (centinaia di
	// metri): il backend OSM resta la fonte authoritative per il mondo reale.
	constexpr double MetersPerDegree = 111320.0;
	OutLat = OriginLat + static_cast<double>(LocalY) / MetersPerDegree;
	const double CosLat = FMath::Max(0.01,
		FMath::Cos(FMath::DegreesToRadians(OutLat)));
	OutLng = OriginLng + static_cast<double>(LocalX) / (MetersPerDegree * CosLat);
}

bool UHuntixEggSubsystem::AddEgg(const FHuntixEggRecord& Egg)
{
	for (const FHuntixEggRecord& Existing : Eggs)
	{
		if (Existing.Id == Egg.Id) return false;
	}

	FHuntixEggRecord Record = Egg;
	if (Record.TimestampMs <= 0) Record.TimestampMs = NowMs();
	Eggs.Add(Record);
	SendFeatureEggHidden(Record);
	return true;
}

void UHuntixEggSubsystem::RegisterStadiumEggs()
{
	struct FStadiumEgg
	{
		const TCHAR* Id;
		const TCHAR* Label;
		const TCHAR* Place;
		float LocalX;
		float LocalY;
		EHuntixRarity Rarity;
	};

	// Stesse posizioni del nuovo stadio CC0: ingresso Sud-Est, tribuna Ovest
	// e centro campo. Riflesso uova del Mandato §4 con luogo registrato.
	const FStadiumEgg Specs[] = {
		{ TEXT("stadio-ingresso"), TEXT("Uovo all'ingresso dello stadio"),
		  TEXT("stadio→ingresso"), 44.f, 62.f, EHuntixRarity::Uncommon },
		{ TEXT("stadio-tribuna"), TEXT("Uovo in tribuna ovest"),
		  TEXT("stadio→tribuna ovest"), -36.6f, 0.f, EHuntixRarity::Rare },
		{ TEXT("stadio-centro-campo"), TEXT("Uovo del centro campo"),
		  TEXT("stadio→centro campo"), 0.f, 0.f, EHuntixRarity::Epic }
	};

	for (const FStadiumEgg& Spec : Specs)
	{
		FHuntixEggRecord Egg;
		Egg.Id = Spec.Id;
		Egg.Label = Spec.Label;
		Egg.Place = Spec.Place;
		Egg.Rarity = Spec.Rarity;
		GeoFromLocal(Spec.LocalX, Spec.LocalY, Egg.Lat, Egg.Lng);
		AddEgg(Egg);
	}
}

void UHuntixEggSubsystem::SendFeatureEggHidden(const FHuntixEggRecord& Egg)
{
	TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("feature"), Egg.Id);
	Json->SetStringField(TEXT("label"), Egg.Label);
	Json->SetStringField(TEXT("lat"), LatString(Egg.Lat));
	Json->SetStringField(TEXT("lng"), LngString(Egg.Lng));
	Json->SetStringField(TEXT("place"), Egg.Place);
	Json->SetNumberField(TEXT("tsMt"), static_cast<double>(Egg.TimestampMs));
	FHuntixAndroidBridge::SendToAndroid(TEXT("FeatureEggHidden"), SerializeJson(Json));
}

FString UHuntixEggSubsystem::RarityId(EHuntixRarity Rarity) const
{
	switch (Rarity)
	{
	case EHuntixRarity::Common: return TEXT("common");
	case EHuntixRarity::Uncommon: return TEXT("uncommon");
	case EHuntixRarity::Rare: return TEXT("rare");
	case EHuntixRarity::Epic: return TEXT("epic");
	case EHuntixRarity::Legendary: return TEXT("legendary");
	}
	return TEXT("common");
}

FString UHuntixEggSubsystem::FantasyName(EHuntixRarity Rarity) const
{
	switch (Rarity)
	{
	case EHuntixRarity::Legendary: return TEXT("Uovo leggendario di MiAcittà");
	case EHuntixRarity::Epic: return TEXT("Uovo epico di MiAcittà");
	default: return TEXT("Uovo di MiAcittà");
	}
}

bool UHuntixEggSubsystem::CollectEgg(const FString& Id)
{
	for (FHuntixEggRecord& Egg : Eggs)
	{
		if (Egg.Id != Id || Egg.bCollected) continue;

		Egg.bCollected = true;
		Egg.TimestampMs = NowMs();
		SendEggCaptured(Egg);
		UE_LOG(LogHuntix, Log, TEXT("Uovo raccolto: %s (%s)"), *Egg.Id, *Egg.Place);
		return true;
	}
	return false;
}

void UHuntixEggSubsystem::SendEggCaptured(const FHuntixEggRecord& Egg)
{
	int32 Power = 1;
	int32 Xp = 10;
	int32 Gems = 1;
	switch (Egg.Rarity)
	{
	case EHuntixRarity::Uncommon: Power = 2; Xp = 20; Gems = 2; break;
	case EHuntixRarity::Rare: Power = 3; Xp = 30; Gems = 5; break;
	case EHuntixRarity::Epic: Power = 5; Xp = 50; Gems = 15; break;
	case EHuntixRarity::Legendary: Power = 10; Xp = 100; Gems = 50; break;
	default: break;
	}

	TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("eggId"), TEXT("unreal_") + Egg.Id);
	Json->SetStringField(TEXT("kind"), TEXT("city"));
	Json->SetStringField(TEXT("rarityId"), RarityId(Egg.Rarity));
	Json->SetStringField(TEXT("fantasyName"), FantasyName(Egg.Rarity));
	Json->SetNumberField(TEXT("power"), Power);
	Json->SetNumberField(TEXT("xpReward"), Xp);
	Json->SetNumberField(TEXT("gems"), Gems);
	Json->SetNumberField(TEXT("tsMt"), static_cast<double>(Egg.TimestampMs));
	Json->SetStringField(TEXT("lat"), LatString(Egg.Lat));
	Json->SetStringField(TEXT("lng"), LngString(Egg.Lng));
	Json->SetStringField(TEXT("place"), Egg.Place);
	FHuntixAndroidBridge::SendToAndroid(TEXT("EggCapturedInCity"), SerializeJson(Json));
}

FString UHuntixEggSubsystem::ExportSnapshot() const
{
	TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("engine"), TEXT("unreal"));
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const FHuntixEggRecord& Egg : Eggs)
	{
		TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("id"), Egg.Id);
		Entry->SetBoolField(TEXT("collected"), Egg.bCollected);
		Values.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Json->SetArrayField(TEXT("eggs"), Values);
	return SerializeJson(Json);
}

void UHuntixEggSubsystem::HandleAndroidEvent(const FString& Event, const FString& Json)
{
	TSharedPtr<FJsonObject> Object = ParseJson(Json);
	if (Object.IsValid() && (Event == TEXT("setMode") || Event == TEXT("SetMode")))
	{
		FString Mode;
		if (Object->TryGetStringField(TEXT("mode"), Mode) ||
			Object->TryGetStringField(TEXT("unity_mode"), Mode))
		{
			ActiveMode = Mode;
			UE_LOG(LogHuntix, Log, TEXT("[bridge] modalita' Android: %s"), *ActiveMode);
		}
		return;
	}

	if (Object.IsValid() && Event == TEXT("GeoOrigin"))
	{
		double Lat = 0.0;
		double Lng = 0.0;
		if (Object->TryGetNumberField(TEXT("lat"), Lat) &&
			Object->TryGetNumberField(TEXT("lng"), Lng))
		{
			SetGeoOrigin(Lat, Lng);
			return;
		}
	}

	if (Object.IsValid() &&
		(Event == TEXT("CityStateSnapshot") || Event == TEXT("PlayerProfileSnapshot")))
	{
		const TArray<TSharedPtr<FJsonValue>>* Ids = nullptr;
		if (Object->TryGetArrayField(TEXT("collected"), Ids) && Ids != nullptr)
		{
			for (const TSharedPtr<FJsonValue>& Value : *Ids)
			{
				const FString Id = Value.IsValid() ? Value->AsString() : FString();
				for (FHuntixEggRecord& Egg : Eggs)
				{
					if (Egg.Id == Id) Egg.bCollected = true;
				}
			}
		}
		return;
	}

	UE_LOG(LogHuntix, Verbose, TEXT("[bridge] evento Android non gestito: %s"), *Event);
}
