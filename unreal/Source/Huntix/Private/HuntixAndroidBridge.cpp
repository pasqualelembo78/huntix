#include "HuntixAndroidBridge.h"

#include "Huntix.h"
#include "HuntixChunkSubsystem.h"
#include "HuntixEggSubsystem.h"
#include "HuntixTileSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#if PLATFORM_ANDROID
#include "AndroidApplication.h"
#include "JavaWrapper.h"
#endif

bool FHuntixAndroidBridge::SendToAndroid(const FString& Event, const FString& Json)
{
#if PLATFORM_ANDROID
	JNIEnv* Env = FAndroidApplication::GetJavaEnv();
	if (Env == nullptr) return false;

	jclass Class = FJavaWrapper::FindClass(Env,
		"com/intelligame/huntix/bridge/UnrealBridge", false);
	if (Class == nullptr) return false;

	jmethodID Method = FJavaWrapper::FindStaticMethod(Env, Class,
		"onEventFromUnreal", "(Ljava/lang/String;Ljava/lang/String;)V", false);
	if (Method == nullptr) return false;

	jstring JEvent = Env->NewStringUTF(TCHAR_TO_UTF8(*Event));
	jstring JJson = Env->NewStringUTF(TCHAR_TO_UTF8(*Json));
	Env->CallStaticVoidMethod(Class, Method, JEvent, JJson);
	Env->DeleteLocalRef(JEvent);
	Env->DeleteLocalRef(JJson);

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
	if (Eggs != nullptr) Eggs->HandleAndroidEvent(Event, Json);
	if (Tiles != nullptr) Tiles->HandleAndroidEvent(Event, Json);
	if (Chunks != nullptr) Chunks->HandleAndroidEvent(Event, Json);
	if (Eggs == nullptr && Tiles == nullptr && Chunks == nullptr)
	{
		UE_LOG(LogHuntix, Warning,
			TEXT("[bridge] Android -> Unreal ricevuto senza subsystem: %s"), *Event);
	}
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
		FHuntixAndroidBridge::DispatchFromAndroid(
			UTF8_TO_TCHAR(EventUtf8), UTF8_TO_TCHAR(JsonUtf8));
		Env->ReleaseStringUTFChars(Event, EventUtf8);
		Env->ReleaseStringUTFChars(Json, JsonUtf8);
	}
}
#endif
