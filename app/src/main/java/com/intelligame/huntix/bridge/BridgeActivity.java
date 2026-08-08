package com.intelligame.huntix.bridge;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import com.unity3d.player.UnityPlayerActivity;

public class BridgeActivity extends UnityPlayerActivity {

    public static final String EXTRA_MODE = "unity_mode";
    public static final String EXTRA_PARAMS = "unity_params";

    public static final String MODE_ESPLORA = "esplora";
    public static final String MODE_OUTDOOR = "outdoor";
    public static final String MODE_REALLIFE = "reallife";
    public static final String MODE_INDOOR = "indoor";
    public static final String MODE_MINIGAMES = "minigames";
    public static final String MODE_UOVA = "uova";
    public static final String MODE_RAID = "raid";
    public static final String MODE_CHAT = "chat";
    public static final String MODE_SOCIAL = "social";
    public static final String MODE_PROFILO = "profilo";
    public static final String MODE_NEGOZIO = "negozio";
    public static final String MODE_SQUADRA = "squadra";
    public static final String MODE_CLASSIFICA = "classifica";
    public static final String MODE_IMPOSTAZIONI = "impostazioni";
    public static final String MODE_CODEX = "codex";
    public static final String MODE_STREAK = "streak";
    public static final String MODE_MISSIONI = "missioni";
    public static final String MODE_BORSA = "borsa";
    public static final String MODE_ALTRO = "altro";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        String mode = getIntent().getStringExtra(EXTRA_MODE);
        if (mode != null) {
            if (MODE_ESPLORA.equals(mode) || MODE_OUTDOOR.equals(mode)) {
                Bridge.startOutdoorEngine();
            }
            com.unity3d.player.UnityPlayer.UnitySendMessage("GameManager", "OnEvent", "{\"action\":\"setMode\",\"mode\":\"" + mode + "\"}");
        }
        String params = getIntent().getStringExtra(EXTRA_PARAMS);
        if (params != null && !params.isEmpty()) {
            String escaped = params.replace("\\", "\\\\").replace("\"", "\\\"");
            com.unity3d.player.UnityPlayer.UnitySendMessage("GameManager", "OnEvent", "{\"action\":\"setParams\",\"params\":\"" + escaped + "\"}");
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
    }

    @Override
    protected void onPause() {
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        String mode = getIntent().getStringExtra(EXTRA_MODE);
        if (MODE_ESPLORA.equals(mode) || MODE_OUTDOOR.equals(mode)) {
            Bridge.stopOutdoorEngine();
        }
        super.onDestroy();
    }
}