#include "HuntixEggSubsystem.h"

#include "Huntix.h"
#include "HuntixAndroidBridge.h"
#include "HuntixEggActor.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Scalability.h"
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

	UWorld* FindGameWorld()
	{
		if (GEngine == nullptr) return nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if ((Context.WorldType == EWorldType::Game ||
				Context.WorldType == EWorldType::PIE) && Context.World() != nullptr)
			{
				return Context.World();
			}
		}
		return nullptr;
	}

	bool EggReadNumberOrString(const TSharedPtr<FJsonObject>& Object,
		const TCHAR* Field, double& Out)
	{
		if (Object->TryGetNumberField(Field, Out)) return true;
		FString Text;
		if (!Object->TryGetStringField(Field, Text)) return false;
		Out = FCString::Atod(*Text);
		return true;
	}

	int32 QualityToLevel(const FString& Quality)
	{
		if (Quality == TEXT("low")) return 0;
		if (Quality == TEXT("high")) return 2;
		if (Quality == TEXT("ultra") || Quality == TEXT("epic")) return 3;
		return 1; // "medium" e qualunque valore sconosciuto
	}

	/** Forza un CVar con priorita' piu' alta del DeviceProfile. */
	void ForceCVar(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			CVar->Set(Value, ECVF_SetByCode);
		}
	}

	/** Applica il profilo grafico scelto in MiCitta' alle impostazioni UE. */
	void ApplyQuality(const FString& Quality)
	{
		const int32 Level = QualityToLevel(Quality);
		Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
		Levels.SetFromSingleQualityLevel(Level);
		Scalability::SetQualityLevels(Levels);

		// Scalability::SetQualityLevels usa ECVF_SetByScalability, che ha
		// priorita' INFERIORE al DeviceProfile: sul Mali il profilo Android_High
		// riportava tutto a 2. Riapplichiamo i gruppi con ECVF_SetByCode.
		ForceCVar(TEXT("sg.ViewDistanceQuality"), Level);
		ForceCVar(TEXT("sg.AntiAliasingQuality"), Level);
		ForceCVar(TEXT("sg.ShadowQuality"), Level);
		ForceCVar(TEXT("sg.GlobalIlluminationQuality"), Level);
		ForceCVar(TEXT("sg.ReflectionQuality"), Level);
		ForceCVar(TEXT("sg.PostProcessQuality"), Level);
		ForceCVar(TEXT("sg.TextureQuality"), Level);
		ForceCVar(TEXT("sg.EffectsQuality"), Level);
		ForceCVar(TEXT("sg.FoliageQuality"), Level);
		ForceCVar(TEXT("sg.ShadingQuality"), Level);

		// Mobile: niente shadow map costose ne' AA pesante ai livelli bassi.
		ForceCVar(TEXT("r.Mobile.AntiAliasing"), Level >= 2 ? 2 : 1);
		ForceCVar(TEXT("r.Shadow.MaxResolution"), Level >= 2 ? 1024 : 512);
		ForceCVar(TEXT("r.MobileContentScaleFactor"), 1);

		// Budget texture streaming proporzionato al profilo Android.
		// 800 MB fissi erano eccessivi per device con RAM condivisa: il pool
		// e' un budget, non memoria sempre allocata, ma puo' indurre pressione
		// e texture residency aggressiva sui dispositivi meno capienti.
		const int32 TexturePoolMB = Level >= 3 ? 640 : (Level >= 2 ? 512 : (Level == 1 ? 384 : 256));
		ForceCVar(TEXT("r.Streaming.PoolSize"), TexturePoolMB);

		// PSO cache utente: persiste i PSO compilati tra un avvio e l'altro.
		ForceCVar(TEXT("r.ShaderPipelineCache.SaveUserCache"), 1);

		UE_LOG(LogHuntix, Log,
			TEXT("[bridge] qualita' grafica Android applicata: %s (livello %d)"),
			*Quality, Level);
	}
}

void UHuntixEggSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FHuntixAndroidBridge::Diag(TEXT("[Subsystem] HuntixEggSubsystem::Initialize"));
	// Default prudente quando Android non invia cityQuality (il profilo
	// DeviceProfile altrimenti resta su Android_High). L'app puo' sempre
	// sovrascrivere inviando cityQuality in setMode.
	ApplyQuality(TEXT("low"));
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
	// Snapshot Android arrivato prima della registrazione dell'uovo: l'uovo
	// entra gia' raccolto e non viene annunciato come "nascosto".
	Record.bCollected = Record.bCollected || CollectedIds.Contains(Record.Id);
	Eggs.Add(Record);
	if (!Record.bCollected) SendFeatureEggHidden(Record);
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

bool UHuntixEggSubsystem::IsEggCollected(const FString& Id) const
{
	if (CollectedIds.Contains(Id)) return true;
	for (const FHuntixEggRecord& Egg : Eggs)
	{
		if (Egg.Id == Id) return Egg.bCollected;
	}
	return false;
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

		// Punto di spawn deciso dal selettore citta' (BridgeActivity lo mette
		// in setMode): vale come origine se GeoOrigin non e' ancora arrivato.
		double Lat = 0.0;
		double Lng = 0.0;
		if (EggReadNumberOrString(Object, TEXT("spawnLat"), Lat) &&
			EggReadNumberOrString(Object, TEXT("spawnLng"), Lng) &&
			FMath::Abs(Lat) > 0.001 && FMath::Abs(Lng) > 0.001)
		{
			SetGeoOrigin(Lat, Lng);
		}

		FString Quality;
		if (Object->TryGetStringField(TEXT("cityQuality"), Quality) && !Quality.IsEmpty())
		{
			ApplyQuality(Quality);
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
			int32 Restored = 0;
			for (const TSharedPtr<FJsonValue>& Value : *Ids)
			{
				FString Id = Value.IsValid() ? Value->AsString() : FString();
				// Android conserva l'id con il prefisso del motore ("unreal_"):
				// accettiamo entrambe le forme per non perdere i ripristini.
				if (Id.StartsWith(TEXT("unreal_"))) Id.RightChopInline(7);
				if (Id.IsEmpty()) continue;
				CollectedIds.Add(Id);
				for (FHuntixEggRecord& Egg : Eggs)
				{
					if (Egg.Id == Id && !Egg.bCollected)
					{
						Egg.bCollected = true;
						Restored++;
					}
				}
			}
			UE_LOG(LogHuntix, Log,
				TEXT("[bridge] snapshot Android: %d uova gia' raccolte."), Restored);
		}

		// Se le uova erano gia' in scena (area caricata prima dello snapshot),
		// vanno rimosse: altrimenti resterebbero raccoglibili una seconda volta.
		if (UWorld* World = FindGameWorld())
		{
			for (TActorIterator<AHuntixEggActor> It(World); It; ++It)
			{
				AHuntixEggActor* Actor = *It;
				if (Actor != nullptr && IsEggCollected(Actor->GetEggId()))
				{
					Actor->Destroy();
				}
			}
		}
		return;
	}

	UE_LOG(LogHuntix, Verbose, TEXT("[bridge] evento Android non gestito: %s"), *Event);
}
