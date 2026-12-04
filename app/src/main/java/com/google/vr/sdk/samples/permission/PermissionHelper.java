package com.google.vr.sdk.samples.permission;

import android.app.Activity;
import android.content.pm.PackageManager;

import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;

public final class PermissionHelper {
    private static final int PERMISSION_REQUEST_CODE = 1101;

    private PermissionHelper() {
    }

    public static Activity getForegroundActivity() {
        return com.epicgames.unreal.GameActivity.Get();
    }

    public static boolean checkPermission(String permission) {
        Activity activity = getForegroundActivity();
        return activity != null
                && ContextCompat.checkSelfPermission(activity, permission) == PackageManager.PERMISSION_GRANTED;
    }

    public static void acquirePermissions(String[] permissions) {
        Activity activity = getForegroundActivity();
        if (activity != null) {
            ActivityCompat.requestPermissions(activity, permissions, PERMISSION_REQUEST_CODE);
        }
    }

    public static native void onAcquirePermissions(String[] permissions, int[] grantResults);
}
