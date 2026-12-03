#include "Huntix.h"

#include "HuntixAndroidBridge.h"

#define LOCTEXT_NAMESPACE "FHuntixModule"

DEFINE_LOG_CATEGORY(LogHuntix);

void FHuntixModule::StartupModule()
{
	// Primo marker del modulo: se questo non arriva sul device, lo stallo e'
	// ancora prima del caricamento dei moduli di gioco (PreInit/RHI).
	FHuntixAndroidBridge::Diag(TEXT("[Module] FHuntixModule::StartupModule"));
	UE_LOG(LogHuntix, Log, TEXT("Huntix: modulo Unreal avviato (caccia alle uova AR)."));
}

void FHuntixModule::ShutdownModule()
{
	FHuntixAndroidBridge::Diag(TEXT("[Module] FHuntixModule::ShutdownModule"));
	UE_LOG(LogHuntix, Log, TEXT("Huntix: modulo Unreal arrestato."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_PRIMARY_GAME_MODULE(FHuntixModule, Huntix, "Huntix");
