package com.unity3d.player;

import android.app.Activity;

/**
 * Stub minimale per compilare senza AAR Unity (migrazione a Unreal).
 * Non fornisce runtime Unity: currentActivity resta null.
 */
public class UnityPlayer {
    public static Activity currentActivity = null;

    public static void UnitySendMessage(String gameObject, String methodName, String message) {
        // no-op: motore Unity non piu' presente
    }
}
