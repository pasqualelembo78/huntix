#include "Huntix.h"

#define LOCTEXT_NAMESPACE "FHuntixModule"

DEFINE_LOG_CATEGORY(LogHuntix);

void FHuntixModule::StartupModule()
{
	UE_LOG(LogHuntix, Log, TEXT("Huntix: modulo Unreal avviato (caccia alle uova AR)."));
}

void FHuntixModule::ShutdownModule()
{
	UE_LOG(LogHuntix, Log, TEXT("Huntix: modulo Unreal arrestato."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_PRIMARY_GAME_MODULE(FHuntixModule, Huntix, "Huntix");
