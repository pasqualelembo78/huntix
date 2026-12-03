#include "HuntixAndroidBridge.h"

#include "Huntix.h"
#include "HuntixChunkSubsystem.h"
#include "HuntixEggSubsystem.h"
#include "HuntixTileSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Async/Async.h"

#if PLATFORM_ANDROID
#include "Android/AndroidJavaEnv.h"
#endif

bool FHuntixAndroidBridge::SendToAndroid(const FString& Event, const FString& Json)
{
#if PLATFORM_ANDROID
	JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
	if (Env == nullptr) return false;

	// Carica la classe dell'app con il class loader di Android: se l'APK
	// gira da solo (senza host) la classe manca e l'evento viene ignorato.
	jobject Loader = AndroidJavaEnv::GetClassLoader();
	if (Loader == nullptr) return false;

	jclass LoaderClass = Env->GetObjectClass(Loader);
	jmethodID LoadClass = Env->GetMethodID(LoaderClass, "loadClass",
		"(Ljava/lang/String;)Ljava/lang/Class;");
	if (LoadClass == nullptr)
	{
		if (Env->ExceptionCheck()) Env->ExceptionClear();
		Env->DeleteLocalRef(LoaderClass);
		return false;
	}

	jstring ClassName = Env->NewStringUTF(
		"com.intelligame.huntix.bridge.UnrealBridge");
	jclass Class = static_cast<jclass>(
		Env->CallObjectMethod(Loader, LoadClass, ClassName));
	Env->DeleteLocalRef(ClassName);
	Env->DeleteLocalRef(LoaderClass);
	if (Env->ExceptionCheck() || Class == nullptr)
	{
		if (Env->ExceptionCheck()) Env->ExceptionClear();
		return false;
	}

	jmethodID Method = Env->GetStaticMethodID(Class, "onEventFromUnreal",
		"(Ljava/lang/String;Ljava/lang/String;)V");
	if (Method == nullptr)
	{
		if (Env->ExceptionCheck()) Env->ExceptionClear();
		Env->DeleteLocalRef(Class);
		return false;
	}

	jstring JEvent = Env->NewStringUTF(TCHAR_TO_UTF8(*Event));
	jstring JJson = Env->NewStringUTF(TCHAR_TO_UTF8(*Json));
	Env->CallStaticVoidMethod(Class, Method, JEvent, JJson);
	Env->DeleteLocalRef(JEvent);
	Env->DeleteLocalRef(JJson);
	Env->DeleteLocalRef(Class);

	if (Env->ExceptionCheck())
	{
		Env->ExceptionDescribe();
		Env->ExceptionClear();
		return false;
	}
	return true;
#else
	UE_LOG(LogHuntix, Log, TEXT("[bridge] %s -> Android (solo log: non e' Android): %s"),
		*Event, *Json);
	return true;
#endif
}

namespace
{
	// Eventi arrivati da Android prima che i subsystem esistano: vengono
	// consegnati da FlushPending() sul game thread a inizio partita.
	TArray<TPair<FString, FString>> GPendingAndroidEvents;

	// Eventi arrivati dal thread UI (es. GameActivity.onCreate) PRIMA che il
	// TaskGraph sia inizializzato. In quella fase AsyncTask() va in crash in
	// TGraphTask::SetupPrereqs (task graph nullo), quindi si parcheggiano qui
	// e FlushPending() li travasa in GPendingAndroidEvents sul game thread.
	TArray<TPair<FString, FString>> GEarlyAndroidEvents;
	FCriticalSection GEarlyAndroidEventsLock;

	void DispatchNow(const FString& Event, const FString& Json)
	{
		UGameInstance* GameInstance = nullptr;
		if (GEngine != nullptr)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
				{
					GameInstance = Context.OwningGameInstance;
					break;
				}
			}
		}

		UHuntixEggSubsystem* Eggs = GameInstance != nullptr
			? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
		UHuntixTileSubsystem* Tiles = GameInstance != nullptr
			? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
		UHuntixChunkSubsystem* Chunks = GameInstance != nullptr
			? GameInstance->GetSubsystem<UHuntixChunkSubsystem>() : nullptr;
		if (Eggs != nullptr) Eggs->HandleAndroidEvent(Event, Json);
		if (Tiles != nullptr) Tiles->HandleAndroidEvent(Event, Json);
		if (Chunks != nullptr) Chunks->HandleAndroidEvent(Event, Json);
		if (Eggs == nullptr && Tiles == nullptr && Chunks == nullptr)
		{
			UE_LOG(LogHuntix, Warning,
				TEXT("[bridge] Android -> Unreal ricevuto senza subsystem: %s"), *Event);
		}
	}
}

bool FHuntixAndroidBridge::FlushPending()
{
	// Gli eventi parcheggiati prima dell'avvio del TaskGraph sono i piu'
	// vecchi: vanno consegnati prima di quelli gia' in GPendingAndroidEvents.
	TArray<TPair<FString, FString>> Pending;
	{
		FScopeLock Lock(&GEarlyAndroidEventsLock);
		Pending = MoveTemp(GEarlyAndroidEvents);
		GEarlyAndroidEvents.Reset();
	}
	for (TPair<FString, FString>& Late : GPendingAndroidEvents)
	{
		Pending.Emplace(MoveTemp(Late.Key), MoveTemp(Late.Value));
	}
	GPendingAndroidEvents.Reset();

	bool bHadPlayerPosition = false;
	for (const TPair<FString, FString>& Event : Pending)
	{
		if (Event.Key == TEXT("PlayerPosition")) bHadPlayerPosition = true;
		DispatchNow(Event.Key, Event.Value);
	}
	return bHadPlayerPosition;
}

void FHuntixAndroidBridge::DispatchFromAndroid(const FString& Event, const FString& Json)
{
	UGameInstance* GameInstance = nullptr;
	if (GEngine != nullptr)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
			{
				GameInstance = Context.OwningGameInstance;
				break;
			}
		}
	}

	UHuntixEggSubsystem* Eggs = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixEggSubsystem>() : nullptr;
	UHuntixTileSubsystem* Tiles = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixTileSubsystem>() : nullptr;
	UHuntixChunkSubsystem* Chunks = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixChunkSubsystem>() : nullptr;
	if (Eggs == nullptr && Tiles == nullptr && Chunks == nullptr)
	{
		if (GPendingAndroidEvents.Num() >= 32)
		{
			GPendingAndroidEvents.RemoveAt(0);
		}
		GPendingAndroidEvents.Emplace(Event, Json);
		UE_LOG(LogHuntix, Log,
			TEXT("[bridge] evento Android in coda prima dei subsystem: %s"), *Event);
		return;
	}
	DispatchNow(Event, Json);
}

#if PLATFORM_ANDROID
extern "C"
{
	JNIEXPORT void JNICALL
	Java_com_intelligame_huntix_bridge_UnrealBridge_nativeEventFromAndroid(
		JNIEnv* Env, jclass, jstring Event, jstring Json)
	{
		if (Env == nullptr || Event == nullptr || Json == nullptr) return;

		const char* EventUtf8 = Env->GetStringUTFChars(Event, nullptr);
		const char* JsonUtf8 = Env->GetStringUTFChars(Json, nullptr);
		const FString EventStr = UTF8_TO_TCHAR(EventUtf8);
		const FString JsonStr = UTF8_TO_TCHAR(JsonUtf8);
		Env->ReleaseStringUTFChars(Event, EventUtf8);
		Env->ReleaseStringUTFChars(Json, JsonUtf8);

		// GameActivity.onCreate -> sendInitialStateToUnreal() arriva qui prima
		// che il TaskGraph sia inizializzato: AsyncTask in quella fase va in
		// crash (TGraphTask<FAsyncGraphTask>::SetupPrereqs dereferenzia il task
		// graph nullo). Si parcheggia l'evento; FlushPending() lo consegna sul
		// game thread quando i subsystem sono pronti.
		if (!FTaskGraphInterface::IsRunning())
		{
			FScopeLock Lock(&GEarlyAndroidEventsLock);
			if (GEarlyAndroidEvents.Num() >= 32)
			{
				GEarlyAndroidEvents.RemoveAt(0);
			}
			GEarlyAndroidEvents.Emplace(EventStr, JsonStr);
			// Log a basso livello: in questa fase il log di Unreal puo' non
			// essere ancora inizializzato.
			FPlatformMisc::LowLevelOutputDebugStringf(
				TEXT("[bridge] evento Android in coda prima del TaskGraph: %s\n"),
				*EventStr);
			return;
		}

		AsyncTask(ENamedThreads::GameThread, [EventStr, JsonStr]()
		{
			FHuntixAndroidBridge::DispatchFromAndroid(EventStr, JsonStr);
		});
	}
}
#endif
