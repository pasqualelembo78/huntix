# ══════════════════════════════════════════════════════════════════
# Huntix ProGuard rules — ottimizzati per riduzione dimensione APK
#
# NOTA: le librerie (Firebase, GMS, ARCore, SceneView, Sentry, Filament)
# forniscono già le loro regole ProGuard via consumer-rules.pro.
# NON duplicare qui regole broad come "-keep class com.google.** { *; }"
# perché bloccano R8 e impediscono la rimozione del codice morto.
# ══════════════════════════════════════════════════════════════════

# ── JNI — regola generale: nessun metodo nativo può essere rinominato ─────────
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}

# ── Unreal Engine — glue Java invocata DAL NATIVO per nome ────────────────────
# `libUnreal.so` (JNI_OnLoad -> FJavaWrapper::FindClassesAndMethods) cerca con
# GetMethodID/GetFieldID i metodi `AndroidThunkJava_*` di GameActivity e le
# classi di supporto del motore. R8 non vede quei riferimenti (sono stringhe nel
# C++), quindi senza queste regole li considera codice morto e li rimuove:
# l'app va in crash all'avvio con
#   NoSuchMethodError: ...AndroidThunkJava_ShowConsoleWindow...
#   Assertion failed: Method != 0 [AndroidJNI.cpp]
# La regola broad sotto copre tutte le keep puntuali che Epic elenca in
# Engine/Build/Android/Java/proguard-project.txt (GameActivity, i receiver,
# MediaPlayer14, WebViewControl, ...): non restringerla senza verificare
# quali metodi il C++ cerca davvero per nome.
-keep class com.epicgames.unreal.** { *; }
-keep class * extends android.media.MediaPlayer { public *; }

# ── org.json — fornito dall'Android platform, non toccare ──────────────────────
-keep class org.json.** { *; }
-dontwarn org.json.**

# ── Gson / JSON data models — NON offuscare i nomi dei campi ──────────────────
-keep class com.intelligame.huntix.OwnedSurprise { *; }
-keep class com.intelligame.huntix.SurpriseCreature { *; }
-keep class com.intelligame.huntix.SurpriseCreature$Companion { *; }
-keep class com.intelligame.huntix.HatchedEgg { *; }
-keep class com.intelligame.huntix.HatchedEgg$Companion { *; }
-keep class com.intelligame.huntix.EggInventoryItem { *; }
-keep class com.intelligame.huntix.EggInventoryItem$Companion { *; }
-keep class com.intelligame.huntix.PlayerProfile { *; }
-keep class com.intelligame.huntix.PlayerProfile$Companion { *; }
-keep class com.intelligame.huntix.EggRarity { *; }
-keep class com.intelligame.huntix.ZoneType { *; }
-keep class com.intelligame.huntix.WeatherType { *; }
-keep class com.intelligame.huntix.WorldEgg { *; }
-keep class com.intelligame.huntix.LocationBadge { *; }
-keep class com.intelligame.huntix.IndoorSessionManager$* { <fields>; <init>(...); }
-keep class com.google.gson.reflect.TypeToken { *; }
-keep class * extends com.google.gson.reflect.TypeToken

# ── Unity bridge — invocato da C# (IL2CPP) via AndroidJavaClass/riflessione.
#    R8 non può vedere quei riferimenti (sono stringhe nel codice Unity), quindi
#    senza queste regole li rimuoverebbe e il bridge andrebbe in
#    ClassNotFoundException. ──────────────────────────────────────────────────────
-keep class com.intelligame.huntix.bridge.Bridge { *; }
-keep class com.intelligame.huntix.bridge.StoreUnityBridge { *; }
-keep class com.intelligame.huntix.bridge.BridgeActivity { *; }

# ── Real Life models (Gson serializzati con @SerializedName) ────────────────────
-keep class com.intelligame.huntix.reallife.** { <fields>; <init>(...); }

# ── Firebase data models (Gson/Reflection) ─────────────────────────────────────
-keep class com.intelligame.huntix.managers.** { <fields>; <init>(...); }

# ── Multiplayer data classes (Firebase RTDB getValue) ──────────────────────────
-keep class com.intelligame.huntix.MultiplayerManager$ChatMessage { <fields>; <init>(...); }
-keep class com.intelligame.huntix.MultiplayerManager$PlayerScore { <fields>; <init>(...); }

# ── Ready Player Me Avatar System ──────────────────────────────────────────────
-keep class com.intelligame.huntix.avatar.** { *; }
-keepclassmembers class com.intelligame.huntix.avatar.ReadyPlayerMeActivity$RPMBridge {
    public *;
}
-keep class com.intelligame.huntix.social.** { <fields>; <init>(...); }

# ── Activities started via Intent (must keep class names from R8 obfuscation) ─
-keep class com.intelligame.huntix.ui.POICustomPageActivity { *; }
-keep class com.intelligame.huntix.ui.POIWebViewActivity { *; }
-keep class com.intelligame.huntix.ui.BuildingInteriorActivity { *; }
-keep class * extends android.app.Activity
-keep class * extends androidx.appcompat.app.AppCompatActivity

# Unreal JNI bridge: C++ resolves this class/method by string name.
-keep class com.intelligame.huntix.bridge.UnrealBridge { *; }

# AndroidPermission plugin: libUnreal.so resolves this class by string name.
-keep class com.google.vr.sdk.samples.permission.** { *; }
