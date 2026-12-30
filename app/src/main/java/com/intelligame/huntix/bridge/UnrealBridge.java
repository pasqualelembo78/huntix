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
            diagEvent("<- Unreal: " + event + " " + clip(json));
            Bridge.onUnityMessage(event, json);
        } catch (Throwable t) {
            Log.e(TAG, "Evento Unreal non instradato: " + event, t);
            com.intelligame.huntix.AppLog.INSTANCE.e(
                    "UnrealBridge", "Evento Unreal non instradato: " + event, t);
        }
    }

    /**
     * Diagnostica scritta dal motore nativo nel log disco dell'app: senza
     * adb/logcat e' l'unico modo per vedere cosa fa Unreal prima della prima
     * partita. Chiamata via JNI da HuntixAndroidBridge.cpp.
     */
    public static void onNativeDiag(String msg) {
        try {
            Log.d(TAG, "[Unreal] " + msg);
            com.intelligame.huntix.AppLog.INSTANCE.d("Unreal", msg);
        } catch (Throwable ignored) {
            // La diagnostica non deve mai far cadere il gioco.
        }
    }

    public static void enterVehicle(int variant) {
        sendToUnreal("VehicleEnter", "{\"variant\":" + variant + "}");
    }

    public static void exitVehicle() {
        sendToUnreal("VehicleExit", "{}");
    }

    public static void vehicleThrottle(float value) {
        sendToUnreal("VehicleThrottle", "{\"value\":" + value + "}");
    }

    public static void vehicleSteer(float value) {
        sendToUnreal("VehicleSteer", "{\"value\":" + value + "}");
    }

    public static void vehicleBrake(float value) {
        sendToUnreal("VehicleBrake", "{\"value\":" + value + "}");
    }

    /** Android -> Unreal: da chiamare dal profilo per ripristinare lo stato. */
    public static void sendToUnreal(String event, String json) {
        try {
            diagEvent("-> Unreal: " + event + " " + clip(json));
            nativeEventFromAndroid(event, json);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "Libreria Unreal non caricata, evento ignorato: " + event);
            com.intelligame.huntix.AppLog.INSTANCE.w(
                    "UnrealBridge", "Libreria Unreal non caricata, evento ignorato: " + event);
        }
    }

    // PlayerPosition arriva ogni pochi secondi: si logga il primo e poi uno
    // ogni 2 secondi, così il file di log resta leggibile su un device reale.
    private static long lastPosLogMs = 0L;

    private static void diagEvent(String line) {
        if (line.contains("PlayerPosition")) {
            long now = System.currentTimeMillis();
            if (now - lastPosLogMs < 2000L) return;
            lastPosLogMs = now;
        }
        com.intelligame.huntix.AppLog.INSTANCE.d("UnrealBridge", clip(line));
    }

    private static String clip(String s) {
        if (s == null) return "";
        return s.length() <= 260 ? s : s.substring(0, 260) + "…";
    }
}
