#include "HuntixAndroidBridge.h"

#include "Huntix.h"
#include "HuntixChunkSubsystem.h"
#include "HuntixEggSubsystem.h"
#include "HuntixInteractionSubsystem.h"
#include "HuntixTileSubsystem.h"
#include "HuntixVehiclePawn.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Async/Async.h"

#if PLATFORM_ANDROID
#include "Android/AndroidJavaEnv.h"
#endif

namespace
{
#if PLATFORM_ANDROID
	/**
	 * Carica UnrealBridge con il class loader dell'app. Usato sia per gli
	 * eventi di gioco sia per la diagnostica: cosi' un fallimento di lookup e'
	 * visibile identico in entrambi i casi.
	 */
	bool GetAppBridgeClass(JNIEnv*& OutEnv, jclass& OutClass)
	{
		OutEnv = AndroidJavaEnv::GetJavaEnv();
		if (OutEnv == nullptr) return false;

		jobject Loader = AndroidJavaEnv::GetClassLoader();
		if (Loader == nullptr) return false;

		jclass LoaderClass = OutEnv->GetObjectClass(Loader);
		jmethodID LoadClass = OutEnv->GetMethodID(LoaderClass, "loadClass",
			"(Ljava/lang/String;)Ljava/lang/Class;");
		if (LoadClass == nullptr)
		{
			if (OutEnv->ExceptionCheck()) OutEnv->ExceptionClear();
			OutEnv->DeleteLocalRef(LoaderClass);
			return false;
		}

		jstring ClassName = OutEnv->NewStringUTF(
			"com.intelligame.huntix.bridge.UnrealBridge");
		OutClass = static_cast<jclass>(
			OutEnv->CallObjectMethod(Loader, LoadClass, ClassName));
		OutEnv->DeleteLocalRef(ClassName);
		OutEnv->DeleteLocalRef(LoaderClass);
		if (OutEnv->ExceptionCheck() || OutClass == nullptr)
		{
			if (OutEnv->ExceptionCheck()) OutEnv->ExceptionClear();
			return false;
		}
		return true;
	}
#endif

	/**
	 * Lo stato del motore finisce nel log disco dell'app (AppLog ->
	 * city3d_debug.log): e' l'unico canale diagnostico su device senza adb.
	 * Non passa da SendToAndroid: se il ponte e' rotto, qui si vede comunque.
	 */
	void DiagToAndroid(const FString& Msg)
	{
		UE_LOG(LogHuntix, Log, TEXT("[diag Unreal] %s"), *Msg);
#if PLATFORM_ANDROID
		JNIEnv* Env = nullptr;
		jclass Class = nullptr;
		if (!GetAppBridgeClass(Env, Class)) return;

		jmethodID Method = Env->GetStaticMethodID(Class, "onNativeDiag",
			"(Ljava/lang/String;)V");
		if (Method == nullptr)
		{
			if (Env->ExceptionCheck()) Env->ExceptionClear();
			Env->DeleteLocalRef(Class);
			return;
		}

		jstring JMsg = Env->NewStringUTF(TCHAR_TO_UTF8(*Msg));
		Env->CallStaticVoidMethod(Class, Method, JMsg);
		Env->DeleteLocalRef(JMsg);
		Env->DeleteLocalRef(Class);
		if (Env->ExceptionCheck())
		{
			Env->ExceptionDescribe();
			Env->ExceptionClear();
		}
#endif
	}
}

void FHuntixAndroidBridge::Diag(const FString& Message)
{
	DiagToAndroid(Message);
}

bool FHuntixAndroidBridge::SendToAndroid(const FString& Event, const FString& Json)
{
#if PLATFORM_ANDROID
	JNIEnv* Env = nullptr;
	jclass Class = nullptr;
	if (!GetAppBridgeClass(Env, Class))
	{
		DiagToAndroid(FString::Printf(
			TEXT("invio a Android non riuscito (class loader): %s"), *Event));
		return false;
	}

	jmethodID Method = Env->GetStaticMethodID(Class, "onEventFromUnreal",
		"(Ljava/lang/String;Ljava/lang/String;)V");
	if (Method == nullptr)
	{
		if (Env->ExceptionCheck()) Env->ExceptionClear();
		Env->DeleteLocalRef(Class);
		DiagToAndroid(FString::Printf(
			TEXT("invio a Android non riuscito (onEventFromUnreal mancante): %s"), *Event));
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
		DiagToAndroid(FString::Printf(
			TEXT("invio a Android non riuscito (eccezione JNI): %s"), *Event));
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

	float ParseVehicleFloat(const FString& Json, const TCHAR* Key)
	{
		TSharedPtr<FJsonObject> Object;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid()) return 0.f;
		double Value = 0.0;
		if (!Object->TryGetNumberField(Key, Value)) return 0.f;
		return static_cast<float>(Value);
	}

	void DispatchVehicleEvent(const FString& Event, const FString& Json)
	{
		UWorld* World = nullptr;
		if (GEngine != nullptr)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
				{
					World = Context.World();
					break;
				}
			}
		}
		if (World == nullptr) return;
		for (TActorIterator<AHuntixVehiclePawn> It(World); It; ++It)
		{
			AHuntixVehiclePawn* Vehicle = *It;
			if (Vehicle == nullptr) continue;
			if (Event == TEXT("VehicleEnter") || Event == TEXT("VehicleMountedRequest"))
			{
				Vehicle->EnterFromPlayer();
				return;
			}
			if (Event == TEXT("VehicleExit") || Event == TEXT("VehicleExitedRequest"))
			{
				Vehicle->ExitToPlayer();
				return;
			}
			if (Event == TEXT("VehicleThrottle") || Event == TEXT("VehicleThrottleInput") )
			{
				Vehicle->SetThrottle(ParseVehicleFloat(Json, TEXT("value")));
				return;
			}
			if (Event == TEXT("VehicleSteer") || Event == TEXT("VehicleSteerInput"))
			{
				Vehicle->SetSteer(ParseVehicleFloat(Json, TEXT("value")));
				return;
			}
			if (Event == TEXT("VehicleBrake") || Event == TEXT("VehicleBrakeInput"))
			{
				Vehicle->SetBrake(ParseVehicleFloat(Json, TEXT("value")));
				return;
			}
		}
	}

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
		UHuntixInteractionSubsystem* Interact = GameInstance != nullptr
			? GameInstance->GetSubsystem<UHuntixInteractionSubsystem>() : nullptr;
		if (Eggs != nullptr) Eggs->HandleAndroidEvent(Event, Json);
		if (Tiles != nullptr) Tiles->HandleAndroidEvent(Event, Json);
		if (Chunks != nullptr) Chunks->HandleAndroidEvent(Event, Json);
		if (Interact != nullptr) Interact->HandleAndroidEvent(Event, Json);
		DispatchVehicleEvent(Event, Json);
		if (Eggs == nullptr && Tiles == nullptr && Chunks == nullptr && Interact == nullptr)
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

	DiagToAndroid(FString::Printf(
		TEXT("FlushPending: consegno %d eventi Android"), Pending.Num()));

	bool bHadPlayerPosition = false;
	for (const TPair<FString, FString>& Event : Pending)
	{
		DiagToAndroid(FString::Printf(TEXT("dispatch %s %s"),
			*Event.Key, *Event.Value.Left(200)));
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
	UHuntixInteractionSubsystem* Interact = GameInstance != nullptr
		? GameInstance->GetSubsystem<UHuntixInteractionSubsystem>() : nullptr;
	if (Eggs == nullptr && Tiles == nullptr && Chunks == nullptr && Interact == nullptr)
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
			DiagToAndroid(FString::Printf(
				TEXT("evento Android parcheggiato (TaskGraph non attivo): %s"), *EventStr));
			return;
		}

		DiagToAndroid(FString::Printf(
			TEXT("evento Android in coda sul GameThread: %s"), *EventStr));
		AsyncTask(ENamedThreads::GameThread, [EventStr, JsonStr]()
		{
			FHuntixAndroidBridge::DispatchFromAndroid(EventStr, JsonStr);
		});
	}
}
#endif
