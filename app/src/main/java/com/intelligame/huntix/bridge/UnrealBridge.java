package com.intelligame.huntix.bridge;

import android.util.Log;

/**
 * Ponte Android <-> Unreal (Mandato HUNTIX §3).
 *
 * Non sostituisce Bridge.kt: gli eventi generati da Unreal passano attraverso
 * lo stesso dispatcher Bridge.onUnityMessage usato dal motore precedente,
 * cosi' il profilo Android non deve conoscere il motore grafico.
 */
public final class UnrealBridge {
    private static final String TAG = "HuntixUnrealBridge";

    /** Implementato dal modulo C++ Unreal (JNI). */
    public static native void nativeEventFromAndroid(String event, String json);

    /** Unreal -> Android: instrada gli eventi al bridge esistente. */
    public static void onEventFromUnreal(String event, String json) {
        try {
            Bridge.onUnityMessage(event, json);
        } catch (Throwable t) {
            Log.e(TAG, "Evento Unreal non instradato: " + event, t);
        }
    }

    /** Android -> Unreal: da chiamare dal profilo per ripristinare lo stato. */
    public static void sendToUnreal(String event, String json) {
        try {
            nativeEventFromAndroid(event, json);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "Libreria Unreal non caricata, evento ignorato: " + event);
        }
    }
}
