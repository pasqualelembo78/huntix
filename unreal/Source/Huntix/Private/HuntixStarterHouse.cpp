#include "HuntixStarterHouse.h"

#include "Huntix.h"
#include "HuntixCharacter.h"
#include "HuntixInteractableActor.h"
#include "HuntixAndroidBridge.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// ═════════════════════════════════════════════════════════════════════════
	// VILLA DI PARTENZA (kit Cozy Home, moduli 2 m, muri 2.7 m scalati).
	// Pianta 26 x 16 m = 416 m2 per piano, 3 piani = ~1.250 m2 lordi.
	// Piano terra: atrio monumentale con scalone + salone, pranzo, cucina,
	// biblioteca, bagno ospiti. Primo piano: 3 camere + 3 bagni + cabina armadi.
	// Secondo piano: sala da ballo, salotto, 2 camere + 2 bagni.
	// Altezza stanza 3.3 m, spessore solaio 30 cm, passo di piano 3.6 m.
	// ═════════════════════════════════════════════════════════════════════════
	constexpr float VL_X = 1300.f;       // semi-larghezza X (26 m)
	constexpr float VL_Y = 800.f;        // semi-profondita' Y (16 m)
	constexpr float VL_H = 330.f;        // altezza libera stanza (muro 2.7 -> 3.3 m)
	constexpr float VL_STORY = 360.f;    // passo di piano (330 + 30 solaio)
	constexpr float VL_T = 20.f;         // spessore muro
	constexpr float VL_Module = 200.f;   // modulo 2 m
	constexpr float VL_WallScaleZ = VL_H / 270.f; // 2.7 m -> 3.3 m
	constexpr float VL_DoorX = 0.f;      // porta d'ingresso (parete sud)
	constexpr float VL_DoorW = 300.f;    // varco d'ingresso 3 m
	constexpr float VL_Head = 260.f;     // altezza libera dei varchi principali
	// Doppia rampa affiancata nella stessa tromba: 20 gradini da 18 cm
	// (3.60 m di dislivello) e 30 cm di pedata. Le due rampe corrono nello
	// stesso senso ma a piani diversi, quindi non si sovrappongono mai.
	constexpr int32 VL_StairSteps = 20;
	constexpr float VL_StairRise = 18.f;   // 20 x 18 = 360 = passo di piano
	constexpr float VL_StairRun = 30.f;    // 20 x 30 = 600 = lunghezza tromba
	constexpr float VL_StairY0 = -200.f;
	constexpr float VL_StairY1 = 400.f;
	constexpr float VL_StairW0 = -390.f;   // rampa 0->1 (lato ovest)
	constexpr float VL_StairW1 = -205.f;
	constexpr float VL_StairE0 = -195.f;   // rampa 1->2 (lato est)
	constexpr float VL_StairE1 = -10.f;
	// Foro nel solaio, allineato alla griglia dei pavimenti (2 m): 4 x 6 m.
	constexpr float VL_WellX0 = -400.f;
	constexpr float VL_WellX1 = 0.f;
	constexpr float VL_WellY0 = -200.f;
	constexpr float VL_WellY1 = 400.f;

	// Tinte (linear). Volutamente piu' scure del bianco 0.8 di default: in LDR
	// mobile senza auto-esposizione e' l'albedo, prima delle luci, a bruciare.
	const FLinearColor TintWall     (0.48f, 0.43f, 0.35f, 1.f); // avorio caldo
	const FLinearColor TintWallWarm (0.42f, 0.35f, 0.27f, 1.f); // beige piu' scuro
	const FLinearColor TintCeiling  (0.52f, 0.49f, 0.43f, 1.f); // crema
	const FLinearColor TintFloorWood(0.115f, 0.062f, 0.030f, 1.f); // rovere scuro
	const FLinearColor TintFloorTile(0.30f, 0.29f, 0.27f, 1.f); // pietra chiara
	const FLinearColor TintStone    (0.34f, 0.32f, 0.29f, 1.f);
	const FLinearColor TintWood     (0.095f, 0.050f, 0.026f, 1.f); // noce
	const FLinearColor TintFabric   (0.44f, 0.37f, 0.28f, 1.f); // velluto crema
	const FLinearColor TintRug      (0.23f, 0.095f, 0.065f, 1.f); // bordeaux
	const FLinearColor TintMetal    (0.42f, 0.43f, 0.44f, 1.f);
	const FLinearColor TintWhite    (0.56f, 0.55f, 0.51f, 1.f);
	const FLinearColor TintDark     (0.025f, 0.025f, 0.028f, 1.f);
	const FLinearColor TintPlant    (0.055f, 0.15f, 0.05f, 1.f);
	const FLinearColor TintLamp     (0.72f, 0.58f, 0.34f, 1.f);
	const FLinearColor TintGold     (0.40f, 0.30f, 0.13f, 1.f);
	const FLinearColor TintGlass    (0.24f, 0.29f, 0.34f, 1.f); // vetro freddo
	const FLinearColor TintScreen   (0.02f, 0.03f, 0.05f, 1.f); // schermo spento

	/** Categoria interattiva dedotta dal nome della mesh del kit. */
	EHuntixInteractableKind KindForFurniture(const FString& MeshName)
	{
		auto Has = [&MeshName](const TCHAR* Needle)
		{
			return MeshName.Contains(Needle, ESearchCase::IgnoreCase);
		};
		if (Has(TEXT("Wall_Art"))) return EHuntixInteractableKind::Painting;
		if (Has(TEXT("Mirror"))) return EHuntixInteractableKind::Mirror;
		if (Has(TEXT("Plant")) || Has(TEXT("Herb")) || Has(TEXT("Terrarium"))
			|| Has(TEXT("Cat_Tree")) || Has(TEXT("Aquarium")))
		{
			return EHuntixInteractableKind::Plant;
		}
		if (Has(TEXT("Piano")) || Has(TEXT("Guitar"))) return EHuntixInteractableKind::Instrument;
		if (Has(TEXT("Fridge"))) return EHuntixInteractableKind::Fridge;
		if (Has(TEXT("Oven")) || Has(TEXT("Microwave")) || Has(TEXT("Hob"))
			|| Has(TEXT("Kettle")) || Has(TEXT("Coffee")) || Has(TEXT("Toaster"))
			|| Has(TEXT("Dish_Rack")))
		{
			return EHuntixInteractableKind::Appliance;
		}
		if (Has(TEXT("Sink")) || Has(TEXT("Basin"))) return EHuntixInteractableKind::Sink;
		if (Has(TEXT("Shower"))) return EHuntixInteractableKind::Shower;
		if (Has(TEXT("Toilet"))) return EHuntixInteractableKind::Toilet;
		if (Has(TEXT("Bath")) && !Has(TEXT("Plant"))) return EHuntixInteractableKind::Shower;
		if (Has(TEXT("Wardrobe"))) return EHuntixInteractableKind::Wardrobe;
		if (Has(TEXT("Drawer")) || Has(TEXT("Dresser")) || Has(TEXT("Bedside"))
			|| Has(TEXT("Cabinet")) || Has(TEXT("Side_Table")) || Has(TEXT("TV_Unit"))
			|| Has(TEXT("Plant_Shelf")) || Has(TEXT("Bookcase")) || Has(TEXT("Console")))
		{
			return EHuntixInteractableKind::Drawer;
		}
		if (Has(TEXT("Bed")) && !Has(TEXT("Bedside"))) return EHuntixInteractableKind::Bed;
		if (Has(TEXT("Sofa")) || Has(TEXT("Armchair")) || Has(TEXT("Chair"))
			|| Has(TEXT("Stool")) || Has(TEXT("Pouffe")) || Has(TEXT("Bean_Bag"))
			|| Has(TEXT("Bench")) || Has(TEXT("Ottoman")))
		{
			return EHuntixInteractableKind::Seat;
		}
		if (Has(TEXT("Lamp")) || Has(TEXT("String_Lights")) || Has(TEXT("Candle"))
			|| Has(TEXT("Fairy")))
		{
			return EHuntixInteractableKind::Light;
		}
		if (MeshName == TEXT("TV") || Has(TEXT("Computer")) || Has(TEXT("Monitor"))
			|| Has(TEXT("Projector")))
		{
			return EHuntixInteractableKind::Computer;
		}
		if (Has(TEXT("Door"))) return EHuntixInteractableKind::Door;
		if (Has(TEXT("Window"))) return EHuntixInteractableKind::Window;
		return EHuntixInteractableKind::Decor;
	}

	/** Nome italiano mostrato nel menu per gli arredi piu' comuni. */
	FString DisplayNameForFurniture(const FString& MeshName)
	{
		static const TMap<FString, FString> Names = {
			{ TEXT("Console_Shelf"), TEXT("Consolle") },
			{ TEXT("Living_Mirror"), TEXT("Specchio") },
			{ TEXT("Dressing_Mirror"), TEXT("Specchio da camera") },
			{ TEXT("Plant_Large"), TEXT("Pianta grande") },
			{ TEXT("Plant_Small"), TEXT("Pianta piccola") },
			{ TEXT("Bath_Plant"), TEXT("Pianta del bagno") },
			{ TEXT("Herb_Pots"), TEXT("Vasetti di erbe") },
			{ TEXT("Terrarium"), TEXT("Terrario") },
			{ TEXT("Aquarium"), TEXT("Acquario") },
			{ TEXT("Cat_Tree"), TEXT("Tiragraffi") },
			{ TEXT("Floor_Carpet_2m"), TEXT("Tappeto") },
			{ TEXT("Bedroom_Rug"), TEXT("Tappeto camera") },
			{ TEXT("Living_Rug"), TEXT("Tappeto salotto") },
			{ TEXT("Bath_Mat"), TEXT("Tappetino bagno") },
			{ TEXT("TV_Unit"), TEXT("Mobile TV") },
			{ TEXT("TV"), TEXT("Televisore") },
			{ TEXT("Sofa_Three_Seat"), TEXT("Divano a tre posti") },
			{ TEXT("Sofa_Two_Seat"), TEXT("Divano a due posti") },
			{ TEXT("Armchair"), TEXT("Poltrona") },
			{ TEXT("Pouffe"), TEXT("Pouf") },
			{ TEXT("Bean_Bag"), TEXT("Sacco") },
			{ TEXT("Reading_Nook_Chair"), TEXT("Poltrona da lettura") },
			{ TEXT("Coffee_Table"), TEXT("Tavolino") },
			{ TEXT("Dining_Table"), TEXT("Tavolo da pranzo") },
			{ TEXT("Dining_Chair"), TEXT("Sedia da pranzo") },
			{ TEXT("Desk_Chair"), TEXT("Sedia da scrivania") },
			{ TEXT("Bedroom_Desk"), TEXT("Scrivania") },
			{ TEXT("Bookcase"), TEXT("Libreria") },
			{ TEXT("Side_Table"), TEXT("Tavolino laterale") },
			{ TEXT("Floor_Lamp"), TEXT("Lampada da terra") },
			{ TEXT("Table_Lamp"), TEXT("Lampada da tavolo") },
			{ TEXT("String_Lights"), TEXT("Luci a festa") },
			{ TEXT("Candle_Set"), TEXT("Candele") },
			{ TEXT("Fridge"), TEXT("Frigorifero") },
			{ TEXT("Sink_Unit"), TEXT("Lavandino") },
			{ TEXT("Oven"), TEXT("Forno") },
			{ TEXT("Hob"), TEXT("Piano cottura") },
			{ TEXT("Base_Cabinet"), TEXT("Mobile base") },
			{ TEXT("Kitchen_Island"), TEXT("Isola della cucina") },
			{ TEXT("Bar_Stool"), TEXT("Sgabello") },
			{ TEXT("Kettle"), TEXT("Bollitore") },
			{ TEXT("Fruit_Bowl"), TEXT("Frutta") },
			{ TEXT("Dish_Rack"), TEXT("Scolapiatti") },
			{ TEXT("Coffee_Machine"), TEXT("Macchina del caffe") },
			{ TEXT("Microwave"), TEXT("Microonde") },
			{ TEXT("Bath"), TEXT("Vasca da bagno") },
			{ TEXT("Toilet"), TEXT("WC") },
			{ TEXT("Basin_Unit"), TEXT("Lavabo") },
			{ TEXT("Shower_Cubicle"), TEXT("Doccia") },
			{ TEXT("Towel_Rail"), TEXT("Portasciugamani") },
			{ TEXT("Double_Bed"), TEXT("Letto matrimoniale") },
			{ TEXT("Single_Bed"), TEXT("Letto singolo") },
			{ TEXT("Bunk_Bed"), TEXT("Letto a castello") },
			{ TEXT("Bedside_Table"), TEXT("Comodino") },
			{ TEXT("Dresser"), TEXT("Cassettiera") },
			{ TEXT("Wardrobe"), TEXT("Armadio") },
			{ TEXT("Drawer_Base"), TEXT("Cassettiera") },
			{ TEXT("Keyboard_Piano"), TEXT("Pianoforte") },
			{ TEXT("Guitar_Stand"), TEXT("Chitarra") },
			{ TEXT("Computer_Monitor"), TEXT("Computer") },
			{ TEXT("Gaming_Desk"), TEXT("Scrivania gaming") },
			{ TEXT("Record_Player"), TEXT("Giradischi") },
			{ TEXT("Sewing_Machine"), TEXT("Macchina da cucire") },
			{ TEXT("Telescope"), TEXT("Telescopio") },
			{ TEXT("Projector"), TEXT("Proiettore") },
			{ TEXT("Easel"), TEXT("Cavalletto") },
			{ TEXT("Wall_Art_Frames"), TEXT("Quadro") },
			{ TEXT("Curtains"), TEXT("Tende") },
			{ TEXT("Bedroom_Curtain"), TEXT("Tenda") },
			{ TEXT("Radiator"), TEXT("Termosifone") },
			{ TEXT("Laundry_Basket"), TEXT("Cesto per il bucato") },
			{ TEXT("Kitchen_Bin"), TEXT("Pattumiera") },
			{ TEXT("Puzzle_Table"), TEXT("Tavolo puzzle") },
			{ TEXT("Craft_Table"), TEXT("Tavolo da lavoro") },
			{ TEXT("Small_Workbench"), TEXT("Banco da lavoro") },
		};
		if (const FString* Found = Names.Find(MeshName))
		{
			return *Found;
		}
		FString Out = MeshName;
		Out.ReplaceInline(TEXT("_"), TEXT(" "));
		return Out;
	}

	/** Nome del colore/tinta per una chiave. */
	FLinearColor ColorForTintKey(const FName& Key)
	{
		if (Key == TEXT("fabric")) return TintFabric;
		if (Key == TEXT("rug")) return TintRug;
		if (Key == TEXT("white")) return TintWhite;
		if (Key == TEXT("metal")) return TintMetal;
		if (Key == TEXT("dark")) return TintDark;
		if (Key == TEXT("screen")) return TintScreen;
		if (Key == TEXT("plant")) return TintPlant;
		if (Key == TEXT("lamp")) return TintLamp;
		if (Key == TEXT("gold")) return TintGold;
		if (Key == TEXT("stone")) return TintStone;
		if (Key == TEXT("ceiling")) return TintCeiling;
		if (Key == TEXT("wall")) return TintWall;
		if (Key == TEXT("wall_warm")) return TintWallWarm;
		if (Key == TEXT("floor_wood")) return TintFloorWood;
		if (Key == TEXT("glass")) return TintGlass;
		return TintWood;
	}

	// ── Case del vicinato (6 x 6 m) ──────────────────────────────────────────
	constexpr float NB_W = 600.f;
	constexpr float NB_D = 600.f;
	constexpr float NB_H = 300.f;
	constexpr float NB_Module = 200.f;

	/** Tinta automatica degli arredi in base al nome della mesh. */
	FName FurnitureTintForName(const FString& MeshName)
	{
		auto Has = [&MeshName](const TCHAR* Needle)
		{
			return MeshName.Contains(Needle, ESearchCase::IgnoreCase);
		};
		if (Has(TEXT("Plant")) || Has(TEXT("Herb")) || Has(TEXT("Terrarium"))
			|| Has(TEXT("Cat_Tree")) || Has(TEXT("Aquarium")))
		{
			return TEXT("plant");
		}
		if (Has(TEXT("Rug")) || Has(TEXT("Carpet")) || Has(TEXT("Mat"))
			|| Has(TEXT("Throw")))
		{
			return TEXT("rug");
		}
		if (Has(TEXT("Sofa")) || Has(TEXT("Armchair")) || Has(TEXT("Bunk"))
			|| Has(TEXT("Double_Bed")) || Has(TEXT("Single_Bed"))
			|| Has(TEXT("Pouffe")) || Has(TEXT("Bean_Bag"))
			|| Has(TEXT("Cushion")) || Has(TEXT("Curtain")))
		{
			return TEXT("fabric");
		}
		if (MeshName == TEXT("TV") || Has(TEXT("Monitor")) || Has(TEXT("Computer"))
			|| Has(TEXT("Projector")) || Has(TEXT("Record")))
		{
			return TEXT("screen");
		}
		if (Has(TEXT("Lamp")) || Has(TEXT("Light")) || Has(TEXT("Candle"))
			|| Has(TEXT("Fairy")) || Has(TEXT("String")))
		{
			return TEXT("lamp");
		}
		if (Has(TEXT("Mirror")) || Has(TEXT("Art")) || Has(TEXT("Frame")))
		{
			return TEXT("gold");
		}
		if (Has(TEXT("Fridge")) || Has(TEXT("Oven")) || Has(TEXT("Hob"))
			|| Has(TEXT("Sink")) || Has(TEXT("Basin")) || Has(TEXT("Toilet"))
			|| Has(TEXT("Bath")) || Has(TEXT("Shower")) || Has(TEXT("Microwave"))
			|| Has(TEXT("Kettle")) || Has(TEXT("Dish")) || Has(TEXT("Coffee_Machine")))
		{
			return TEXT("white");
		}
		// Tutto il resto (tavoli, sedie, armadi, librerie, divani-letto...): legno.
		return TEXT("wood");
	}

	const TCHAR* KitName(EHuntixHouseKit Kit)
	{
		switch (Kit)
		{
		case EHuntixHouseKit::CozyHome:   return TEXT("CozyHome");
		case EHuntixHouseKit::Quaternius: return TEXT("Quaternius");
		case EHuntixHouseKit::Kenney:     return TEXT("Kenney");
		case EHuntixHouseKit::Loafbrr:    return TEXT("Loafbrr");
		default:                          return TEXT("?");
		}
	}

	FString KitFolder(EHuntixHouseKit Kit)
	{
		switch (Kit)
		{
		case EHuntixHouseKit::CozyHome:   return TEXT("/Game/CozyHome/Meshes");
		case EHuntixHouseKit::Quaternius: return TEXT("/Game/HouseInteriors/Meshes");
		case EHuntixHouseKit::Kenney:     return TEXT("/Game/KenneyFurniture/Meshes");
		case EHuntixHouseKit::Loafbrr:    return TEXT("/Game/Loafbrr/Meshes");
		default:                          return FString();
		}
	}
}

AHuntixStarterHouse::AHuntixStarterHouse()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SaveTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("SaveTrigger"));
	SaveTrigger->SetupAttachment(Root);
	SaveTrigger->SetBoxExtent(FVector(180.f, 180.f, 160.f));
	SaveTrigger->SetRelativeLocation(FVector(VL_DoorX, -VL_Y + 120.f, 160.f));
	SaveTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SaveTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	SaveTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SaveTrigger->SetGenerateOverlapEvents(true);
}

void AHuntixStarterHouse::SetHouseKit(EHuntixHouseKit InKit, const FString& InLabel)
{
	HouseKit = InKit;
	HouseLabel = InLabel;
}

void AHuntixStarterHouse::BeginPlay()
{
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] BeginPlay attore=%s kit=%s label=%s loc=(%.0f,%.0f,%.0f) hidden=%d"),
		*GetName(), KitName(HouseKit), *HouseLabel,
		GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
		IsHidden() ? 1 : 0));
	Super::BeginPlay();
	FHuntixAndroidBridge::Diag(TEXT("[StarterHouse] BeginPlay dopo Super: avvio Build()"));
	Build();
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] BeginPlay dopo Build: built=%d mesh=%d box=%d hidden=%d"),
		IsBuilt() ? 1 : 0, MeshComps.Num(), BoxComps.Num(), IsHidden() ? 1 : 0));

	if (bStarterHome)
	{
		SaveTrigger->OnComponentBeginOverlap.AddDynamic(this, &AHuntixStarterHouse::OnSaveTriggerOverlap);
	}
	else
	{
		SaveTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// Marker visibile da lontano (usabilita'/giocabilita').
		const float LabelZ = (HouseKit == EHuntixHouseKit::CozyHome)
			? (FMath::Clamp(Variant.Floors, 1, 3) * 350.f + 220.f)
			: 520.f;
		AddLabel(HouseLabel.IsEmpty() ? TEXT("CASA VISITABILE") : HouseLabel,
			FVector(0.f, 0.f, LabelZ), 180.f, 90.f);
	}
}

void AHuntixStarterHouse::OnSaveTriggerOverlap(UPrimitiveComponent*, AActor* OtherActor,
	UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (Pawn && Pawn->IsPlayerControlled())
	{
		FHuntixAndroidBridge::SendToAndroid(TEXT("StarterHouseSave"), TEXT("{\"source\":\"starter_house\"}"));
		UE_LOG(LogHuntix, Log, TEXT("[StarterHouse] Player in save zone -> StarterHouseSave inviato"));
	}
}

FVector AHuntixStarterHouse::GetPlayerSpawnPoint() const
{
	// Nell'atrio, appena dentro l'ingresso sud, rivolto verso l'interno (+Y).
	// Z e' il CENTRO della capsula: half-height 88 cm (piedi a contatto col pavimento).
	return GetActorLocation() + GetActorQuat().RotateVector(
		FVector(VL_DoorX, -VL_Y + 160.f, 88.f));
}

FVector AHuntixStarterHouse::GetSavePoint() const
{
	return GetActorLocation() + GetActorQuat().RotateVector(
		FVector(VL_DoorX, -VL_Y + 120.f, 40.f));
}

UStaticMesh* AHuntixStarterHouse::LoadMesh(const FString& Path) const
{
	return LoadObject<UStaticMesh>(nullptr, *Path);
}

UStaticMesh* AHuntixStarterHouse::LoadKitMesh(EHuntixHouseKit Kit, const FName& Name) const
{
	const FString Folder = KitFolder(Kit);
	if (Folder.IsEmpty()) return nullptr;
	const FString N = Name.ToString();
	const FString Path = FString::Printf(TEXT("%s/%s.%s"), *Folder, *N, *N);
	return LoadMesh(Path);
}

UMaterialInterface* AHuntixStarterHouse::LoadTintBase() const
{
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
	if (Mat == nullptr)
	{
		Mat = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	return Mat;
}

namespace
{
	/** Materiale superfici (texture procedurale) per chiave di tinta. */
	const TCHAR* SurfaceMaterialPath(const FName& Key)
	{
		if (Key == TEXT("floor_wood")) return TEXT("/Game/Huntix/Materials/MI_HuntixWoodFloor.MI_HuntixWoodFloor");
		if (Key == TEXT("wood"))       return TEXT("/Game/Huntix/Materials/MI_HuntixWood.MI_HuntixWood");
		if (Key == TEXT("fabric"))     return TEXT("/Game/Huntix/Materials/MI_HuntixFabric.MI_HuntixFabric");
		if (Key == TEXT("rug"))        return TEXT("/Game/Huntix/Materials/MI_HuntixRug.MI_HuntixRug");
		if (Key == TEXT("white"))      return TEXT("/Game/Huntix/Materials/MI_HuntixWhite.MI_HuntixWhite");
		if (Key == TEXT("metal"))      return TEXT("/Game/Huntix/Materials/MI_HuntixMetal.MI_HuntixMetal");
		if (Key == TEXT("dark"))       return TEXT("/Game/Huntix/Materials/MI_HuntixDark.MI_HuntixDark");
		if (Key == TEXT("screen"))     return TEXT("/Game/Huntix/Materials/MI_HuntixScreen.MI_HuntixScreen");
		if (Key == TEXT("plant"))      return TEXT("/Game/Huntix/Materials/MI_HuntixLeaf.MI_HuntixLeaf");
		if (Key == TEXT("lamp"))       return TEXT("/Game/Huntix/Materials/MI_HuntixLamp.MI_HuntixLamp");
		if (Key == TEXT("gold"))       return TEXT("/Game/Huntix/Materials/MI_HuntixGold.MI_HuntixGold");
		if (Key == TEXT("stone"))      return TEXT("/Game/Huntix/Materials/MI_HuntixStone.MI_HuntixStone");
		if (Key == TEXT("ceiling"))    return TEXT("/Game/Huntix/Materials/MI_HuntixCeiling.MI_HuntixCeiling");
		if (Key == TEXT("wall"))       return TEXT("/Game/Huntix/Materials/MI_HuntixWall.MI_HuntixWall");
		if (Key == TEXT("wall_warm"))  return TEXT("/Game/Huntix/Materials/MI_HuntixWallWarm.MI_HuntixWallWarm");
		if (Key == TEXT("glass"))      return TEXT("/Game/Huntix/Materials/M_HuntixGlass.M_HuntixGlass");
		return nullptr;
	}

	/** Materiale per un arredo, con fallback al materiale piatto. */
	UMaterialInterface* SurfaceMaterialForTint(const FName& Key)
	{
		if (const TCHAR* Path = SurfaceMaterialPath(Key))
		{
			if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, Path))
			{
				return Mat;
			}
		}
		return LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/Huntix/Materials/M_HuntixFlat.M_HuntixFlat"));
	}
}

UMaterialInstanceDynamic* AHuntixStarterHouse::GetTint(const FName& Key, const FLinearColor& Color)
{
	if (const TObjectPtr<UMaterialInstanceDynamic>* Found = TintCache.Find(Key))
	{
		return Found->Get();
	}
	UMaterialInterface* Base = SurfaceMaterialForTint(Key);
	if (Base == nullptr) Base = LoadTintBase();
	if (Base == nullptr) return nullptr;
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
	if (MID == nullptr) return nullptr;
	MID->SetVectorParameterValue(TEXT("Color"), Color);
	TintCache.Add(Key, MID);
	return MID;
}

UHierarchicalInstancedStaticMeshComponent* AHuntixStarterHouse::AddInstanceBatch(
	UStaticMesh* Mesh, const TArray<FTransform>& Xforms, const FName& Name, const FName& TintKey)
{
	if (Mesh == nullptr || Xforms.Num() == 0) return nullptr;

	const FName UniqueName = MakeUniqueObjectName(this,
		UHierarchicalInstancedStaticMeshComponent::StaticClass(),
		Name.IsNone() ? FName(TEXT("HouseBatch")) : Name);
	UHierarchicalInstancedStaticMeshComponent* Comp =
		NewObject<UHierarchicalInstancedStaticMeshComponent>(this, UniqueName);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	// Niente collisione fisica (i box esatti gestiscono il player), ma il
	// canale Visibility resta attivo: cosi' anche pavimenti/soffitti/scale sono
	// toccabili e aprono il menu contestuale.
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Comp->SetCollisionProfileName(TEXT("Custom"));
	Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
	Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Comp->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCanEverAffectNavigation(false);
	if (!TintKey.IsNone())
	{
		FLinearColor Color = TintWall;
		if (TintKey == TEXT("wall_warm"))      Color = TintWallWarm;
		else if (TintKey == TEXT("ceiling"))   Color = TintCeiling;
		else if (TintKey == TEXT("floor_wood"))Color = TintFloorWood;
		else if (TintKey == TEXT("floor_tile"))Color = TintFloorTile;
		else if (TintKey == TEXT("stone"))     Color = TintStone;
		else if (TintKey == TEXT("wood"))      Color = TintWood;
		else if (TintKey == TEXT("fabric"))    Color = TintFabric;
		else if (TintKey == TEXT("rug"))       Color = TintRug;
		else if (TintKey == TEXT("metal"))     Color = TintMetal;
		else if (TintKey == TEXT("white"))     Color = TintWhite;
		else if (TintKey == TEXT("dark"))      Color = TintDark;
		else if (TintKey == TEXT("plant"))     Color = TintPlant;
		else if (TintKey == TEXT("lamp"))      Color = TintLamp;
		else if (TintKey == TEXT("gold"))      Color = TintGold;
		else if (TintKey == TEXT("glass"))     Color = TintGlass;
		if (UMaterialInstanceDynamic* MID = GetTint(TintKey, Color))
		{
			Comp->SetMaterial(0, MID);
		}
	}
	Comp->RegisterComponent();
	Comp->AddInstances(Xforms, /*bShouldReturnIndices*/ false,
		/*bWorldSpace*/ false, /*bUpdateNavigation*/ false);
	InstancedComps.Add(Comp);
	return Comp;
}

UStaticMeshComponent* AHuntixStarterHouse::AddMesh(UStaticMesh* Mesh, const FVector& RelLocation,
	const FRotator& RelRotation, const FVector& Scale, bool bCollision, const FName& Name)
{
	if (Mesh == nullptr) return nullptr;
	const FName UniqueName = MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(),
		Name.IsNone() ? FName(TEXT("HouseMesh")) : Name);
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, UniqueName);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetupAttachment(Root);
	Comp->SetStaticMesh(Mesh);
	Comp->SetRelativeLocation(RelLocation);
	Comp->SetRelativeRotation(RelRotation);
	Comp->SetRelativeScale3D(Scale);
	if (bCollision)
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCollisionResponseToAllChannels(ECR_Block);
	}
	else
	{
		// Niente fisica, ma toccabile: cosi' anche pavimenti/pezzi decorativi
		// rispondono al tap (menu contestuale).
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Comp->SetCollisionProfileName(TEXT("Custom"));
		Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
		Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Comp->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	}
	Comp->SetGenerateOverlapEvents(false);
	Comp->RegisterComponent();
	MeshComps.Add(Comp);
	return Comp;
}

UStaticMeshComponent* AHuntixStarterHouse::AddKitMesh(EHuntixHouseKit Kit, const FName& Name,
	const FVector& RelLocation, float Yaw, bool bCollision, const FVector& Scale)
{
	UStaticMesh* Mesh = LoadKitMesh(Kit, Name);
	if (Mesh == nullptr)
	{
		++MissingMeshes;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] modulo MANCANTE: %s/%s"), KitName(Kit), *Name.ToString()));
		return nullptr;
	}
	// I moduli visibili (porte, finestre, muri, cornici) diventano interattivi:
	// il tap apre il menu. La collisione fisica resta sui box dedicati (AddBox),
	// quindi qui non blocchiamo il player.
	const FString N = Name.ToString();
	const bool bFloorOrCeil = N.Contains(TEXT("floor"), ESearchCase::IgnoreCase)
		|| N.Contains(TEXT("FloorCeiling"), ESearchCase::IgnoreCase)
		|| N.Contains(TEXT("Roof"), ESearchCase::IgnoreCase);
	if (!bFloorOrCeil)
	{
		const FName Key = FurnitureTintForName(N);
		SpawnFurnitureActor(Kit, Name, RelLocation, Yaw, false,
			EHuntixInteractableKind::Decor, Mesh, Scale,
			FString(), FString(), Key, false);
		return nullptr;
	}
	return AddMesh(Mesh, RelLocation, FRotator(0.f, Yaw, 0.f), Scale, bCollision, Name);
}

void AHuntixStarterHouse::AddBox(const FVector& Center, const FVector& Extent, const FName& Name)
{
	const FName UniqueName = MakeUniqueObjectName(this, UBoxComponent::StaticClass(),
		Name.IsNone() ? FName(TEXT("HouseBox")) : Name);
	UBoxComponent* Box = NewObject<UBoxComponent>(this, UniqueName);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetupAttachment(Root);
	Box->SetBoxExtent(Extent);
	Box->SetRelativeLocation(Center);
	// Collisione fisica piena (blocca il player), ma INVISIBILE ai trace di
	// interazione (ECC_Visibility): altrimenti questi box "fantasma" vengono
	// colpiti prima degli arredi e il tap non raggiunge mai l'oggetto.
	Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->SetCollisionProfileName(TEXT("Custom"));
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Box->SetCollisionObjectType(ECC_WorldStatic);
	Box->SetGenerateOverlapEvents(false);
	Box->RegisterComponent();
	BoxComps.Add(Box);
}

void AHuntixStarterHouse::AddFurniture(EHuntixHouseKit Kit, const FName& Name,
	const FVector& RelLocation, float Yaw, bool bSnapToFloor, bool bCollision,
	const FName& TintKey)
{
	const FName Key = TintKey.IsNone()
		? FurnitureTintForName(Name.ToString()) : TintKey;
	const bool bLight = (KindForFurniture(Name.ToString()) == EHuntixInteractableKind::Light);
	SpawnFurnitureActor(Kit, Name, RelLocation, Yaw, bSnapToFloor,
		EHuntixInteractableKind::Decor, nullptr, FVector::ZeroVector,
		FString(), FString(), Key, bLight);
}

AHuntixInteractableActor* AHuntixStarterHouse::SpawnFurnitureActor(EHuntixHouseKit Kit,
	const FName& Name, const FVector& RelLocation, float Yaw, bool bSnapToFloor,
	EHuntixInteractableKind ForcedKind, UStaticMesh* ForcedMesh,
	const FVector& ForcedScale, const FString& ForcedId, const FString& ForcedName,
	const FName& ForcedTint, bool bCreateLight)
{
	UWorld* World = GetWorld();
	if (World == nullptr) return nullptr;

	UStaticMesh* Mesh = ForcedMesh != nullptr ? ForcedMesh : LoadKitMesh(Kit, Name);
	if (Mesh == nullptr)
	{
		++MissingMeshes;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] arredo MANCANTE: %s/%s"), KitName(Kit), *Name.ToString()));
		return nullptr;
	}

	FVector Loc = RelLocation;
	if (bSnapToFloor && ForcedMesh == nullptr)
	{
		// Appoggia sul pavimento usando il bound (pivot a terra per i kit importati).
		const FBoxSphereBounds B = Mesh->GetBounds();
		const float MinZ = B.Origin.Z - B.BoxExtent.Z;
		Loc.Z += -MinZ;
	}
	const FVector WorldLoc = GetActorTransform().TransformPosition(Loc);
	const FRotator WorldRot(0.f, GetActorRotation().Yaw + Yaw, 0.f);
	const FTransform XForm(WorldRot, WorldLoc, FVector(1.f));

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHuntixInteractableActor* Actor = World->SpawnActorDeferred<AHuntixInteractableActor>(
		AHuntixInteractableActor::StaticClass(), XForm, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Actor == nullptr) return nullptr;

	++FurnitureSerial;
	const FString MeshName = Name.ToString();
	const FString Id = ForcedId.IsEmpty()
		? FString::Printf(TEXT("h_%s_%d"), *MeshName.ToLower(), FurnitureSerial)
		: ForcedId;
	Actor->InteractableId = Id;
	Actor->DisplayName = ForcedName.IsEmpty()
		? DisplayNameForFurniture(MeshName) : ForcedName;
	Actor->Kind = ForcedKind != EHuntixInteractableKind::Decor
		? ForcedKind : KindForFurniture(MeshName);
	Actor->SurfaceMaterial = SurfaceMaterialForTint(ForcedTint.IsNone()
		? FurnitureTintForName(MeshName) : ForcedTint);
	const bool bStructural = Id.StartsWith(TEXT("h_muro_")) || Id.StartsWith(TEXT("h_finestra_"))
		|| Actor->Kind == EHuntixInteractableKind::Window || Actor->Kind == EHuntixInteractableKind::Door;
	Actor->bAdjustable = !bStructural;
	if (Actor->Kind == EHuntixInteractableKind::Window)
	{
		Actor->bBlockPawnWhenClosed = true;
	}
	if (Actor->Kind == EHuntixInteractableKind::Seat)
	{
		// Lo sgabello del bancone e' piu' alto di una sedia normale.
		Actor->SurfaceHeight = MeshName.Contains(TEXT("Stool")) ? 68.f : 40.f;
	}
	else if (Actor->Kind == EHuntixInteractableKind::Bed)
	{
		Actor->SurfaceHeight = 52.f;
	}
	else if (Actor->Kind == EHuntixInteractableKind::Light)
	{
		Actor->Value = 220.f;
	}
	if (Actor->Kind == EHuntixInteractableKind::Light)
	{
		Actor->bOn = true; // le lampade della villa partono accese
	}

	const FLinearColor Color = ColorForTintKey(ForcedTint.IsNone()
		? FurnitureTintForName(MeshName) : ForcedTint);
	const FVector Scale = ForcedScale.IsNearlyZero() ? FVector(1.f) : ForcedScale;
	// FinishSpawning fa partire BeginPlay: lo stato salvato viene applicato
	// PRIMA della configurazione visiva, che quindi non lo sovrascrive.
	Actor->FinishSpawning(XForm);
	Actor->ConfigureVisual(Mesh, Scale, Color, nullptr, FVector::ZeroVector,
		FLinearColor::White, bCreateLight);
	Actor->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	Actor->RefreshLight();
	FurnitureActors.Add(Actor);
	return Actor;
}

void AHuntixStarterHouse::AddRoomLight(const FVector& RelLocation, float Intensity, float Radius)
{
	const FName UniqueName = MakeUniqueObjectName(this, UPointLightComponent::StaticClass(),
		FName(TEXT("RoomLight")));
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this, UniqueName);
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetRelativeLocation(RelLocation);
	// Mobile gira in LDR (r.MobileHDR=False) e senza auto-esposizione: i valori
	// "da editor" (migliaia) saturano il bianco. Qui si resta su 200-300 cd con
	// albedo caldo e scuro: ambiente leggibile ma non bianco. L'interruttore
	// (interattivita' futura) le accende/spegne.
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(FLinearColor(1.f, 0.86f, 0.70f));
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	LightComps.Add(Light);
}

void AHuntixStarterHouse::AddLabel(const FString& Text, const FVector& RelLocation, float Yaw,
	float WorldSize)
{
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	if (!Label) return;
	Label->SetupAttachment(Root);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetWorldSize(WorldSize);
	Label->SetTextRenderColor(FColor(255, 245, 220));
	Label->SetText(FText::FromString(Text));
	Label->SetRelativeLocation(RelLocation);
	Label->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->RegisterComponent();
}

void AHuntixStarterHouse::Build()
{
	if (bBuilt) return;
	bBuilt = true;

	switch (HouseKit)
	{
	case EHuntixHouseKit::CozyHome:   BuildStarterVilla(); break;
	case EHuntixHouseKit::Quaternius: BuildNeighborDowntown(HouseKit, HouseLabel); break;
	case EHuntixHouseKit::Kenney:     BuildNeighborKenney(); break;
	case EHuntixHouseKit::Loafbrr:    BuildNeighborLoafbrr(); break;
	default:                          BuildStarterVilla(); break;
	}

	FVector BoundsOrigin = FVector::ZeroVector;
	FVector BoundsExtent = FVector::ZeroVector;
	GetActorBounds(false, BoundsOrigin, BoundsExtent);
	FHuntixAndroidBridge::Diag(FString::Printf(
		TEXT("[StarterHouse] costruita kit=%s label=%s mesh=%d batch=%d box=%d luci=%d "
			"arrediMancanti=%d boundsOrigin=(%.0f,%.0f,%.0f) boundsExtent=(%.0f,%.0f,%.0f)"),
		KitName(HouseKit), *HouseLabel, MeshComps.Num(), InstancedComps.Num(),
		BoxComps.Num(), LightComps.Num(),
		MissingMeshes,
		BoundsOrigin.X, BoundsOrigin.Y, BoundsOrigin.Z,
		BoundsExtent.X, BoundsExtent.Y, BoundsExtent.Z));
}

// ─────────────────────────────────────────────────────────────────────────────
// Villa di partenza: 26 x 16 m su 3 piani (416 m2 per piano, ~1.250 m2 lordi).
// Piano terra: atrio con scalone, salone, biblioteca, pranzo, cucina, bagno.
// Primo piano: suite padronale (camera, cabina armadi, bagno), 2 camere + 2 bagni.
// Secondo piano: sala da ballo, salotto, 2 camere + 2 bagni.
// Guscio/pavimenti in HISM, collisioni a scatole esatte dove serve: i varchi
// larghi non hanno collider invisibili.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildStarterVilla()
{
	const EHuntixHouseKit Kit = EHuntixHouseKit::CozyHome;
	const float HalfX = VL_X;
	const float HalfY = VL_Y;
	const int32 Floors = bStarterHome ? 3 : FMath::Clamp(Variant.Floors, 1, 3);
	const float Levels[3] = { 0.f, VL_STORY, VL_STORY * 2.f };

	UStaticMesh* FloorWood = LoadKitMesh(Kit, TEXT("Floor_Wood_2m"));
	UStaticMesh* FloorTile = LoadKitMesh(Kit, TEXT("Floor_Tile_2m"));
	UStaticMesh* CeilDeck = LoadKitMesh(Kit, TEXT("Ceiling_Deck_2m"));
	UStaticMesh* Cube = LoadMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// Zone bagnate: piastrella; il resto legno. L'atrio del piano terra resta
	// in pietra chiara per dare l'idea di ingresso monumentale.
	auto IsWet = [](int32 Level, float X, float Y) -> bool
	{
		if (Level == 0)
		{
			if (X > 400.f && Y > 100.f) return true;   // cucina
			if (X < -950.f && Y > 450.f) return true;  // bagno ospiti
			if (X > -400.f && X < 400.f) return true;  // atrio in pietra
			return false;
		}
		if (X > 1000.f && (Y < -450.f || Y > 450.f)) return true; // bagni est
		if (Level == 1 && X < -850.f && Y > 100.f) return true;   // bagno padronale
		return false;
	};

	for (int32 Level = 0; Level < Floors; ++Level)
	{
		const float Z = Levels[Level];
		TArray<FTransform> WoodXf, TileXf, CeilXf;
		for (float X = -HalfX + 100.f; X <= HalfX - 100.f; X += VL_Module)
		{
			for (float Y = -HalfY + 100.f; Y <= HalfY - 100.f; Y += VL_Module)
			{
				// Foro scala allineato alla griglia dei moduli (2 m).
				const bool bWell = Level > 0
					&& X > VL_WellX0 && X < VL_WellX1
					&& Y > VL_WellY0 && Y < VL_WellY1;
				if (bWell) continue;
				const FVector Loc(X, Y, Z - 6.5f);
				if (IsWet(Level, X, Y))
					TileXf.Add(FTransform(FRotator::ZeroRotator, Loc, FVector(1.f)));
				else
					WoodXf.Add(FTransform(FRotator::ZeroRotator, Loc, FVector(1.f)));
			}
		}
		// Soffitto del piano, all'intradosso del solaio soprastante.
		for (float X = -HalfX + 100.f; X <= HalfX - 100.f; X += VL_Module)
		{
			for (float Y = -HalfY + 100.f; Y <= HalfY - 100.f; Y += VL_Module)
			{
				const bool bWell = Level < (Floors - 1)
					&& X > VL_WellX0 && X < VL_WellX1
					&& Y > VL_WellY0 && Y < VL_WellY1;
				if (bWell) continue;
				CeilXf.Add(FTransform(FRotator::ZeroRotator,
					FVector(X, Y, Z + VL_H - 2.f), FVector(1.f)));
			}
		}
		AddInstanceBatch(FloorWood, WoodXf,
			FName(*FString::Printf(TEXT("FloorWood%d"), Level)), TEXT("floor_wood"));
		AddInstanceBatch(FloorTile, TileXf,
			FName(*FString::Printf(TEXT("FloorTile%d"), Level)), TEXT("stone"));
		AddInstanceBatch(CeilDeck, CeilXf,
			FName(*FString::Printf(TEXT("Ceiling%d"), Level)), TEXT("ceiling"));

		// Collisione del solaio (piano terra: platea piena).
		if (Level == 0)
		{
			// Platea + plinto: la quota villa e' il MASSIMO del DEM sul
			// footprint (+20), quindi sul lato sud il terreno puo' stare ~60 cm
			// sotto il pavimento. Un plinto di 1 m evita che la casa sembri
			// sospesa nel vuoto.
			AddBox(FVector(0.f, 0.f, -50.f), FVector(HalfX, HalfY, 50.f),
				TEXT("VillaGroundSlab"));
			TArray<FTransform> FoundationXf;
			FoundationXf.Add(FTransform(FRotator::ZeroRotator,
				FVector(0.f, 0.f, -50.f),
				FVector(HalfX * 2.f / 100.f, HalfY * 2.f / 100.f, 1.f)));
			AddInstanceBatch(Cube, FoundationXf,
				FName(TEXT("VillaFoundationMesh")), TEXT("stone"));

			// Gradini d'ingresso (portico sud, davanti alla porta a X=0).
			// La quota villa e' il massimo del DEM sul footprint, quindi il
			// terreno davanti alla porta puo' stare fino a ~60 cm sotto il
			// pavimento: senza gradini la soglia e' un salto che il pedone non
			// puo' superare camminando (MaxStepUp = 45 cm). Tre alzate da 15 cm
			// portano dal terreno al pavimento con risalite sempre <= 15 cm.
			// Pedata 60 cm, larghezza 4.20 m centrata sulla porta.
			constexpr float StepWidth = 420.f;     // larghezza totale (cm)
			constexpr float StepRun = 60.f;        // pedata (cm)
			constexpr float StepRise = 15.f;       // alzata (cm)
			constexpr float StepY0 = -VL_Y - 180.f; // bordo sud del gradino piu' esterno
			constexpr float StepBottom = -100.f;   // fondo, allineato al plinto
			TArray<FTransform> PorchStepXf;
			for (int32 s = 0; s < 3; ++s)
			{
				// s=0 = gradino piu' esterno (piu' basso), s=2 = soglia.
				const float Top = -StepRise * static_cast<float>(3 - s);
				const float Y0 = StepY0 + StepRun * static_cast<float>(s);
				const float Y1 = Y0 + StepRun;
				const FVector Center(0.f, (Y0 + Y1) * 0.5f,
					(Top + StepBottom) * 0.5f);
				const FVector Extent(StepWidth * 0.5f, (Y1 - Y0) * 0.5f,
					(Top - StepBottom) * 0.5f);
				AddBox(Center, Extent, TEXT("VillaPorchStepCol"));
				PorchStepXf.Add(FTransform(FRotator::ZeroRotator, Center,
					FVector(StepWidth / 100.f, (Y1 - Y0) / 100.f,
						(Top - StepBottom) / 100.f)));
			}
			AddInstanceBatch(Cube, PorchStepXf,
				FName(TEXT("VillaPorchSteps")), TEXT("stone"));
		}
		else
		{
			const float Mid = Z - 15.f;
			AddBox(FVector(0.f, (-HalfY + VL_WellY0) * 0.5f, Mid),
				FVector(HalfX, (VL_WellY0 + HalfY) * 0.5f, 15.f), TEXT("VillaSlabS"));
			AddBox(FVector(0.f, (VL_WellY1 + HalfY) * 0.5f, Mid),
				FVector(HalfX, (HalfY - VL_WellY1) * 0.5f, 15.f), TEXT("VillaSlabN"));
			AddBox(FVector((-HalfX + VL_WellX0) * 0.5f, (VL_WellY0 + VL_WellY1) * 0.5f, Mid),
				FVector((VL_WellX0 + HalfX) * 0.5f, (VL_WellY1 - VL_WellY0) * 0.5f, 15.f),
				TEXT("VillaSlabW"));
			AddBox(FVector((VL_WellX1 + HalfX) * 0.5f, (VL_WellY0 + VL_WellY1) * 0.5f, Mid),
				FVector((HalfX - VL_WellX1) * 0.5f, (VL_WellY1 - VL_WellY0) * 0.5f, 15.f),
				TEXT("VillaSlabE"));
		}
	}
	// Solaio di copertura.
	const float TopZ = Levels[Floors - 1];
	AddBox(FVector(0.f, 0.f, TopZ + VL_H + 15.f),
		FVector(HalfX, HalfY, 15.f), TEXT("VillaRoof"));

	// ── Muri esterni con finestre ───────────────────────────────────────────
	TArray<FVector> SouthGround;
	SouthGround.Add(FVector(0.f, 300.f, 300.f)); // porta d'ingresso
	const float WinX[] = { -1050.f, -650.f, -300.f, 300.f, 650.f, 1050.f };
	for (float X : WinX) SouthGround.Add(FVector(X, 220.f, 230.f));

	TArray<FVector> SouthUpper;
	const float WinXU[] = { -1050.f, -650.f, -300.f, 0.f, 300.f, 650.f, 1050.f };
	for (float X : WinXU) SouthUpper.Add(FVector(X, 220.f, 230.f));

	TArray<FVector> SideWin;
	const float WinY[] = { -500.f, 0.f, 500.f };
	for (float Y : WinY) SideWin.Add(FVector(Y, 220.f, 230.f));

	for (int32 Level = 0; Level < Floors; ++Level)
	{
		const float B = Levels[Level];
		BuildWallLine(true, -HalfY, -HalfX, HalfX, B,
			Level == 0 ? SouthGround : SouthUpper, true, false);
		BuildWallLine(true, HalfY, -HalfX, HalfX, B, SouthUpper, true, false);
		BuildWallLine(false, -HalfX, -HalfY, HalfY, B, SideWin, true, false);
		BuildWallLine(false, HalfX, -HalfY, HalfY, B, SideWin, true, false);
	}

	// ── Muri interni (varchi larghi, mai moduli porta da 80 cm) ─────────────
	// Piano terra.
	BuildWallLine(false, -400.f, -HalfY, HalfY, 0.f,
		{ FVector(-350.f, 400.f, 300.f), FVector(550.f, 300.f, 280.f) }, false, true);
	BuildWallLine(false, 400.f, -HalfY, HalfY, 0.f,
		{ FVector(-350.f, 400.f, 300.f), FVector(550.f, 300.f, 280.f) }, false, true);
	BuildWallLine(true, 100.f, -HalfX, -400.f, 0.f,
		{ FVector(-850.f, 300.f, 280.f) }, false, true);
	BuildWallLine(true, 100.f, 400.f, HalfX, 0.f,
		{ FVector(850.f, 300.f, 280.f) }, false, true);
	// Bagno ospiti nella biblioteca.
	BuildWallLine(false, -950.f, 450.f, HalfY, 0.f,
		{ FVector(625.f, 120.f, 240.f) }, false, true);
	BuildWallLine(true, 450.f, -HalfX, -950.f, 0.f, {}, false, true);

	// Primo piano.
	if (Floors >= 2)
	{
		// La seconda porta e' a Y=550 (non 250): a 250 il lato est
		// del muro darebbe sul foro scala, non su un pianerottolo calpestabile.
		BuildWallLine(false, -400.f, -HalfY, HalfY, VL_STORY,
			{ FVector(-350.f, 300.f, 280.f), FVector(550.f, 300.f, 280.f) }, false, true);
		BuildWallLine(true, 100.f, -HalfX, -400.f, VL_STORY,
			{ FVector(-650.f, 300.f, 280.f) }, false, true);
		BuildWallLine(false, -850.f, 100.f, HalfY, VL_STORY,
			{ FVector(300.f, 120.f, 240.f) }, false, true);
		BuildWallLine(false, 400.f, -HalfY, HalfY, VL_STORY,
			{ FVector(-400.f, 300.f, 280.f), FVector(400.f, 300.f, 280.f) }, false, true);
		BuildWallLine(true, 0.f, 400.f, HalfX, VL_STORY, {}, false, true);
		BuildWallLine(true, -450.f, 1000.f, HalfX, VL_STORY, {}, false, true);
		BuildWallLine(false, 1000.f, -HalfY, -450.f, VL_STORY,
			{ FVector(-625.f, 120.f, 240.f) }, false, true);
		BuildWallLine(true, 450.f, 1000.f, HalfX, VL_STORY, {}, false, true);
		BuildWallLine(false, 1000.f, 450.f, HalfY, VL_STORY,
			{ FVector(625.f, 120.f, 240.f) }, false, true);
	}

	// Secondo piano.
	if (Floors >= 3)
	{
		BuildWallLine(false, -400.f, -HalfY, HalfY, VL_STORY * 2.f,
			{ FVector(-400.f, 400.f, 300.f), FVector(550.f, 300.f, 280.f) }, false, true);
		BuildWallLine(true, 100.f, -HalfX, -400.f, VL_STORY * 2.f,
			{ FVector(-850.f, 300.f, 280.f) }, false, true);
		BuildWallLine(false, 400.f, -HalfY, HalfY, VL_STORY * 2.f,
			{ FVector(-400.f, 300.f, 280.f), FVector(400.f, 300.f, 280.f) }, false, true);
		BuildWallLine(true, 0.f, 400.f, HalfX, VL_STORY * 2.f, {}, false, true);
		BuildWallLine(true, -450.f, 1000.f, HalfX, VL_STORY * 2.f, {}, false, true);
		BuildWallLine(false, 1000.f, -HalfY, -450.f, VL_STORY * 2.f,
			{ FVector(-625.f, 120.f, 240.f) }, false, true);
		BuildWallLine(true, 450.f, 1000.f, HalfX, VL_STORY * 2.f, {}, false, true);
		BuildWallLine(false, 1000.f, 450.f, HalfY, VL_STORY * 2.f,
			{ FVector(625.f, 120.f, 240.f) }, false, true);
	}

	// ── Doppia rampa affiancata (0->1 e 1->2) ───────────────────────────────
	if (Floors >= 2)
	{
		BuildStaircase(0.f, VL_StairW0, VL_StairW1, VL_StairY0, VL_StairY1, false, true);
	}
	if (Floors >= 3)
	{
		BuildStaircase(VL_STORY, VL_StairE0, VL_StairE1, VL_StairY0, VL_StairY1, true, true);
	}

	// Parapetti sui bordi del foro scala ai piani alti: si aprono solo dove
	// arrivano/partono le rampe, cosi' non si puo' cadere nel vuoto.
	TArray<FTransform> ParapetXf;
	auto AddParapet = [&](bool bAlongX, float Fixed, float From, float To, float BaseZ)
	{
		const float Len = To - From;
		if (Len < 1.f) return;
		const float H = 100.f;
		const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 100.f));
		const float Step = Len / static_cast<float>(N);
		for (int32 i = 0; i < N; ++i)
		{
			const float C = From + Step * (i + 0.5f);
			const FVector Center = bAlongX
				? FVector(C, Fixed, BaseZ + H * 0.5f)
				: FVector(Fixed, C, BaseZ + H * 0.5f);
			const FVector Size = bAlongX ? FVector(Step, 12.f, H) : FVector(12.f, Step, H);
			ParapetXf.Add(FTransform(FRotator::ZeroRotator, Center, Size / 100.f));
			AddBox(Center, Size * 0.5f, TEXT("VillaParapetCol"));
		}
	};
	// Primo piano: arrivo rampa ovest sul bordo nord; partenza rampa est a sud.
	if (Floors >= 2)
	{
		AddParapet(true, VL_WellY1, VL_WellX0, VL_StairW0, VL_STORY);
		AddParapet(true, VL_WellY1, VL_StairW1, VL_WellX1, VL_STORY);
		AddParapet(true, VL_WellY0, VL_WellX0, VL_StairE0, VL_STORY);
		AddParapet(true, VL_WellY0, VL_StairE1, VL_WellX1, VL_STORY);
		AddParapet(false, VL_WellX1, VL_WellY0, VL_WellY1, VL_STORY);
	}
	// Secondo piano: arrivo rampa est sul bordo nord; sud e est chiusi.
	if (Floors >= 3)
	{
		AddParapet(true, VL_WellY1, VL_WellX0, VL_StairE0, VL_STORY * 2.f);
		AddParapet(true, VL_WellY1, VL_StairE1, VL_WellX1, VL_STORY * 2.f);
		AddParapet(true, VL_WellY0, VL_WellX0, VL_WellX1, VL_STORY * 2.f);
		AddParapet(false, VL_WellX1, VL_WellY0, VL_WellY1, VL_STORY * 2.f);
	}
	if (ParapetXf.Num() > 0)
	{
		AddInstanceBatch(Cube, ParapetXf, FName(TEXT("VillaParapet")), TEXT("wall"));
	}

	// ── Arredi: piano terra ─────────────────────────────────────────────────
	// Atrio: passaggio centrale libero, arredi solo lungo i bordi.
	AddFurniture(Kit, TEXT("Console_Shelf"), FVector(-370.f, -520.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Living_Mirror"), FVector(-387.f, -520.f, 110.f), 90.f, false, false);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-340.f, -740.f, 0.f));
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(340.f, -740.f, 0.f));
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(-200.f, -500.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(200.f, -500.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Console_Shelf"), FVector(370.f, 150.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Living_Mirror"), FVector(387.f, 150.f, 110.f), 270.f, false, false);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(340.f, -150.f, 0.f));
	AddFurniture(Kit, TEXT("Console_Shelf"), FVector(0.f, 770.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-340.f, 760.f, 0.f));

	// Salone ovest-sud (9 x 9 m): salotto attorno al camino/TV.
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(-950.f, -350.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(-750.f, -350.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("TV_Unit"), FVector(-850.f, -755.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("TV"), FVector(-850.f, -742.f, 50.f), 0.f, false, false);
	AddFurniture(Kit, TEXT("Sofa_Three_Seat"), FVector(-850.f, -150.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Coffee_Table"), FVector(-850.f, -400.f, 0.f));
	AddFurniture(Kit, TEXT("Armchair"), FVector(-600.f, -560.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Armchair"), FVector(-1100.f, -560.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Bookcase"), FVector(-1250.f, -300.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Bookcase"), FVector(-1250.f, -100.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Floor_Lamp"), FVector(-480.f, -700.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-1250.f, -740.f, 0.f));

	// Biblioteca ovest-nord (9 x 7 m) meno il bagno ospiti (3,5 x 3,5).
	AddFurniture(Kit, TEXT("Bookcase"), FVector(-1250.f, 200.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Bookcase"), FVector(-1250.f, 340.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Bookcase"), FVector(-700.f, 150.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("Reading_Nook_Chair"), FVector(-700.f, 380.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("Side_Table"), FVector(-580.f, 380.f, 0.f));
	AddFurniture(Kit, TEXT("Bedroom_Desk"), FVector(-650.f, 760.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Desk_Chair"), FVector(-650.f, 650.f, 0.f), 0.f);
	// Computer della biblioteca: completo di monitor sulla scrivania, cosi' la
	// demo ha davvero una postazione PC (sedia + scrivania + schermo) e non
	// solo la voce di menu.
	AddFurniture(Kit, TEXT("Computer_Monitor"), FVector(-650.f, 782.f, 92.f), 180.f, false, false);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-500.f, 220.f, 0.f));
	AddFurniture(Kit, TEXT("Floor_Lamp"), FVector(-1150.f, 380.f, 0.f), 0.f, true, false);
	// Bagno ospiti.
	AddFurniture(Kit, TEXT("Bath"), FVector(-1125.f, 740.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("Toilet"), FVector(-1250.f, 490.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Basin_Unit"), FVector(-985.f, 520.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Bath_Mat"), FVector(-1100.f, 620.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Towel_Rail"), FVector(-1280.f, 620.f, 120.f), 90.f, false, false);

	// Pranzo est-sud (9 x 9 m): tavolo da 8 al centro, passaggio perimetrale.
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(950.f, -350.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Dining_Table"), FVector(950.f, -350.f, 0.f));
	AddFurniture(Kit, TEXT("Dining_Chair"), FVector(950.f, -230.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Dining_Chair"), FVector(950.f, -470.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("Dining_Chair"), FVector(830.f, -350.f, 0.f), 90.f);
	AddFurniture(Kit, TEXT("Dining_Chair"), FVector(1070.f, -350.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Console_Shelf"), FVector(1250.f, -680.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Living_Mirror"), FVector(1265.f, -680.f, 110.f), 270.f, false, false);
	AddFurniture(Kit, TEXT("Drawer_Base"), FVector(1250.f, -120.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(500.f, -750.f, 0.f));

	// Cucina est-nord (9 x 7 m): isola centrale e parete attrezzata a est.
	AddFurniture(Kit, TEXT("Fridge"), FVector(1250.f, 230.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Sink_Unit"), FVector(1250.f, 380.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Oven"), FVector(1250.f, 510.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Base_Cabinet"), FVector(1250.f, 650.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("Hob"), FVector(1230.f, 650.f, 92.f), 270.f, false, false);
	AddFurniture(Kit, TEXT("Kitchen_Island"), FVector(850.f, 350.f, 0.f));
	AddFurniture(Kit, TEXT("Bar_Stool"), FVector(730.f, 230.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Bar_Stool"), FVector(900.f, 230.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("Kettle"), FVector(790.f, 350.f, 97.f), 0.f, false, false);
	AddFurniture(Kit, TEXT("Fruit_Bowl"), FVector(900.f, 350.f, 97.f), 0.f, false, false);
	AddFurniture(Kit, TEXT("Dish_Rack"), FVector(1230.f, 380.f, 95.f), 270.f, false, false);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(500.f, 200.f, 0.f));

	if (Floors >= 2)
	{
	// ── Arredi: primo piano ─────────────────────────────────────────────────
	// Galleria (4 m di larghezza a est del foro scala).
	AddFurniture(Kit, TEXT("Console_Shelf"), FVector(370.f, -650.f, VL_STORY + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(340.f, 700.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(200.f, 0.f, VL_STORY + 0.f), 0.f, true, false);

	// Camera padronale ovest-sud (9 x 9 m).
	AddFurniture(Kit, TEXT("Bedroom_Rug"), FVector(-950.f, -650.f, VL_STORY + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Double_Bed"), FVector(-950.f, -650.f, VL_STORY + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(-1130.f, -765.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(-770.f, -765.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Table_Lamp"), FVector(-1130.f, -765.f, VL_STORY + 52.f), 0.f, false, false);
	AddFurniture(Kit, TEXT("Table_Lamp"), FVector(-770.f, -765.f, VL_STORY + 52.f), 0.f, false, false);
	AddFurniture(Kit, TEXT("Dresser"), FVector(-1250.f, -200.f, VL_STORY + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Living_Mirror"), FVector(-1265.f, -200.f, VL_STORY + 110.f), 90.f, false, false);
	AddFurniture(Kit, TEXT("Armchair"), FVector(-550.f, -650.f, VL_STORY + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-1250.f, -750.f, VL_STORY + 0.f));

	// Cabina armadi (est della zona nord) e bagno padronale (ovest).
	AddFurniture(Kit, TEXT("Wardrobe"), FVector(-700.f, 730.f, VL_STORY + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Wardrobe"), FVector(-520.f, 730.f, VL_STORY + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Dresser"), FVector(-550.f, 200.f, VL_STORY + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Bath"), FVector(-1075.f, 745.f, VL_STORY + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Shower_Cubicle"), FVector(-1245.f, 200.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Toilet"), FVector(-900.f, 180.f, VL_STORY + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Basin_Unit"), FVector(-900.f, 420.f, VL_STORY + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Bath_Mat"), FVector(-1100.f, 560.f, VL_STORY + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Bath_Plant"), FVector(-1200.f, 400.f, VL_STORY + 0.f));

	// Camera 2 (sud-est) e camera 3 (nord-est), con bagni agli angoli est.
	AddFurniture(Kit, TEXT("Bedroom_Rug"), FVector(700.f, -650.f, VL_STORY + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Double_Bed"), FVector(700.f, -650.f, VL_STORY + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(540.f, -765.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(860.f, -765.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Wardrobe"), FVector(700.f, -60.f, VL_STORY + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Dresser"), FVector(500.f, -200.f, VL_STORY + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Reading_Nook_Chair"), FVector(900.f, -200.f, VL_STORY + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Shower_Cubicle"), FVector(1150.f, -740.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Toilet"), FVector(1045.f, -520.f, VL_STORY + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Basin_Unit"), FVector(1250.f, -620.f, VL_STORY + 0.f), 270.f);

	AddFurniture(Kit, TEXT("Bedroom_Rug"), FVector(700.f, 650.f, VL_STORY + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Double_Bed"), FVector(700.f, 650.f, VL_STORY + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(540.f, 765.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(860.f, 765.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Wardrobe"), FVector(700.f, 60.f, VL_STORY + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Dresser"), FVector(500.f, 200.f, VL_STORY + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Shower_Cubicle"), FVector(1150.f, 740.f, VL_STORY + 0.f));
	AddFurniture(Kit, TEXT("Toilet"), FVector(1045.f, 520.f, VL_STORY + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Basin_Unit"), FVector(1250.f, 620.f, VL_STORY + 0.f), 270.f);

	}

	if (Floors >= 3)
	{
	// ── Arredi: secondo piano ───────────────────────────────────────────────
	// Sala da ballo ovest-sud (9 x 9 m): pista libera al centro.
	AddFurniture(Kit, TEXT("Keyboard_Piano"), FVector(-1180.f, -720.f, VL_STORY * 2.f + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Sofa_Two_Seat"), FVector(-1250.f, -200.f, VL_STORY * 2.f + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Pouffe"), FVector(-550.f, -700.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-550.f, -150.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-1250.f, 50.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Console_Shelf"), FVector(-850.f, -770.f, VL_STORY * 2.f + 0.f), 0.f);

	// Salotto ovest-nord (9 x 7 m).
	AddFurniture(Kit, TEXT("Floor_Carpet_2m"), FVector(-1100.f, 450.f, VL_STORY * 2.f + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("TV_Unit"), FVector(-1100.f, 760.f, VL_STORY * 2.f + 0.f), 180.f);
	AddFurniture(Kit, TEXT("TV"), FVector(-1100.f, 745.f, VL_STORY * 2.f + 50.f), 180.f, false, false);
	AddFurniture(Kit, TEXT("Sofa_Three_Seat"), FVector(-1100.f, 200.f, VL_STORY * 2.f + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Coffee_Table"), FVector(-1100.f, 450.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Armchair"), FVector(-800.f, 450.f, VL_STORY * 2.f + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Bookcase"), FVector(-1250.f, 300.f, VL_STORY * 2.f + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Plant_Large"), FVector(-500.f, 750.f, VL_STORY * 2.f + 0.f));

	// Camera 4 (sud-est) e camera 5 (nord-est), con bagni agli angoli est.
	AddFurniture(Kit, TEXT("Bedroom_Rug"), FVector(700.f, -650.f, VL_STORY * 2.f + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Double_Bed"), FVector(700.f, -650.f, VL_STORY * 2.f + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(540.f, -765.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(860.f, -765.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Wardrobe"), FVector(700.f, -60.f, VL_STORY * 2.f + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Dresser"), FVector(500.f, -200.f, VL_STORY * 2.f + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Shower_Cubicle"), FVector(1150.f, -740.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Toilet"), FVector(1045.f, -520.f, VL_STORY * 2.f + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Basin_Unit"), FVector(1250.f, -620.f, VL_STORY * 2.f + 0.f), 270.f);

	AddFurniture(Kit, TEXT("Bedroom_Rug"), FVector(700.f, 650.f, VL_STORY * 2.f + 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("Double_Bed"), FVector(700.f, 650.f, VL_STORY * 2.f + 0.f), 0.f);
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(540.f, 765.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Bedside_Table"), FVector(860.f, 765.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Wardrobe"), FVector(700.f, 60.f, VL_STORY * 2.f + 0.f), 180.f);
	AddFurniture(Kit, TEXT("Dresser"), FVector(500.f, 200.f, VL_STORY * 2.f + 0.f), 270.f);
	AddFurniture(Kit, TEXT("Shower_Cubicle"), FVector(1150.f, 740.f, VL_STORY * 2.f + 0.f));
	AddFurniture(Kit, TEXT("Toilet"), FVector(1045.f, 520.f, VL_STORY * 2.f + 0.f), 90.f);
	AddFurniture(Kit, TEXT("Basin_Unit"), FVector(1250.f, 620.f, VL_STORY * 2.f + 0.f), 270.f);

	}

	// ── Oggetti speciali che i kit non hanno (cassaforte, lavatrice...) ─────
	// Sono attori interattivi veri: niente piu' cubi-decorazione sparsi.
	UStaticMesh* ArtMesh = LoadKitMesh(Kit, TEXT("Wall_Art_Frames"));
	SpawnFurnitureActor(Kit, TEXT("Wall_Art_Frames"), FVector(-850.f, -780.f, 175.f),
		0.f, false, EHuntixInteractableKind::Painting, ArtMesh, FVector(1.25f, 1.f, 1.25f),
		TEXT("h_quadro_salone"), TEXT("Quadro del salone"), TEXT("gold"), false);
	SpawnFurnitureActor(Kit, TEXT("Wall_Art_Frames"), FVector(400.f, 760.f, 980.f),
		180.f, false, EHuntixInteractableKind::Painting, ArtMesh, FVector(1.25f, 1.f, 1.25f),
		TEXT("h_quadro_salotto"), TEXT("Quadro del salotto"), TEXT("gold"), false);

	// Cassaforte: mobiletto basso in metallo.
	if (Floors >= 2)
	{
		SpawnFurnitureActor(Kit, NAME_None, FVector(-1160.f, -120.f, VL_STORY + 0.f),
			0.f, false, EHuntixInteractableKind::Safe, LoadKitMesh(Kit, TEXT("Base_Cabinet")), FVector(0.9f, 0.9f, 0.95f),
			TEXT("h_cassaforte"), TEXT("Cassaforte"), TEXT("metal"), false);
	}
	// Lavatrice: elettrodomestico a colonna.
	SpawnFurnitureActor(Kit, NAME_None, FVector(1080.f, 700.f, 0.f),
		0.f, false, EHuntixInteractableKind::Washer, LoadKitMesh(Kit, TEXT("Oven")), FVector(1.f, 1.f, 1.f),
		TEXT("h_lavatrice"), TEXT("Lavatrice"), TEXT("white"), false);
	// Termostato: pannello a parete.
	SpawnFurnitureActor(Kit, NAME_None, FVector(390.f, -790.f, 150.f),
		0.f, false, EHuntixInteractableKind::Thermostat, LoadKitMesh(Kit, TEXT("Wall_Art_Frames")), FVector(0.32f, 0.12f, 0.30f),
		TEXT("h_termostato"), TEXT("Termostato"), TEXT("white"), false);
	// Calendario: quadro a parete (parete est, ruotato verso l'interno).
	SpawnFurnitureActor(Kit, NAME_None, FVector(1290.f, 450.f, 135.f),
		90.f, false, EHuntixInteractableKind::Calendar, LoadKitMesh(Kit, TEXT("Wall_Art_Frames")), FVector(0.55f, 0.10f, 0.95f),
		TEXT("h_calendario"), TEXT("Calendario"), TEXT("white"), false);
	// Telefono: piccolo schermo sul tavolo (monitor in miniatura).
	SpawnFurnitureActor(Kit, NAME_None, FVector(-370.f, -505.f, 90.f),
		0.f, false, EHuntixInteractableKind::Phone, LoadKitMesh(Kit, TEXT("Computer_Monitor")), FVector(0.28f, 0.28f, 0.28f),
		TEXT("h_telefono"), TEXT("Telefono"), TEXT("dark"), false);

	// ── Luci calde, basse, senza ombre: LDR mobile senza auto-esposizione ───
	AddRoomLight(FVector(0.f, -550.f, 270.f), 300.f, 1000.f);
	AddRoomLight(FVector(200.f, 600.f, 270.f), 260.f, 900.f);
	AddRoomLight(FVector(-850.f, -400.f, 270.f), 320.f, 1100.f);
	AddRoomLight(FVector(-800.f, 420.f, 270.f), 260.f, 950.f);
	AddRoomLight(FVector(-1125.f, 625.f, 270.f), 160.f, 550.f);
	AddRoomLight(FVector(850.f, -380.f, 270.f), 320.f, 1100.f);
	AddRoomLight(FVector(900.f, 450.f, 270.f), 300.f, 1000.f);

	AddRoomLight(FVector(200.f, -500.f, 630.f), 260.f, 900.f);
	AddRoomLight(FVector(200.f, 600.f, 630.f), 220.f, 800.f);
	AddRoomLight(FVector(-900.f, -500.f, 630.f), 300.f, 1000.f);
	AddRoomLight(FVector(-600.f, 450.f, 630.f), 180.f, 600.f);
	AddRoomLight(FVector(-1100.f, 450.f, 630.f), 180.f, 600.f);
	AddRoomLight(FVector(700.f, -500.f, 630.f), 260.f, 900.f);
	AddRoomLight(FVector(1150.f, -625.f, 630.f), 150.f, 550.f);
	AddRoomLight(FVector(700.f, 500.f, 630.f), 260.f, 900.f);
	AddRoomLight(FVector(1150.f, 625.f, 630.f), 150.f, 550.f);

	AddRoomLight(FVector(200.f, -500.f, 990.f), 240.f, 850.f);
	AddRoomLight(FVector(200.f, 600.f, 990.f), 220.f, 800.f);
	AddRoomLight(FVector(-850.f, -400.f, 990.f), 340.f, 1200.f);
	AddRoomLight(FVector(-1000.f, 450.f, 990.f), 300.f, 1000.f);
	AddRoomLight(FVector(700.f, -500.f, 990.f), 260.f, 900.f);
	AddRoomLight(FVector(1150.f, -625.f, 990.f), 150.f, 550.f);
	AddRoomLight(FVector(700.f, 500.f, 990.f), 260.f, 900.f);
	AddRoomLight(FVector(1150.f, 625.f, 990.f), 150.f, 550.f);

	// ── Zona salvataggio all'ingresso ───────────────────────────────────────
	// (marker visuale nascosto: il trigger resta attivo, ma non compare un cubo a terra)
	UStaticMeshComponent* Marker = AddMesh(Cube, FVector(VL_DoorX, -VL_Y + 140.f, 1.2f),
		FRotator::ZeroRotator, FVector(1.6f, 1.6f, 0.02f), false, TEXT("SaveMarker"));
	if (Marker)
	{
		Marker->SetVisibility(false, true);
		Marker->SetHiddenInGame(true);
		Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// Etichette (italiano, come il resto della UI).
	AddLabel(TEXT("VILLA HUNTIX"), FVector(0.f, -HalfY - 40.f, 430.f), 180.f, 70.f);
	AddLabel(TEXT("ATRIO"), FVector(0.f, -650.f, 300.f), 180.f, 34.f);
	AddLabel(TEXT("SALVATAGGIO"), FVector(0.f, -680.f, 175.f), 180.f, 26.f);
	AddLabel(TEXT("SALONE"), FVector(-850.f, -350.f, 300.f), 180.f, 32.f);
	AddLabel(TEXT("BIBLIOTECA"), FVector(-800.f, 450.f, 300.f), 180.f, 32.f);
	AddLabel(TEXT("PRANZO"), FVector(950.f, -350.f, 300.f), 180.f, 32.f);
	AddLabel(TEXT("CUCINA"), FVector(850.f, 450.f, 300.f), 180.f, 32.f);
	AddLabel(TEXT("CAMERA PADRONALE"), FVector(-900.f, -500.f, 660.f), 180.f, 30.f);
	AddLabel(TEXT("SALA DA BALLO"), FVector(-850.f, -400.f, 1020.f), 180.f, 30.f);

	UE_LOG(LogHuntix, Log,
		TEXT("[StarterHouse] villa costruita: %.0fx%.0f cm, 3 piani, mesh=%d batch=%d box=%d luci=%d"),
		HalfX * 2.f, HalfY * 2.f, MeshComps.Num(), InstancedComps.Num(),
		BoxComps.Num(), LightComps.Num());
}

// ─────────────────────────────────────────────────────────────────────────────
// Muro continuo con varchi larghi. I tronchi pieni sono moduli scalati in
// larghezza; sopra i varchi c'e' un architrave. Le finestre (bWindows) hanno
// collisione piena (non si attraversano), le porte no.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildWallLine(bool bAlongX, float Fixed, float From, float To,
	float BaseZ, const TArray<FVector>& Openings, bool bWindows, bool bInterior)
{
	const EHuntixHouseKit Kit = EHuntixHouseKit::CozyHome;
	UStaticMesh* WallMesh = LoadKitMesh(Kit, TEXT("Wall_Straight_2m"));
	UStaticMesh* WinMesh = LoadKitMesh(Kit, TEXT("Wall_Window_2m"));
	const FName Tint = bInterior ? FName(TEXT("wall_warm")) : FName(TEXT("wall"));

	if (From > To) { const float T = From; From = To; To = T; }

	TArray<FVector> Sorted = Openings;
	Sorted.Sort([](const FVector& A, const FVector& B) { return A.X < B.X; });

	// Trasformazione di un modulo di larghezza Width e altezza Height, con la
	// base a BaseZ + ZOffset. Il muro importato e' largo 2 m e alto 2.7 m.
	auto Xf = [&](float Center, float Width, float Height, float ZOffset) -> FTransform
	{
		const FRotator Rot = bAlongX ? FRotator::ZeroRotator : FRotator(0.f, 90.f, 0.f);
		const FVector Loc = bAlongX
			? FVector(Center, Fixed, BaseZ + ZOffset)
			: FVector(Fixed, Center, BaseZ + ZOffset);
		const FVector Scale(Width / 200.f, 1.f, Height / 270.f);
		return FTransform(Rot, Loc, Scale);
	};

	auto AddWallBox = [&](float Start, float End, float Z0, float Z1)
	{
		if (End - Start < 1.f || Z1 - Z0 < 1.f) return;
		const float Center = (Start + End) * 0.5f;
		const float Len = End - Start;
		const FVector C = bAlongX
			? FVector(Center, Fixed, (Z0 + Z1) * 0.5f)
			: FVector(Fixed, Center, (Z0 + Z1) * 0.5f);
		const FVector E = bAlongX
			? FVector(Len * 0.5f, VL_T * 0.5f, (Z1 - Z0) * 0.5f)
			: FVector(VL_T * 0.5f, Len * 0.5f, (Z1 - Z0) * 0.5f);
		AddBox(C, E, TEXT("VillaWallCol"));
	};

	TArray<FTransform> WallXf;
	TArray<FTransform> WinXf;

	auto AddSolid = [&](float Start, float End)
	{
		const float Len = End - Start;
		if (Len < 1.f) return;
		const int32 N = FMath::FloorToInt(Len / 200.f);
		for (int32 i = 0; i < N; ++i)
		{
			WallXf.Add(Xf(Start + 100.f + i * 200.f, 200.f, VL_H, 0.f));
		}
		const float Rem = Len - N * 200.f;
		if (Rem > 1.f)
		{
			WallXf.Add(Xf(Start + N * 200.f + Rem * 0.5f, Rem, VL_H, 0.f));
		}
		AddWallBox(Start, End, BaseZ, BaseZ + VL_H);
	};

	float Cursor = From;
	for (const FVector& Op : Sorted)
	{
		const float W = FMath::Max(60.f, Op.Y);
		float A = FMath::Clamp(Op.X - W * 0.5f, From, To);
		float B = FMath::Clamp(Op.X + W * 0.5f, From, To);
		if (B <= Cursor) continue;
		A = FMath::Max(A, Cursor);
		if (A > Cursor) AddSolid(Cursor, A);

		const float Head = FMath::Clamp(Op.Z, 120.f, VL_H - 20.f);
		const bool bWindow = bWindows && Head < 240.f;
		if (bWindow)
		{
			if (WinMesh != nullptr)
			{
				WinXf.Add(Xf((A + B) * 0.5f, B - A, VL_H, 0.f));
			}
			else
			{
				AddWallBox(A, B, BaseZ, BaseZ + VL_H);
			}
		}
		else
		{
			if (VL_H - Head > 1.f)
			{
				WallXf.Add(Xf((A + B) * 0.5f, B - A, VL_H - Head, Head));
			}
			AddWallBox(A, B, BaseZ + Head, BaseZ + VL_H);
		}
		Cursor = FMath::Max(Cursor, B);
	}
	if (Cursor < To) AddSolid(Cursor, To);

	// Ogni segmento muro/finestra e' un oggetto interattivo (tap = menu).
	// Le trasformazioni Xf() sono gia' in spazio locale della casa.
	int32 WallIdx = 0;
	for (const FTransform& T : WallXf)
	{
		++WallIdx;
		SpawnFurnitureActor(Kit, FName(TEXT("Wall_Straight_2m")),
			T.GetLocation(), T.Rotator().Yaw, false,
			EHuntixInteractableKind::Decor, WallMesh, T.GetScale3D(),
			FString::Printf(TEXT("h_muro_%d_%d"), (int32)BaseZ, WallIdx),
			bInterior ? TEXT("Muro interno") : TEXT("Muro"), Tint, false);
	}
	int32 WinIdx = 0;
	for (const FTransform& T : WinXf)
	{
		++WinIdx;
		SpawnFurnitureActor(Kit, FName(TEXT("Wall_Window_2m")),
			T.GetLocation(), T.Rotator().Yaw, false,
			EHuntixInteractableKind::Window, WinMesh, T.GetScale3D(),
			FString::Printf(TEXT("h_finestra_%d_%d"), (int32)BaseZ, WinIdx),
			TEXT("Finestra"), Tint, false);
	}
}

// ─────────────────────────────────────────────────────────────────────────────
// Rampa piena a 20 gradini (18 cm di alzata, 30 cm di pedata) con parapetti
// a segmenti sui lati aperti. Ogni gradino ha la sua collisione a blocco.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildStaircase(float BaseZ, float XMin, float XMax,
	float YStart, float YEnd, bool bWestRail, bool bEastRail)
{
	UStaticMesh* Cube = LoadMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	const float Run = (YEnd - YStart) / static_cast<float>(VL_StairSteps);
	const float Rise = VL_STORY / static_cast<float>(VL_StairSteps);
	const float MidX = (XMin + XMax) * 0.5f;

	// Gradini VISIVI (senza collisione fisica sui riser: altrimenti il
	// movimento del personaggio sbatte sulla faccia verticale e non sale).
	TArray<FTransform> StepXf;
	for (int32 i = 0; i < VL_StairSteps; ++i)
	{
		const float Y0 = YStart + i * Run;
		const float Y1 = Y0 + Run;
		const float H = (i + 1) * Rise;
		const FVector Center(MidX, (Y0 + Y1) * 0.5f, BaseZ + H * 0.5f);
		const FVector Size(XMax - XMin, Run, H);
		StepXf.Add(FTransform(FRotator::ZeroRotator, Center, Size / 100.f));
	}
	AddInstanceBatch(Cube, StepXf, FName(TEXT("VillaStairStep")), TEXT("wood"));

	// Superficie di salita liscia (solo rilevamento pavimento, niente urto fisico):
	// evita il "muro" del gradino e permette di salire in modo continuo.
	{
		const float TotalRun = YEnd - YStart;
		const int32 Segs = VL_StairSteps;
		for (int32 i = 0; i < Segs; ++i)
		{
			const float Y0 = YStart + i * Run;
			const float Y1 = Y0 + Run;
			const float H = (i + 1) * Rise;
			// Lastra sottile sul piano del gradino, leggermente estesa in avanti
			// per non lasciare "buchi" tra un gradino e l'altro.
			const float ExtY = Run * 0.5f + 2.f;
			const FVector Center(MidX, (Y0 + Y1) * 0.5f, BaseZ + H - 3.f);
			const FVector Extent((XMax - XMin) * 0.5f, ExtY, 3.f);
			const FName N = MakeUniqueObjectName(this, UBoxComponent::StaticClass(), TEXT("VillaStepWalk"));
			UBoxComponent* Box = NewObject<UBoxComponent>(this, N);
			Box->SetMobility(EComponentMobility::Movable);
			Box->SetupAttachment(Root);
			Box->SetBoxExtent(Extent);
			Box->SetRelativeLocation(Center);
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetCollisionProfileName(TEXT("Custom"));
			Box->SetCollisionResponseToAllChannels(ECR_Ignore);
			Box->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Box->SetCollisionObjectType(ECC_WorldStatic);
			Box->SetGenerateOverlapEvents(false);
			Box->RegisterComponent();
			BoxComps.Add(Box);
		}
	}

	auto AddRail = [&](float XSide)
	{
		TArray<FTransform> RailXf;
		constexpr int32 Group = 4;
		for (int32 k = 0; k < VL_StairSteps; k += Group)
		{
			const int32 Last = FMath::Min(k + Group - 1, VL_StairSteps - 1);
			const float Y0 = YStart + k * Run;
			const float Y1 = YStart + (Last + 1) * Run;
			const float Top = BaseZ + (Last + 1) * Rise + 100.f;
			const float Bottom = BaseZ;
			const FVector Center(XSide, (Y0 + Y1) * 0.5f, (Bottom + Top) * 0.5f);
			const FVector Size(10.f, Y1 - Y0, Top - Bottom);
			RailXf.Add(FTransform(FRotator::ZeroRotator, Center, Size / 100.f));
			AddBox(Center, Size * 0.5f, TEXT("VillaRailCol"));
		}
		AddInstanceBatch(Cube, RailXf, FName(TEXT("VillaStairRail")), TEXT("stone"));
	};
	if (bWestRail) AddRail(XMin - 5.f);
	if (bEastRail) AddRail(XMax + 5.f);
}

// ─────────────────────────────────────────────────────────────────────────────
// Vicinato: guscio DowntownKit (6 x 6 m) + arredi del kit indicato.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildNeighborDowntown(EHuntixHouseKit Kit, const FString& Label)
{
	constexpr float H = NB_H;
	const float MinX = -NB_W * 0.5f;
	const float MaxX = NB_W * 0.5f;
	const float MinY = -NB_D * 0.5f;
	const float MaxY = NB_D * 0.5f;

	// Guscio DowntownKit (stesso impianto della vecchia casa, ora solo per il vicinato).
	UStaticMesh* Brick = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Brick_Plain_3.Brick_Plain_3"));
	UStaticMesh* Floor = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Floor_2x2.Floor_2x2"));
	UStaticMesh* Roof = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	UStaticMesh* DoorFrame = LoadMesh(TEXT("/Game/DowntownKit/Meshes/DoorFrame_Wooden.DoorFrame_Wooden"));
	UStaticMesh* Door = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Door_1.Door_1"));
	if (!Brick || !Floor || !Roof)
	{
		++MissingMeshes;
		FHuntixAndroidBridge::Diag(FString::Printf(
			TEXT("[StarterHouse] guscio DowntownKit MANCANTE (kit=%s)"), KitName(Kit)));
	}

	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddMesh(Floor, FVector(X, Y, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
			AddMesh(Roof, FVector(X, Y, H + 20.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("NFloor"));

	// Pareti esterne, porta sud al centro.
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		AddMesh(Brick, FVector(X, MaxY, 0.f), FRotator(0.f, 180.f, 0.f), FVector(1.f), false, NAME_None);
		if (!FMath::IsNearlyZero(X))
		{
			AddMesh(Brick, FVector(X, MinY, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
	{
		AddMesh(Brick, FVector(MaxX, Y, 0.f), FRotator(0.f, 90.f, 0.f), FVector(1.f), false, NAME_None);
		AddMesh(Brick, FVector(MinX, Y, 0.f), FRotator(0.f, -90.f, 0.f), FVector(1.f), false, NAME_None);
	}
	AddMesh(DoorFrame, FVector(0.f, MinY, 0.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
	AddMesh(Door, FVector(0.f, MinY, 0.f), FRotator(0.f, 35.f, 0.f), FVector(1.f), false, NAME_None);

	AddBox(FVector(0.f, MaxY + 10.f, H * 0.5f), FVector(NB_W * 0.5f, 10.f, H * 0.5f), TEXT("NWallN"));
	AddBox(FVector(MaxX + 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("NWallE"));
	AddBox(FVector(MinX - 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("NWallW"));
	AddBox(FVector(-185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("NWallSL"));
	AddBox(FVector(185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("NWallSR"));
	AddBox(FVector(0.f, 0.f, H + 15.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 15.f), TEXT("NroofCol"));

	if (Kit == EHuntixHouseKit::Quaternius)
	{
		// Arredi Quaternius (gi' importati per la casa storica).
		AddFurniture(Kit, TEXT("Couch_Medium1"), FVector(-100.f, -120.f, 0.f), 0.f);
		AddFurniture(Kit, TEXT("Table_RoundSmall"), FVector(-100.f, 0.f, 0.f));
		AddFurniture(Kit, TEXT("Chair_1"), FVector(90.f, -30.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Shelf_2"), FVector(270.f, -230.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Houseplant_1"), FVector(-260.f, -250.f, 0.f));
		AddFurniture(Kit, TEXT("Bed_Single"), FVector(-170.f, 190.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("NightStand_1"), FVector(-270.f, 260.f, 0.f));
		AddFurniture(Kit, TEXT("Kitchen_Fridge"), FVector(265.f, 100.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Kitchen_Sink"), FVector(265.f, 200.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("Bathroom_Toilet"), FVector(230.f, 265.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("Bathroom_Sink"), FVector(100.f, 275.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("Light_Ceiling1"), FVector(0.f, 0.f, H - 40.f), 0.f, false, false);
	}
	else if (Kit == EHuntixHouseKit::Kenney)
	{
		// Arredi Kenney (guscio sempre DowntownKit in questo percorso).
		AddFurniture(Kit, TEXT("loungeSofa"), FVector(-100.f, -120.f, 0.f), 0.f);
		AddFurniture(Kit, TEXT("tableCoffee"), FVector(-100.f, 0.f, 0.f));
		AddFurniture(Kit, TEXT("chair"), FVector(80.f, -30.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("bookcaseOpen"), FVector(270.f, -230.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("pottedPlant"), FVector(-260.f, -250.f, 0.f));
		AddFurniture(Kit, TEXT("bedSingle"), FVector(-170.f, 190.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("sideTable"), FVector(-270.f, 260.f, 0.f));
		AddFurniture(Kit, TEXT("kitchenFridge"), FVector(265.f, 100.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("kitchenSink"), FVector(265.f, 200.f, 0.f), 270.f);
		AddFurniture(Kit, TEXT("toilet"), FVector(230.f, 265.f, 0.f), 180.f);
		AddFurniture(Kit, TEXT("bathroomSink"), FVector(100.f, 275.f, 0.f), 180.f);
	}

	AddRoomLight(FVector(0.f, 0.f, H - 60.f), 380.f, 550.f);
	AddLabel(Label, FVector(0.f, -NB_D * 0.5f - 70.f, H + 40.f));
}

// ─────────────────────────────────────────────────────────────────────────────
// Vicinato: kit Kenney completo (guscio + arredi), 6 x 6 m.
// Muri Kenney alti 2.58 m su griglia 2 m (i modelli sono a scala 0.5).
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildNeighborKenney()
{
	constexpr float H = 258.f;
	const float MinX = -NB_W * 0.5f;
	const float MaxX = NB_W * 0.5f;
	const float MinY = -NB_D * 0.5f;
	const float MaxY = NB_D * 0.5f;
	const EHuntixHouseKit Kit = EHuntixHouseKit::Kenney;

	// Pavimento e tetto (moduli floorFull 2x2).
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddKitMesh(Kit, TEXT("floorFull"), FVector(X, Y, 0.f));
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("KFloor"));
	// Tetto: un solo modulo DowntownKit, invisibile dall'interno ma chiude la casa.
	UStaticMesh* Roof = LoadMesh(TEXT("/Game/DowntownKit/Meshes/Roof_2x2.Roof_2x2"));
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddMesh(Roof, FVector(X, Y, H + 20.f), FRotator::ZeroRotator, FVector(1.f), false, NAME_None);
		}
	}
	AddBox(FVector(0.f, 0.f, H + 15.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 15.f), TEXT("KroofCol"));

	// Muri perimetrali con porta sud (wallDoorway al centro) e finestre.
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		AddKitMesh(Kit, TEXT("wall"), FVector(X, MaxY, 0.f), 180.f);
		if (FMath::IsNearlyZero(X))
		{
			AddKitMesh(Kit, TEXT("wallDoorway"), FVector(X, MinY, 0.f));
			AddKitMesh(Kit, TEXT("doorwayFront"), FVector(X, MinY, 0.f));
		}
		else
		{
			AddKitMesh(Kit, TEXT("wallWindow"), FVector(X, MinY, 0.f));
		}
	}
	for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
	{
		AddKitMesh(Kit, TEXT("wall"), FVector(MaxX, Y, 0.f), 90.f);
		AddKitMesh(Kit, TEXT("wall"), FVector(MinX, Y, 0.f), -90.f);
	}

	AddBox(FVector(0.f, MaxY + 10.f, H * 0.5f), FVector(NB_W * 0.5f, 10.f, H * 0.5f), TEXT("KWallN"));
	AddBox(FVector(MaxX + 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("KWallE"));
	AddBox(FVector(MinX - 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("KWallW"));
	AddBox(FVector(-175.f, MinY - 10.f, H * 0.5f), FVector(125.f, 10.f, H * 0.5f), TEXT("KWallSL"));
	AddBox(FVector(175.f, MinY - 10.f, H * 0.5f), FVector(125.f, 10.f, H * 0.5f), TEXT("KWallSR"));

	// Arredi Kenney.
	AddFurniture(Kit, TEXT("loungeSofa"), FVector(-120.f, -140.f, 0.f), 0.f);
	AddFurniture(Kit, TEXT("tableCoffee"), FVector(-120.f, -20.f, 0.f));
	AddFurniture(Kit, TEXT("rugRectangle"), FVector(-120.f, -60.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("chair"), FVector(60.f, -60.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("cabinetTelevision"), FVector(-120.f, 250.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("televisionModern"), FVector(-120.f, 250.f, 50.f), 180.f, false, false);
	AddFurniture(Kit, TEXT("bookcaseOpen"), FVector(270.f, -240.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("pottedPlant"), FVector(-260.f, -250.f, 0.f));
	AddFurniture(Kit, TEXT("bedDouble"), FVector(-170.f, 190.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("sideTable"), FVector(-280.f, 265.f, 0.f));
	AddFurniture(Kit, TEXT("lampRoundFloor"), FVector(-60.f, 270.f, 0.f), 0.f, true, false);
	AddFurniture(Kit, TEXT("kitchenFridge"), FVector(265.f, 90.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("kitchenSink"), FVector(265.f, 180.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("kitchenStove"), FVector(265.f, 250.f, 0.f), 270.f);
	AddFurniture(Kit, TEXT("toilet"), FVector(120.f, 275.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("bathroomSink"), FVector(30.f, 275.f, 0.f), 180.f);
	AddFurniture(Kit, TEXT("lampSquareCeiling"), FVector(0.f, 0.f, H - 20.f), 0.f, false, false);

	AddRoomLight(FVector(0.f, 0.f, H - 60.f), 380.f, 550.f);
	AddLabel(HouseLabel, FVector(0.f, -NB_D * 0.5f - 70.f, H + 60.f));
}

// ─────────────────────────────────────────────────────────────────────────────
// Vicinato: guscio modulare loafbrr "Interiors A" (muri 3 m, moduli 2x2)
// completato con arredi Cozy Home.
// ─────────────────────────────────────────────────────────────────────────────
void AHuntixStarterHouse::BuildNeighborLoafbrr()
{
	constexpr float H = 280.f;
	const float MinX = -NB_W * 0.5f;
	const float MaxX = NB_W * 0.5f;
	const float MinY = -NB_D * 0.5f;
	const float MaxY = NB_D * 0.5f;
	const EHuntixHouseKit Kit = EHuntixHouseKit::Loafbrr;

	// Pavimento + soffitto in un solo modulo (FloorCeiling_2x2).
	for (float X = MinX + NB_Module * 0.5f; X < MaxX; X += NB_Module)
	{
		for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
		{
			AddKitMesh(Kit, TEXT("FloorCeiling_2x2"), FVector(X, Y, 0.f));
		}
	}
	AddBox(FVector(0.f, 0.f, -10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("LFloor"));
	AddBox(FVector(0.f, 0.f, H + 10.f), FVector(NB_W * 0.5f, NB_D * 0.5f, 10.f), TEXT("LCeil"));

	// Muri: sud con porta (Wall_2m_Door_A) e finestra, nord con finestra.
	AddKitMesh(Kit, TEXT("Wall_2m"), FVector(-200.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Wall_2m_Door_A"), FVector(0.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Wall_2m_Window_A"), FVector(200.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Wall_2m_Window_A"), FVector(-200.f, MaxY, 0.f), 180.f);
	AddKitMesh(Kit, TEXT("Wall_2m"), FVector(0.f, MaxY, 0.f), 180.f);
	AddKitMesh(Kit, TEXT("Wall_2m"), FVector(200.f, MaxY, 0.f), 180.f);
	for (float Y = MinY + NB_Module * 0.5f; Y < MaxY; Y += NB_Module)
	{
		AddKitMesh(Kit, TEXT("Wall_2m_Window_A"), FVector(MaxX, Y, 0.f), 90.f);
		AddKitMesh(Kit, TEXT("Wall_2m"), FVector(MinX, Y, 0.f), -90.f);
	}
	AddKitMesh(Kit, TEXT("Door_A_Frame"), FVector(0.f, MinY, 0.f));
	AddKitMesh(Kit, TEXT("Door_A_Door"), FVector(0.f, MinY, 0.f), 25.f);

	AddBox(FVector(0.f, MaxY + 10.f, H * 0.5f), FVector(NB_W * 0.5f, 10.f, H * 0.5f), TEXT("LWallN"));
	AddBox(FVector(MaxX + 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("LWallE"));
	AddBox(FVector(MinX - 10.f, 0.f, H * 0.5f), FVector(10.f, NB_D * 0.5f, H * 0.5f), TEXT("LWallW"));
	AddBox(FVector(-185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("LWallSL"));
	AddBox(FVector(185.f, MinY - 10.f, H * 0.5f), FVector(115.f, 10.f, H * 0.5f), TEXT("LWallSR"));

	// Arredi Cozy Home (il kit loafbrr e' solo architettura).
	const EHuntixHouseKit F = EHuntixHouseKit::CozyHome;
	AddFurniture(F, TEXT("Sofa_Two_Seat"), FVector(-120.f, -130.f, 0.f), 0.f);
	AddFurniture(F, TEXT("Coffee_Table"), FVector(-120.f, -10.f, 0.f));
	AddFurniture(F, TEXT("Living_Rug"), FVector(-120.f, -40.f, 0.f), 0.f, true, false);
	AddFurniture(F, TEXT("Armchair"), FVector(80.f, -70.f, 0.f), 270.f);
	AddFurniture(F, TEXT("TV_Unit"), FVector(-120.f, 250.f, 0.f), 180.f);
	AddFurniture(F, TEXT("TV"), FVector(-120.f, 240.f, 47.f), 180.f, false, false);
	AddFurniture(F, TEXT("Bookcase"), FVector(275.f, -230.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Plant_Large"), FVector(-260.f, -250.f, 0.f));
	AddFurniture(F, TEXT("Double_Bed"), FVector(-170.f, 190.f, 0.f), 180.f);
	AddFurniture(F, TEXT("Bedside_Table"), FVector(-280.f, 265.f, 0.f));
	AddFurniture(F, TEXT("Wardrobe"), FVector(275.f, 260.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Fridge"), FVector(265.f, 60.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Sink_Unit"), FVector(265.f, 150.f, 0.f), 270.f);
	AddFurniture(F, TEXT("Toilet"), FVector(120.f, 275.f, 0.f), 180.f);
	AddFurniture(F, TEXT("Basin_Unit"), FVector(30.f, 275.f, 0.f), 180.f);

	AddRoomLight(FVector(0.f, 0.f, H - 50.f), 380.f, 550.f);
	AddLabel(HouseLabel, FVector(0.f, -NB_D * 0.5f - 70.f, H + 70.f));
}


FString AHuntixStarterHouse::GetHouseInteractableName() const
{
	return HouseLabel.IsEmpty() ? TEXT("Casa") : HouseLabel;
}

TArray<FInteractAction> AHuntixStarterHouse::GetHouseActions() const
{
	TArray<FInteractAction> Out;
	auto Add = [&Out](const TCHAR* Id, const TCHAR* Label)
	{
		FInteractAction A; A.Id = Id; A.Label = Label; A.bEnabled = true; Out.Add(A);
	};
	Add(TEXT("house_info"), TEXT("Info casa"));
	Add(TEXT("house_style"), TEXT("Cambia stile muri"));
	return Out;
}

FString AHuntixStarterHouse::ExecuteHouseAction(const FString& ActionId)
{
	if (ActionId == TEXT("house_style"))
	{
		static int32 StyleIdx = 0;
		StyleIdx = (StyleIdx + 1) % 3;
		const FLinearColor C = (StyleIdx == 1) ? FLinearColor(0.78f,0.68f,0.55f,1.f)
			: (StyleIdx == 2 ? FLinearColor(0.92f,0.91f,0.88f,1.f) : FLinearColor(0.86f,0.79f,0.68f,1.f));
		for (auto& Pair : TintCache)
		{
			if (Pair.Key == TEXT("wall") || Pair.Key == TEXT("wall_warm"))
			{
				if (Pair.Value) Pair.Value->SetVectorParameterValue(TEXT("Color"), C);
			}
		}
		return TEXT("Stile muri aggiornato");
	}
	return FString::Printf(TEXT("%s: struttura della casa."), *GetHouseInteractableName());
}
