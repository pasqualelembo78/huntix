#!/usr/bin/env bash
#
# build_release.sh — Compila e firma (solo APK) release di Huntix
#
#Portabile da zero: funziona anche subito dopo `git clone`, senza
# keystore.properties. Se manca, genera keystore.properties (solo firma)
# e il keystore, e compila un APK firmato.
#
# Le API key delle funzionalità (AdMob, Sentry, ARCore, Firebase)
# si passano via ENVIRONMENT VARIABLES, NON più in keystore.properties:
#   export ADMOB_APP_ID=ca-app-pub-xxxxx~yyyy
#   export ADMOB_BANNER_ID=ca-app-pub-xxxxx/zzzz
#   export ADMOB_REWARDED_ID=ca-app-pub-xxxxx/wwww
#   export SENTRY_DSN=https://...
#   export ARCORE_API_KEY=AIza...
#   export WEB_CLIENT_ID=....apps.googleusercontent.com
# Se non settate, build.gradle usa i default hardcoded (AdMob di Huntix).
#
# LICENZA UNITY (automatica):
#   Ad ogni build lo script verifica systemd + servizio unity-license
#   (Xvfb + Unity Hub) + validità della UnityEntitlementLicense.xml.
#   Se qualcosa non va, avvia/ripara il servizio e rigenera la licenza
#   da solo (unitylic/ensure_unity_license.sh). Solo se anche il
#   re-login automatico fallisce, la build si ferma con un messaggio.
#   Per saltare il check: SKIP_UNITY_LICENSE_CHECK=1
#   Credenziali per il re-login automatico (se la sessione è scaduta):
#   export UNITY_EMAIL=... UNITY_PASSWORD=...
#   oppure file /root/.unity-credentials (email=/password=, chmod 600).
#
# INTEGRAZIONE UNITY → AAR (facoltativa, prima dell'APK):
#   All'avvio lo script chiede se serve creare/ricreare il file AAR Unity.
#   Se sì: export del gradle project da Unity (batchmode), build del modulo
#   :unityLibrary (Il2Cpp) con Gradle 7.5.1, copia degli AAR Unity in
#   app/libs/ e wiring automatico del gradle (app dipende dagli AAR Unity,
#   stub unityLibrary disattivato). Se no, l'APK viene compilato contro gli
#   stub unityLibrary (nessuna dipendenza da Unity).
#   Idempotente: se le fonti Unity sono invariate e l'AAR c'è già, salta.
#   ENV utili:
#     BUILD_UNITY_AAR=1   -> risponde "sì" senza chiedere
#     SKIP_UNITY_AAR=1    -> risponde "no" senza chiedere (usa gli stub)
#     FORCE_UNITY_AAR=1   -> forza la ricreazione anche se già aggiornato
#     UNITY_EDITOR=...    -> percorso dell'editor Unity (auto-rilevato)
#
# Logica di build/firma ripresa da build_app.sh (aria):
#   - rilevamento ANDROID_HOME
#   - creazione local.properties
#   - generazione keystore se assente (idempotente)
#   - assembleRelease
#   - firma APK con apksigner / zipalign
#
# Uso:
#   ./build_release.sh            # interattivo: CHIEDE "normale o ultra light?"
#   ./build_release.sh --auto     #usa valori di default per il nuovo keystore
#                                 # (senza flag chiede comunque la modalita')
#
# MODALITA' ULTRA LIGHT (SOLO TEST — non usare per lo store):
#   ./build_release.sh --ultra-light          # build leggera + install su device
#   ULTRA_LIGHT=1 SKIP_MAP_UPDATE=1 ./build_release.sh --auto
#   ./build_release.sh --install              # build normale + install su device
#
#   Cosa fa --ultra-light:
#   1) sostituisce TEMPORANEAMENTE le 303 immagini creatura_*.png del modulo
#      legacy (61 MB, Stored nell'APK) con PNG 1x1 gli stessi nomi: i riferimenti
#      R.drawable.creatura_N restano validi, quindi la build compila lo stesso.
#      L'APK passa da ~183 MiB a ~125 MiB. Gli originali vengono ripristinati
#      subito dopo la firma e comunque da trap EXIT/INT/TERM se la build fallisce.
#   2) salva una copia datata dell'APK firmato precedente in
#      app/build/outputs/apk/backups/ PRIMA di sovrascriverlo.
#   3) a fine build installa con `adb install -r` sul device connesso.
#      Opzioni: HUNTIX_ADB_TARGET=serial (sceglie il device), SKIP_INSTALL=1
#      (non installa), HUNTIX_INSTALL=1 (installa anche senza ultra-light).
#
#   ATTENZIONE: nell'APK ultra-light le figure del bestiario LEGACY sono 1x1.
#   E' pensata per testare citta'/camminata/uova, NON il bestiario. I sistemi
#   (uova, bridge, inventario, mini-giochi, indoor AR) restano tutti presenti.
#
set -euo pipefail

cd "$(dirname "$0")"

# ── Flag CLI + scelta interattiva della modalita' ───────────────
# Se non e' gia' stata decisa da flag/ENV, e la stdin e' un terminale,
# la PRIMA cosa che lo script chiede e' "normale o ultra light?".
BUILD_MODE_EXPLICIT=0
# Attenzione: ${VAR+x} e' vuoto solo se la variabile NON e' stata impostata,
# e va controllato PRIMA di assegnare i default "0" qui sotto (che altrimenti
# risulterebbero comunque "impostati" e sopprimerebbero la domanda).
[ -n "${ULTRA_LIGHT+x}" ] && BUILD_MODE_EXPLICIT=1
[ -n "${HUNTIX_INSTALL+x}" ] && BUILD_MODE_EXPLICIT=1
[ "${SKIP_INSTALL:-0}" = "1" ] && BUILD_MODE_EXPLICIT=1
ULTRA_LIGHT="${ULTRA_LIGHT:-0}"
HUNTIX_INSTALL="${HUNTIX_INSTALL:-0}"

for arg in "$@"; do
    case "$arg" in
        --ultra-light) ULTRA_LIGHT=1; HUNTIX_INSTALL=1; BUILD_MODE_EXPLICIT=1 ;;
        --install)     HUNTIX_INSTALL=1; BUILD_MODE_EXPLICIT=1 ;;
        --auto)        ;;  # compatibile con la documentazione storica
        *) echo ">> [args] argomento ignorato: $arg" ;;
    esac
done
if [ "$ULTRA_LIGHT" = "1" ] && [ "${SKIP_INSTALL:-0}" != "1" ]; then
    HUNTIX_INSTALL=1
fi

if [ "$BUILD_MODE_EXPLICIT" = "0" ]; then
    if [ -t 0 ]; then
        echo "============================================================"
        echo " Modalita' di build / installazione"
        echo "   1) normale     -> APK completo (~183 MiB) + installazione"
        echo "   2) ultra light -> APK test (~125 MiB) + installazione"
        echo "   3) solo build  -> APK completo, NESSUNA installazione"
        echo "============================================================"
        printf "Vuoi installazione normale o ultra light? [1/2/3, invio=1]: "
        MODE_RAW=""
        read -r MODE_RAW || true
        MODE_CHOICE="$(printf '%s' "$MODE_RAW" | tr '[:upper:]' '[:lower:]')"
        case "$MODE_CHOICE" in
            2|ultra|"ultra light"|ultralight|u)
                ULTRA_LIGHT=1; HUNTIX_INSTALL=1
                echo ">> Scelta: ULTRA LIGHT (build leggera + installazione a fine build)."
                ;;
            3|solo|"solo build"|build|skip|no|n)
                ULTRA_LIGHT=0; HUNTIX_INSTALL=0
                echo ">> Scelta: SOLO BUILD (nessuna installazione)."
                ;;
            *)
                ULTRA_LIGHT=0
                if [ "${SKIP_INSTALL:-0}" = "1" ]; then HUNTIX_INSTALL=0; else HUNTIX_INSTALL=1; fi
                echo ">> Scelta: NORMALE (APK completo + installazione a fine build)."
                ;;
        esac
    else
        echo ">> Stdin non interattivo: modalita' NORMALE senza installazione."
        echo "   Per scegliere in automatico: --ultra-light | --install | ULTRA_LIGHT=1 | HUNTIX_INSTALL=1"
    fi
fi

# ── Permessi di esecuzione (self-heal, idempotente) ──────────────
# Dopo clone/zip/import i bit '+x' possono sparire: ristabiliamoli qui,
# prima di tutto. Nessun errore: se un file manca, si va avanti; se il
# permesso è già giusto, non si tocca nulla.
ensure_exec() {
    local f="$1"
    [ -f "$f" ] || return 0
    if [ ! -x "$f" ]; then
        chmod +x "$f"
        echo ">> permesso di esecuzione aggiunto: $f"
    fi
}
echo ">> verifica permessi di esecuzione (idempotente, nessuna modifica se a posto) ..."
# binari/entrypoint principali
ensure_exec build_release.sh
ensure_exec gradlew
ensure_exec citystyle.sh
# tutti gli script bash della pipeline (root, backend, preprocessing, scripts, unitylic)
for f in backend/start_backend.sh backend/backup.sh \
         backend/preprocessing/aggiorna_mappa.sh \
         backend/preprocessing/aggiorna_italia.sh \
         backend/preprocessing/aggiorna_puglia.sh \
         backend/preprocessing/aggiorna_regione.sh \
         backend/preprocessing/aggiorna_citta.sh \
         backend/preprocessing/mondo_tile.sh \
         backend/preprocessing/mondo_prepara.sh \
         backend/preprocessing/dem_warm.sh \
         backend/preprocessing/warmup_foggia.sh \
         backend/preprocessing/srtm_download.sh \
         backend/preprocessing/cscheck/check.sh \
         unitylic/ensure_unity_license.sh \
         scripts/ricorrenze.sh scripts/add_game.sh scripts/add-store.sh \
         scripts/debug-runner.sh scripts/deploy_rules.sh; do
    ensure_exec "$f"
done
# tool Python della pipeline lanciabili anche come ./x.py
ensure_exec backend/preprocessing/osm_italy_processor.py
ensure_exec backend/preprocessing/tile_builder.py
ensure_exec backend/preprocessing/dem_warm.py

# ── Scelta autorizzazione ARCore Cloud Anchor ──────────────
# api     -> API key nel manifest, persistenza max 24h
# keyless -> OAuth client ID (package + SHA-1), persistenza 30+ giorni
echo "============================================================"
echo " Autorizzazione ARCore Cloud Anchor"
echo "   1) api     -> API key nel manifest  (persistenza max 24h)"
echo "   2) keyless -> OAuth client ID       (persistenza 30+ giorni)"
echo "============================================================"
AUTH_MODE="${AUTH_MODE:-api}"
while [ -z "$AUTH_MODE" ]; do
    read -rp "Vuoi usare 'api' o 'keyless'? [default: api]: " choice
    case "$choice" in
        keyless|Keyless|KEYLESS|2) AUTH_MODE="keyless" ;;
        api|Api|API|1|"")          AUTH_MODE="api" ;;
        *) echo "Inserisci 'api' o 'keyless'." ;;
    esac
done
echo ">> Modalita' scelta: $AUTH_MODE"

# ── Verifica/ripristino licenza Unity (auto-sufficiente) ─────
# Ad ogni build: controlla systemd, avvia il servizio unity-license
# (Xvfb + Unity Hub) se assente/non attivo, valida la licenza e, se ci
# sono problemi, la rigenera in automatico (vedi unitylic/ensure_unity_license.sh).
# Per saltare del tutto: SKIP_UNITY_LICENSE_CHECK=1
echo "============================================================"
echo " Verifica licenza Unity (systemd + Hub + XML)"
echo "============================================================"
UNITY_LICENSE_SCRIPT="$(dirname "$0")/unitylic/ensure_unity_license.sh"
if [ "${SKIP_UNITY_LICENSE_CHECK:-0}" = "1" ]; then
    echo ">> SKIP_UNITY_LICENSE_CHECK=1 — verifica licenza Unity saltata."
elif [ -x "$UNITY_LICENSE_SCRIPT" ]; then
    if "$UNITY_LICENSE_SCRIPT"; then
        echo ">> Licenza Unity: OK."
    else
        echo "!! Licenza Unity NON valida dopo tutti i tentativi automatici." >&2
        echo "   Log: unitylic/unity-license-check.log" >&2
        echo "   Per forzare la build senza check: SKIP_UNITY_LICENSE_CHECK=1" >&2
        exit 1
    fi
else
    echo ">> ensure_unity_license.sh non trovato — verifica licenza saltata."
fi

KEYSTORE_FILE="huntix-release.keystore"
PROPS_FILE="keystore.properties"

# ── Configurazione feature (override via ENV, altrimenti da keystore.properties) ──
# Web Client ID per Google Sign-In: priorità ENV > keystore.properties > default
if [ -z "${WEB_CLIENT_ID:-}" ] && [ -f "$PROPS_FILE" ]; then
    WEB_CLIENT_ID=$(grep '^webClientId=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-) || true
fi
WEB_CLIENT_ID="${WEB_CLIENT_ID:-418980419674-mq5d7a5jmbpujj4gfpitngobjcg17km5.apps.googleusercontent.com}"

# API key Firebase (Android key auto-created, non bloccata). Override via ENV FIREBASE_API_KEY.
FIREBASE_API_KEY="${FIREBASE_API_KEY:-AIzaSyAUghQDddae_P_OFCHVqPCZO8I4q-JJhYE}"

# ── Assicura un keystore.properties di firma (idempotente) ──
# Contiene chiavi di firma + webClientId per Google Sign-In.
# Le API key delle funzionalità vanno via ENV (vedi build.gradle).
if [ ! -f "$PROPS_FILE" ]; then
    cat > "$PROPS_FILE" <<EOF
# Generato automaticamente da build_release.sh (firma + webClientId).
storeFile=$KEYSTORE_FILE
storePassword=huntix123
keyAlias=huntix
keyPassword=huntix123
webClientId=$WEB_CLIENT_ID
EOF
    echo ">> Creato $PROPS_FILE (firma + webClientId)."
fi

# ── Rileva configurazione di firma da keystore.properties ──
STORE_FILE_VAL=$(grep '^storeFile=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)
STORE_PASS=$(grep '^storePassword=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)
KEY_ALIAS=$(grep '^keyAlias=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)
KEY_PASS=$(grep '^keyPassword=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)
[ -n "$STORE_FILE_VAL" ] && KEYSTORE_FILE="$STORE_FILE_VAL"

# ── File keystore.properties effettivo passato a gradle ──
GRADLE_KEYSTORE_PROPS="$PROPS_FILE"
if [ "$AUTH_MODE" = "keyless" ]; then
    echo ">> Keyless: escludo arcoreApiKey dal manifest (uso OAuth client ID Android)."
    TMP_PROPS="$(dirname "$PROPS_FILE")/keystore_properties_keyless.tmp"
    grep -v '^arcoreApiKey=' "$PROPS_FILE" > "$TMP_PROPS"
    GRADLE_KEYSTORE_PROPS="$TMP_PROPS"
    unset ARCORE_API_KEY
fi

# Genera/ricrea il keystore se il file fisico non esiste
if [ ! -f "$KEYSTORE_FILE" ]; then
    echo ">> Keystore $KEYSTORE_FILE assente — lo genero..."

    if [ ! -f "$KEYSTORE_FILE" ] || [ ! -f "$PROPS_FILE" ]; then
        STORE_PASS="${STORE_PASS:-huntix123}"
        KEY_ALIAS="${KEY_ALIAS:-huntix}"
        KEY_PASS="${KEY_PASS:-huntix123}"
        CN="${CN:-Huntix}"
        OU="${OU:-Huntix}"
        O="${O:-Huntix}"
        L="${L:-IT}"
        S="${S:-IT}"
        C="${C:-IT}"
    fi

    keytool -genkeypair \
        -v \
        -keystore "$KEYSTORE_FILE" \
        -alias "$KEY_ALIAS" \
        -keyalg RSA \
        -keysize 2048 \
        -validity 10000 \
        -storepass "$STORE_PASS" \
        -keypass "$KEY_PASS" \
        -dname "CN=${CN:-Huntix}, OU=${OU:-Huntix}, O=${O:-Huntix}, L=${L:-IT}, S=${S:-IT}, C=${C:-IT}"

    echo ">> Keystore $KEYSTORE_FILE generato (alias=$KEY_ALIAS)."
else
    echo ">> Keystore $KEYSTORE_FILE già presente."
fi

# ── Localizza gli strumenti Android (logica da build_app.sh) ──
if [ -z "${ANDROID_HOME:-}" ]; then
    for dir in "$HOME/Android/Sdk" /opt/android-sdk /usr/lib/android-sdk; do
        if [ -d "$dir" ]; then
            export ANDROID_HOME="$dir"
            break
        fi
    done
    if [ -z "${ANDROID_HOME:-}" ]; then
        echo "!! ANDROID_HOME non impostato e SDK non trovato nei path standard." >&2
        exit 1
    fi
fi

if [ ! -f "local.properties" ]; then
    echo "sdk.dir=$ANDROID_HOME" > local.properties
    echo ">> Creato local.properties (sdk.dir=$ANDROID_HOME)"
fi

# ── Genera app/google-services.json da ENV se mancante ──────
# Evita di usare un google-services.json di un progetto sbagliato.
# ENV richieste: FIREBASE_PROJECT_ID, FIREBASE_APP_ID, FIREBASE_API_KEY,
#                FIREBASE_SENDER_ID (project number)
if [ ! -f "app/google-services.json" ]; then
    if [ -n "${FIREBASE_PROJECT_ID:-}" ] && [ -n "${FIREBASE_APP_ID:-}" ] \
       && [ -n "${FIREBASE_API_KEY:-}" ] && [ -n "${FIREBASE_SENDER_ID:-}" ]; then
        echo ">> Genero app/google-services.json da ENV Firebase..."
        mkdir -p app
        cat > app/google-services.json <<JSON
{
  "project_info": {
    "project_number": "${FIREBASE_SENDER_ID}",
    "project_id": "${FIREBASE_PROJECT_ID}",
    "storage_bucket": "${FIREBASE_PROJECT_ID}.appspot.com"
  },
  "client": [
    {
      "client_info": {
        "mobilesdk_app_id": "${FIREBASE_APP_ID}",
        "android_client_info": { "package_name": "com.intelligame.huntix" }
      },
      "oauth_client": [
        {
          "client_id": "${WEB_CLIENT_ID}",
          "client_type": 3
        }
      ],
      "api_key": [ { "current_key": "${FIREBASE_API_KEY}" } ],
      "services": { "appinvite_service": { "other_platform_oauth_client": [] } }
    }
  ],
  "configuration_version": "1"
}
JSON
        echo ">> app/google-services.json creato."
    else
        echo "!! app/google-services.json ASSENTE. Scaricalo dalla Firebase Console"
        echo "   (Project Settings > app Android com.intelligame.huntix) e mettilo in app/."
        echo "   Oppure esporta FIREBASE_PROJECT_ID, FIREBASE_APP_ID, FIREBASE_API_KEY, FIREBASE_SENDER_ID."
        exit 1
    fi
else
    echo ">> app/google-services.json presente."
fi

# ── Forza sempre la current_key corretta (evita key bloccate) ──
if [ -f "app/google-services.json" ]; then
    if grep -q '"current_key"' app/google-services.json; then
        sed -i "s/\"current_key\": *\"[^\"]*\"/\"current_key\": \"${FIREBASE_API_KEY}\"/" app/google-services.json
        echo ">> Forzata current_key Firebase in app/google-services.json."
    else
        echo "!! current_key non trovata in app/google-services.json" >&2
        exit 1
    fi
fi

echo ">> ANDROID_HOME=$ANDROID_HOME"

BUILD_TOOLS=$(ls -d "$ANDROID_HOME/build-tools"/* 2>/dev/null | sort -V | tail -1)
ZIPALIGN="$BUILD_TOOLS/zipalign"
APKSIGNER="$BUILD_TOOLS/apksigner"

if [ ! -x "$APKSIGNER" ] || [ ! -x "$ZIPALIGN" ]; then
    echo "!! zipalign/apksigner non trovati in $BUILD_TOOLS" >&2
    exit 1
fi

# ════════════════════════════════════════════════════════════════
#  INTEGRAZIONE UNITY → AAR (facoltativa, prima dell'APK)
#  Chiede se serve creare/ricreare il file AAR Unity. Se sì:
#    1) export del gradle project da Unity (batchmode, licenza verificata sopra)
#    2) build :unityLibrary:assembleRelease (Il2Cpp) con Gradle 7.5.1
#    3) copia AAR + dipendenze Unity in app/libs/
#    4) wiring gradle: app dipende dagli AAR Unity, stub unityLibrary disattivato
#  Idempotente: se le fonti Unity sono invariate e l'AAR c'è già, non rifà
#  nulla. Forzare con FORCE_UNITY_AAR=1; saltare il prompt con
#  SKIP_UNITY_AAR=1 (usa lo stub unityLibrary se non c'è l'AAR).
# ════════════════════════════════════════════════════════════════
UNITY_PROJECT_DIR="$(dirname "$0")/unity-project"
UNITY_EXPORT_DIR="$(dirname "$0")/unity-export.gradle"
UNITY_AAR_DEST="$(dirname "$0")/app/libs"
UNITY_AAR_FILE="app/libs/unityLibrary-release.aar"
UNITY_GRADLE_HOME="$(dirname "$0")/unitylic/tools/gradle-7.5.1"

# Trova l'editor Unity (più recente in $HOME/Unity/Hub/Editor), o usa UNITY_EDITOR.
find_unity_editor() {
    if [ -n "${UNITY_EDITOR:-}" ] && [ -x "$UNITY_EDITOR" ]; then
        UNITY_EDITOR_BIN="$UNITY_EDITOR"
        return 0
    fi
    local cand
    cand=$(ls -d "$HOME/Unity/Hub/Editor"/*/Editor/Unity 2>/dev/null | sort -V | tail -1)
    if [ -n "${cand:-}" ] && [ -x "$cand" ]; then
        UNITY_EDITOR_BIN="$cand"
        return 0
    fi
    echo "!! Editor Unity non trovato (esporta UNITY_EDITOR=/path/to/Unity)." >&2
    return 1
}

# Assicura Gradle 7.5.1 (toolchain dell'export Unity, AGP 7.4.2). Idempotente.
ensure_gradle_7_5_1() {
    if [ -x "$UNITY_GRADLE_HOME/bin/gradle" ]; then
        GRADLE_UNITY="$UNITY_GRADLE_HOME/bin/gradle"
        return 0
    fi
    if [ -x "/opt/gradle/gradle-7.5.1/bin/gradle" ]; then
        GRADLE_UNITY="/opt/gradle/gradle-7.5.1/bin/gradle"
        return 0
    fi
    echo ">> Scarico Gradle 7.5.1 (toolchain dell'export Unity) in unitylic/tools/..."
    mkdir -p "$(dirname "$UNITY_GRADLE_HOME")"
    local zip_tmp="$UNITY_GRADLE_HOME.zip"
    curl -fsSL -o "$zip_tmp" "https://services.gradle.org/distributions/gradle-7.5.1-bin.zip" \
        || { echo "!! Download Gradle 7.5.1 fallito." >&2; return 1; }
    unzip -q "$zip_tmp" -d "$(dirname "$UNITY_GRADLE_HOME")" \
        || { echo "!! Estrazione Gradle 7.5.1 fallita." >&2; rm -f "$zip_tmp"; return 1; }
    rm -f "$zip_tmp"
    GRADLE_UNITY="$UNITY_GRADLE_HOME/bin/gradle"
    echo ">> Gradle 7.5.1 pronto: $GRADLE_UNITY"
}

# Fingerprint delle fonti Unity (Assets + ProjectSettings + Packages).
unity_sources_fingerprint() {
    if [ -d "$UNITY_PROJECT_DIR" ]; then
        find "$UNITY_PROJECT_DIR/Assets" "$UNITY_PROJECT_DIR/ProjectSettings" \
             "$UNITY_PROJECT_DIR/Packages" -type f -printf '%P %T@ %s\n' 2>/dev/null \
            | sort | md5sum | awk '{print $1}'
    else
        echo ""
    fi
}

# Attiva la modalità AAR Unity: app dipende dagli AAR in app/libs/.
enable_unity_aar_mode() {
    local F="app/build.gradle"
    if [ -f "$F" ]; then
        python3 - "$F" <<'PY' || { echo "!! [wiring] aggiornamento app/build.gradle fallito." >&2; return 1; }
import re, sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
s = re.sub(r"(?m)^\s*implementation project\(':unityLibrary'\)\s*$", "", s)
if "useLegacyPackaging" not in s:
    s = s.replace("    lint {\n",
        "    packaging {\n"
        "        // [build_release.sh] Unity AAR: .so non compressi (richiesto da Unity)\n"
        "        jniLibs {\n"
        "            useLegacyPackaging = true\n"
        "        }\n"
        "    }\n\n"
        "    lint {\n", 1)
marker = "    // \u2500\u2500 Unity AAR (hybrid integration) \u2500\u2500\n"
if "implementation files('libs/unityLibrary-release.aar')" not in s:
    add = (marker
           + "    implementation files('libs/unityLibrary-release.aar')\n"
           + "    implementation files('libs/unityandroidpermissions.aar')\n"
           + "    implementation files('libs/xrmanifest.androidlib-release.aar')\n")
    if marker in s:
        s = s.replace(marker, add, 1)
open(p, "w", encoding="utf-8").write(s)
PY
        echo ">> [wiring] app/build.gradle: dipende dagli AAR Unity."
    fi
    if [ -f "settings.gradle" ]; then
        sed -i "/^include ':unityLibrary'$/d" settings.gradle || { echo "!! [wiring] settings.gradle fallito." >&2; return 1; }
        echo ">> [wiring] settings.gradle: stub unityLibrary rimosso."
    fi
}

# Torna alla modalità stub unityLibrary (nessuna dipendenza da Unity).
disable_unity_aar_mode() {
    local F="app/build.gradle"
    if [ -f "$F" ]; then
        python3 - "$F" <<'PY' || { echo "!! [wiring] ripristino app/build.gradle fallito." >&2; return 1; }
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
for line in [
    "    implementation files('libs/unityLibrary-release.aar')\n",
    "    implementation files('libs/unityandroidpermissions.aar')\n",
    "    implementation files('libs/xrmanifest.androidlib-release.aar')\n",
]:
    s = s.replace(line, "")
marker = "    // \u2500\u2500 Unity AAR (hybrid integration) \u2500\u2500\n"
if "implementation project(':unityLibrary')" not in s and marker in s:
    s = s.replace(marker, marker + "    implementation project(':unityLibrary')\n", 1)
open(p, "w", encoding="utf-8").write(s)
PY
        echo ">> [wiring] app/build.gradle: torna allo stub unityLibrary."
    fi
    if [ -f "settings.gradle" ] && ! grep -q "^include ':unityLibrary'$" settings.gradle; then
        sed -i "s/^include ':app'$/include ':app'\ninclude ':unityLibrary'/" settings.gradle || { echo "!! [wiring] settings.gradle fallito." >&2; return 1; }
        echo ">> [wiring] settings.gradle: stub unityLibrary riattivato."
    fi
}

# Procedura completa di creazione AAR (export Unity + build Il2Cpp + copia + wiring).
build_unity_aar() {
    find_unity_editor || return 1

    echo ">> [Unity] Export del gradle project in $UNITY_EXPORT_DIR (può richiedere minuti)..."
    # Mandato §14: NON cancellare l'export. La vecchia riga `rm -rf` gettava
    # via la cache IL2CPP/Gradle a ogni modifica delle fonti Unity, facendo
    # ricompilare da zero (~40 min) anche per una minima modifica. Unity
    # sovrascrive i file generati e Gradle/IL2CPP rilevano da soli cosa è
    # cambiato: l'incrementale è la regola, la pulizia completa è un'eccezione
    # solo su richiesta esplicita o corruzione dimostrata.
    local JDKROOT="${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk-amd64}"
    local JDK_ARGS=""
    [ -d "$JDKROOT" ] && JDK_ARGS="-jdkRoot $JDKROOT"
    local SDK_ARGS=""
    [ -n "${ANDROID_HOME:-}" ] && [ -d "$ANDROID_HOME" ] && SDK_ARGS="-sdkRoot $ANDROID_HOME"
    echo ">> [Unity] Passata preliminare di import/compile (crea i .meta mancanti, evita CI flaky)..."
    "$UNITY_EDITOR_BIN" -batchmode -nographics -quit \
        -projectPath "$UNITY_PROJECT_DIR" \
        -logFile "$(dirname "$0")/unitylic/unity-import.log" || true
    "$UNITY_EDITOR_BIN" -batchmode -nographics -quit \
        -projectPath "$UNITY_PROJECT_DIR" \
        $SDK_ARGS $JDK_ARGS \
        -executeMethod Huntix.EditorTools.HuntixBuild.ExportAndroidGradleProject \
        -logFile "$(dirname "$0")/unitylic/unity-export.log" \
        || { echo "!! Export Unity fallito (log: unitylic/unity-export.log)." >&2; return 1; }
    if [ ! -d "$UNITY_EXPORT_DIR" ]; then
        echo "!! Export Unity non ha prodotto $UNITY_EXPORT_DIR." >&2
        return 1
    fi

    ensure_gradle_7_5_1 || return 1
    echo ">> [Gradle] :unityLibrary:assembleRelease (Il2Cpp: 20-40 min alla prima volta)..."
    ( cd "$UNITY_EXPORT_DIR" && "$GRADLE_UNITY" -Dorg.gradle.jvmargs="-Xmx6144M" :unityLibrary:assembleRelease :unityLibrary:xrmanifest.androidlib:assembleRelease --console=plain ) \
        || { echo "!! Build AAR Unity fallita." >&2; return 1; }

    mkdir -p "$UNITY_AAR_DEST"
    cp "$UNITY_EXPORT_DIR/unityLibrary/build/outputs/aar/"*release*.aar "$UNITY_AAR_DEST/" 2>/dev/null || true
    cp "$UNITY_EXPORT_DIR/unityLibrary/xrmanifest.androidlib/build/outputs/aar/"*release*.aar "$UNITY_AAR_DEST/" 2>/dev/null || true
    cp "$UNITY_EXPORT_DIR/unityLibrary/libs/"*.aar "$UNITY_AAR_DEST/" 2>/dev/null || true

    if [ ! -f "$UNITY_AAR_FILE" ]; then
        echo "!! AAR Unity non trovato dopo la build ($UNITY_AAR_FILE)." >&2
        return 1
    fi

    echo "$(unity_sources_fingerprint)" > "$UNITY_EXPORT_DIR/.huntix.fingerprint"
    enable_unity_aar_mode || return 1
    echo ">> AAR Unity aggiornato: $UNITY_AAR_FILE (+ dipendenze Unity in app/libs/)."
}

# ════════════════════════════════════════════════════════════════
#  FASE SRTM DOWNLOAD (altitudine offline per il DEM, a richiesta)
#  Scarica le celle SRTM3 locali per il bake DEM (niente rete a runtime).
#  Idempotente: se srtm/ e' gia' popolata salta senza chiedere; altrimenti
#  chiede come per l'aggiornamento mappa. Skip: SKIP_SRTM_DOWNLOAD=1
# ════════════════════════════════════════════════════════════════
ask_srtm_download() {
    if [ "${SKIP_SRTM_DOWNLOAD:-0}" = "1" ]; then
        echo ">> SKIP_SRTM_DOWNLOAD=1 — fase scaricamento celle SRTM saltata."
        return 0
    fi
    if [ ! -x "backend/preprocessing/srtm_download.sh" ]; then
        echo ">> srtm_download.sh non trovato — fase SRTM saltata."
        return 0
    fi
    local SRTM_LOCAL="${HUNTIX_SRTM_DIR:-backend/preprocessing/srtm}"
    if [ -d "$SRTM_LOCAL" ] && [ -n "$(ls -A "$SRTM_LOCAL" 2>/dev/null)" ]; then
        echo ">> SRTM locale gia' presente in $SRTM_LOCAL"
        echo "   ($(ls "$SRTM_LOCAL" | wc -l) celle): nessun download."
        return 0
    fi
    echo "============================================================"
    echo " Scaricamento celle SRTM (altitudine offline per il DEM)"
    echo "============================================================"
    printf "Il DEM locale ($SRTM_LOCAL) e' vuoto. Vuoi scaricarlo ora? [s/si = sì | invio = salta] > "
    local ANS
    read -r ANS
    case "${ANS:-}" in
        s|S|si|Si|SI|sì|sÌ|aggiorna|1|y|Y|yes)
            echo ">> Avvio scaricamento celle SRTM (Italia)..."
            ( cd backend/preprocessing && ./srtm_download.sh ) \
                || echo "!! SRTM download terminato con errori (la build prosegue; il DEM usera' la rete come fallback)."
            ;;
        *) echo ">> SRTM NON scaricato: il DEM usera' la rete come fallback." ;;
    esac
}

# ════════════════════════════════════════════════════════════════
#  FASE AGGIORNAMENTO MAPPA (facoltativa, interattiva)
#  Chiede se aggiornare le tile (Italia: tutta/regione/città — Mondo:
#  tutto/nazione) PRIMA della creazione AAR. Tutte le operazioni sono
#  IDEMPOTENTI: se la mappa è già a posto, non rifanno nulla.
#  Skip per build automatiche: SKIP_MAP_UPDATE=1
# ════════════════════════════════════════════════════════════════
ask_map_update() {
    if [ "${SKIP_MAP_UPDATE:-0}" = "1" ]; then
        echo ">> SKIP_MAP_UPDATE=1 — fase aggiornamento mappa saltata."
        return 0
    fi
    if [ ! -x "backend/preprocessing/aggiorna_mappa.sh" ]; then
        echo ">> aggiorna_mappa.sh non trovato — fase aggiornamento mappa saltata."
        return 0
    fi
    echo "============================================================"
    echo " Aggiornamento mappa (tile: altitudine, strade, vegetazione, POI)"
    echo "============================================================"
    printf "Vuoi aggiornare la mappa? [s/si/aggiorna = sì | invio = prosegui] > "
    read -r ANS
    case "${ANS:-}" in
        s|S|si|Si|SI|sì|sÌ|aggiorna|1|y|Y|yes)
            echo ">> Avvio aggiornamento mappa interattivo..."
            ( cd backend/preprocessing && ./aggiorna_mappa.sh )
            # Svuota la cache del tile server: helper condiviso idempotente
            # (lo stesso usato dai sottoscritti di aggiornamento). Onora la
            # porta di backend/.env se definita.
            local PORT
            PORT=$(grep '^PORT=' backend/.env 2>/dev/null | cut -d= -f2-) || true
            if [ -n "${PORT:-}" ]; then
                HUNTIX_TILES_CACHE_PORT="${PORT}" backend/preprocessing/cache_clear.sh
            else
                backend/preprocessing/cache_clear.sh
            fi
            ;;
        *) echo ">> Mappa NON aggiornata: proseguo con la build." ;;
    esac
}
ask_srtm_download
ask_map_update

# ── Prompt AAR (idempotente: niente lavoro se fonti invariate) ──
AAR_PRESENT=0
[ -f "$UNITY_AAR_FILE" ] && AAR_PRESENT=1
AAR_UP_TO_DATE=0
FP_AAR="$(unity_sources_fingerprint)"
if [ "$AAR_PRESENT" = "1" ] && [ -n "$FP_AAR" ] \
   && [ -f "$UNITY_EXPORT_DIR/.huntix.fingerprint" ] \
   && [ "$(cat "$UNITY_EXPORT_DIR/.huntix.fingerprint")" = "$FP_AAR" ]; then
    AAR_UP_TO_DATE=1
fi

BUILD_UNITY_AAR=""
if [ "${SKIP_UNITY_AAR:-0}" = "1" ]; then
    BUILD_UNITY_AAR="0"
    echo ">> SKIP_UNITY_AAR=1 — passo oltre senza creare AAR."
elif [ "${FORCE_UNITY_AAR:-0}" = "1" ] || [ "$AAR_UP_TO_DATE" != "1" ]; then
    BUILD_UNITY_AAR="1"
    echo ">> Fonti Unity modificate: ricreo AAR automaticamente."
else
    echo ">> AAR Unity già aggiornato (fonti invariate): nessuna ricreazione."
    BUILD_UNITY_AAR="0"
fi

if [ "$BUILD_UNITY_AAR" = "1" ]; then
    echo "============================================================"
    echo " Creazione AAR Unity (export + Il2Cpp + wiring)"
    echo "============================================================"
    build_unity_aar || { echo "!! Creazione AAR Unity fallita." >&2; exit 1; }
else
    if [ "$AAR_PRESENT" = "1" ]; then
        echo ">> Modalità AAR Unity attiva (AAR già presenti in app/libs/)."
        enable_unity_aar_mode || exit 1
    else
        echo ">> Modalità stub unityLibrary (nessun AAR Unity: APK contro gli stub)."
        disable_unity_aar_mode || exit 1
    fi
fi

# ════════════════════════════════════════════════════════════════
#  ULTRA LIGHT — artwork legacy 1x1 per la sola durata della build
# ════════════════════════════════════════════════════════════════
# PNG 1x1 trasparente generato con zlib+CRC corretti e verificato con
# `aapt2 compile --dir` (il vecchio base64 aveva l'IDAT con CRC sbagliato: `file`
# lo accettava ma AAPT2 rifiutava i file con "file failed to compile").
ULTRA_PNG_1X1="iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAAC0lEQVR4nGNgAAIAAAUAAXpeqz8AAAAASUVORK5CYII="
ULTRA_ART_DIR="huntix/src/main/res/drawable"
ULTRA_BACKUP=""
ULTRA_LIST=""
ULTRA_APK_BACKUP_FILE=""

# Ripristina gli originali. Idempotente: se non ci sono (gia' ripristinati,
# oppure ultra-light disattivato) non fa niente. Chiamato da trap EXIT/INT/TERM.
restore_creatura_art() {
    [ -n "$ULTRA_BACKUP" ] || return 0
    [ -d "$ULTRA_BACKUP" ] || { ULTRA_BACKUP=""; ULTRA_LIST=""; return 0; }
    if [ -f "$ULTRA_LIST" ]; then
        while IFS= read -r name; do
            [ -n "$name" ] || continue
            rm -f "$ULTRA_ART_DIR/$name"
            [ -f "$ULTRA_BACKUP/$name" ] && mv "$ULTRA_BACKUP/$name" "$ULTRA_ART_DIR/$name"
        done < "$ULTRA_LIST"
    fi
    rm -f "$ULTRA_LIST"
    rmdir "$ULTRA_BACKUP" 2>/dev/null || true
    ULTRA_BACKUP=""
    ULTRA_LIST=""
    echo ">> [ultra-light] Artwork creature legacy RIPRISTINATO (originali intatti)."
}
ultra_light_abort() { restore_creatura_art; exit 130; }

# In caso di build fallita, rimette l'APK buono anche nel percorso canonico
# (lo script inizia cancellando outputs/apk/release/*.apk).
ultra_light_on_exit() {
    local rc=$?
    restore_creatura_art
    if [ "$rc" -ne 0 ] && [ -n "${ULTRA_APK_BACKUP_FILE:-}" ] \
       && [ -f "$ULTRA_APK_BACKUP_FILE" ] \
       && [ ! -f "${SIGNED_APK:-app/build/outputs/apk/release/app-release-signed.apk}" ]; then
        cp -p "$ULTRA_APK_BACKUP_FILE" \
            "${SIGNED_APK:-app/build/outputs/apk/release/app-release-signed.apk}"
        echo ">> [ultra-light] Build fallita: APK buono RIPRISTINATO in ${SIGNED_APK:-app/build/outputs/apk/release/app-release-signed.apk}"
    fi
    return "$rc"
}
trap ultra_light_on_exit EXIT
trap ultra_light_abort INT TERM

# Sostituisce i PNG grandi con 1x1 tenendo gli stessi nomi, cosi' i riferimenti
# R.drawable.creatura_N compilano senza toccare una riga del codice legacy.
apply_ultra_light() {
    [ "$ULTRA_LIGHT" = "1" ] || return 0
    [ -d "$ULTRA_ART_DIR" ] || { echo "!! [ultra-light] $ULTRA_ART_DIR non trovata." >&2; return 1; }
    ULTRA_BACKUP="$(mktemp -d "${TMPDIR:-/tmp}/huntix-ultra-light.XXXXXX")"
    ULTRA_LIST="$ULTRA_BACKUP/.huntix-files.txt"
    : > "$ULTRA_LIST"

    # Controllo UNICO (non 303): il PNG deve avere CRC validi per aapt2.
    # Se e' rotto, meglio fallire in 1 secondo che dopo 5 minuti di AAR.
    local png_tmp="$ULTRA_BACKUP/.huntix-pixel.png"
    printf '%s' "$ULTRA_PNG_1X1" | base64 -d > "$png_tmp"
    if ! command -v python3 >/dev/null 2>&1; then
        echo "!! [ultra-light] python3 mancante: impossibile validare il PNG 1x1." >&2
        restore_creatura_art
        return 1
    fi
    if ! python3 - "$png_tmp" <<'PY'
import struct, sys, zlib
d = open(sys.argv[1], "rb").read()
assert d[:8] == b"\x89PNG\r\n\x1a\n", "firma PNG sbagliata"
i = 8
while i < len(d):
    n = struct.unpack(">I", d[i:i+4])[0]
    t = d[i+4:i+8]
    body = d[i+8:i+8+n]
    crc = struct.unpack(">I", d[i+8+n:i+12+n])[0]
    assert crc == zlib.crc32(t + body) & 0xffffffff, "CRC sbagliato: " + t.decode("latin1")
    i += 12 + n
assert i == len(d), "byte extra"
PY
    then
        echo "!! [ultra-light] PNG 1x1 non valido: annullo prima di toccare gli artwork." >&2
        restore_creatura_art
        return 1
    fi
    rm -f "$png_tmp"

    local n=0 f name
    for f in "$ULTRA_ART_DIR"/creatura_*.png; do
        [ -f "$f" ] || continue
        name="${f##*/}"
        mv "$f" "$ULTRA_BACKUP/$name"
        printf '%s' "$ULTRA_PNG_1X1" | base64 -d > "$f"
        printf '%s\n' "$name" >> "$ULTRA_LIST"
        n=$((n+1))
    done
    if [ "$n" -eq 0 ]; then
        echo "!! [ultra-light] Nessuna creatura_*.png in $ULTRA_ART_DIR: annullo." >&2
        restore_creatura_art
        return 1
    fi
    echo ">> [ultra-light] $n artwork creature -> PNG 1x1 (backup: $ULTRA_BACKUP)."
    echo ">> [ultra-light] Bestiario legacy vuoto in questo APK; uova/bridge/inventario intatti."
}

# ── Build APK (logica da build_app.sh) ─────────
chmod +x gradlew

# Passa le chiavi delle feature come -P al gradle.
# Priorità: ENV var > keystore.properties > default hardcoded in build.gradle.
# Così basta lanciare ./build_release.sh: le chiavi sono lette da keystore.properties,
# senza bisogno di esportare nessuna ENV.
GRADLE_ENV_PROPS=""
for pair in \
    "SENTRY_DSN:sentryDsn" \
    "ADMOB_APP_ID:admobAppId" \
    "ADMOB_BANNER_ID:admobBannerId" \
    "ADMOB_REWARDED_ID:admobRewardedId" \
    "ADMOB_INTERSTITUAL_ID:admobInterstitialId" \
    "ARCORE_API_KEY:arcoreApiKey" \
    "WEB_CLIENT_ID:webClientId" ; do
    env_name="${pair%%:*}"
    prop_name="${pair##*:}"
    if [ "$AUTH_MODE" = "keyless" ] && [ "$prop_name" = "arcoreApiKey" ]; then
        continue
    fi
    val=""
    if [ -n "${!env_name:-}" ]; then
        val="${!env_name}"
    elif [ -f "$PROPS_FILE" ]; then
        val=$(grep "^${prop_name}=" "$PROPS_FILE" 2>/dev/null | cut -d= -f2-) || true
    fi
    if [ -n "${val:-}" ]; then
        GRADLE_ENV_PROPS="$GRADLE_ENV_PROPS -P$prop_name=$val"
    fi
done

APK_DIR="app/build/outputs/apk/release"
# Ultra light: metti al sicuro l'APK firmato buono PRIMA della pulizia/output.
if [ "$ULTRA_LIGHT" = "1" ] && [ -f "$APK_DIR/app-release-signed.apk" ]; then
    ULTRA_APK_BACKUP_DIR="app/build/outputs/apk/backups"
    mkdir -p "$ULTRA_APK_BACKUP_DIR"
    ULTRA_TS="$(date +%Y%m%d-%H%M%S)"
    ULTRA_APK_BACKUP_FILE="$ULTRA_APK_BACKUP_DIR/app-release-signed.pre-ultralight-$ULTRA_TS.apk"
    cp -p "$APK_DIR/app-release-signed.apk" "$ULTRA_APK_BACKUP_FILE"
    echo ">> [ultra-light] APK precedente salvato: $ULTRA_APK_BACKUP_FILE"
fi
# Pulisci eventuali output di build precedenti (evita zipalign input==output)
rm -f "$APK_DIR"/*.apk

# Ultra light: gli artwork tornano originali anche se la build muore qui.
apply_ultra_light

echo ">> Building APK (assembleRelease)..."
./gradlew -Dorg.gradle.jvmargs="-Xmx6144M" assembleRelease -PkeystorePropsFile="$GRADLE_KEYSTORE_PROPS" $GRADLE_ENV_PROPS --console=auto
UNSIGNED_APK="${APK_DIR}/app-release-unsigned.apk"

if [ ! -f "$UNSIGNED_APK" ]; then
    echo "!! APK non trovato dopo la build." >&2
    exit 1
fi

# ── Allinea e firma (se gradle non l'ha già firmato) ───────
ALIGNED_APK="${APK_DIR}/app-release-aligned.apk"
SIGNED_APK="${APK_DIR}/app-release-signed.apk"

if "$APKSIGNER" verify "$UNSIGNED_APK" >/dev/null 2>&1; then
    # Prima si usciva qui: ora si prosegue fino all'installazione su device.
    echo ">> $UNSIGNED_APK è già firmato. Nessuna azione necessaria."
    SIGNED_APK="$UNSIGNED_APK"
else
    echo ">> Allineo con zipalign..."
    "$ZIPALIGN" -p 4 "$UNSIGNED_APK" "$ALIGNED_APK"

    echo ">> Firma con apksigner..."
    "$APKSIGNER" sign \
        --ks "$KEYSTORE_FILE" \
        --ks-key-alias "$KEY_ALIAS" \
        --ks-pass pass:"$STORE_PASS" \
        --key-pass pass:"$KEY_PASS" \
        --out "$SIGNED_APK" \
        "$ALIGNED_APK"

    echo ">> Verifica firma..."
    "$APKSIGNER" verify "$SIGNED_APK"
fi

echo ">> APK firmato: $SIGNED_APK ($(du -h "$SIGNED_APK" | cut -f1))"

# Ultra light: rimetti subito gli artwork originali (il trap resta come rete
# di sicurezza per eventuali errori nelle fasi seguenti).
restore_creatura_art

# Pulisci il file temporaneo keyless (se creato)
[ -n "${TMP_PROPS:-}" ] && rm -f "$TMP_PROPS"

# ════════════════════════════════════════════════════════════════
#  FASE BACKEND HUNTIX (Real Life)
#  Copiata/ispirata dalla logica di avvio backend di build_app.sh (aria),
#  ma ricondotta al backend PROPRIO di Huntix in `backend/`.
#  Crea il venv, installa le dipendenze e avvia uvicorn su PORT (5100).
# ════════════════════════════════════════════════════════════════
# ── Verifica/apre la porta nel firewall (ufw) ──────────────
# Il backend Real Life ascolta su PORT (default 5100). Se il firewall (ufw)
# è attivo e NON ha una regola per quella porta, né emulatore né dispositivi
# reali sulla LAN possono raggiungerla. Verifichiamo e, se serve, apriamo.
ensure_fw_port() {
    local PORT="$1"
    if ! command -v ufw >/dev/null 2>&1; then
        echo ">> ufw non presente: impossibile gestire il firewall (ignoro)."
        return 0
    fi
    if ! ufw status 2>/dev/null | grep -qi "Status: active"; then
        echo ">> ufw NON attivo: porta $PORT raggiungibile senza regole."
        return 0
    fi
    if ufw status 2>/dev/null | grep -qw "$PORT/tcp"; then
        echo ">> Firewall: porta $PORT/tcp già aperta. OK."
    else
        echo ">> Firewall: porta $PORT/tcp CHIUSA. Apro (ufw allow)..."
        ufw allow "$PORT/tcp" comment "Huntix Real Life backend (auto build_release.sh)" \
            && echo ">> Firewall: porta $PORT/tcp aperta." \
            || echo "!! Firewall: impossibile aprire $PORT/tcp (esegui lo script come root?)."
    fi
}

# ─────────────────────────────────────────────────────────────────────────
#  Dipendenze backend: check → install → activate (idempotente)
#  Garantisce che PostgreSQL (+DB huntix), Redis e (opzionale) Ollama siano
#  presenti e attivi. Se mancano, li installa e avvia. Così build_release.sh
#  è auto-sufficiente anche dopo un format/nuova macchina.
# ─────────────────────────────────────────────────────────────────────────
have_root() { [ "$(id -u)" -eq 0 ]; }

ensure_postgres() {
    echo ">> [dep] PostgreSQL..."
    if ! command -v psql >/dev/null 2>&1; then
        echo "   PostgreSQL assente — installo (apt-get)..."
        have_root || { echo "!! serve root per installare PostgreSQL"; return 1; }
        apt-get update -qq && apt-get install -y -qq postgresql postgresql-contrib
    fi
    # avvio servizio se non attivo
    if ! pg_isready -q 2>/dev/null; then
        echo "   Avvio PostgreSQL..."
        if command -v systemctl >/dev/null 2>&1; then
            systemctl enable postgresql >/dev/null 2>&1 || true
            systemctl start postgresql >/dev/null 2>&1 || service postgresql start >/dev/null 2>&1 || true
        else
            service postgresql start >/dev/null 2>&1 || true
        fi
        sleep 2
    fi
    pg_isready -q 2>/dev/null && echo "   PostgreSQL ATTIVO." || echo "!! PostgreSQL NON raggiungibile."
}

ensure_redis() {
    echo ">> [dep] Redis..."
    if ! command -v redis-server >/dev/null 2>&1; then
        echo "   Redis assente — installo (apt-get)..."
        have_root || { echo "!! serve root per installare Redis"; return 1; }
        apt-get update -qq && apt-get install -y -qq redis-server
    fi
    if ! redis-cli ping >/dev/null 2>&1; then
        echo "   Avvio Redis..."
        if command -v systemctl >/dev/null 2>&1; then
            systemctl enable redis-server >/dev/null 2>&1 || true
            systemctl start redis-server >/dev/null 2>&1 || service redis-server start >/dev/null 2>&1 || true
        fi
        # fallback: daemonize diretto
        redis-cli ping >/dev/null 2>&1 || redis-server --daemonize yes >/dev/null 2>&1 || true
        sleep 1
    fi
    redis-cli ping >/dev/null 2>&1 && echo "   Redis ATTIVO." || echo "!! Redis NON raggiungibile."
}

ensure_ollama() {
    # Opzionale: condiviso con aria. Se non presente, il backend usa i provider cloud.
    echo ">> [dep] Ollama (opzionale)..."
    if [ -n "${OLLAMA_BASE:-}" ] && curl -s -o /dev/null -m 3 "$OLLAMA_BASE"; then
        echo "   Ollama già raggiungibile (${OLLAMA_BASE})."
        return 0
    fi
    if command -v ollama >/dev/null 2>&1; then
        if ! curl -s -o /dev/null -m 3 "http://localhost:11434"; then
            echo "   Avvio Ollama..."
            (ollama serve >/tmp/ollama.log 2>&1 &) || true
            sleep 2
        fi
        echo "   Ollama gestito (modelli locali opzionali)."
    else
        echo "   Ollama non installato — skip (il backend userà i provider cloud)."
    fi
}

# Esegue psql come utente admin postgres (root via su, altrimenti sudo).
pg_exec() {
    local sql="$1"
    if [ "$(id -u)" -eq 0 ]; then
        su postgres -c "psql -tAc $(printf '%q' "$sql")"
    else
        sudo -u postgres psql -tAc "$sql"
    fi
}
pg_createdb() {
    local owner="$1" db="$2"
    if [ "$(id -u)" -eq 0 ]; then
        su postgres -c "createdb -O '$owner' '$db'"
    else
        sudo -u postgres createdb -O "$owner" "$db"
    fi
}

# Crea ruolo + database Postgres se non esistono, coerenti con DATABASE_URL.
ensure_pg_database() {
    local URL="$1"
    [ -z "$URL" ] && return 0
    # parse postgresql://user:pass@host:port/db
    local rest="${URL#postgresql://}"
    local user="${rest%%:*}"
    rest="${rest#*:}"; local pass="${rest%%@*}"
    rest="${rest#*@}"; local host="${rest%%:*}"
    rest="${rest#*:}"; local port="${rest%%/*}"
    local db="${rest#*/}"
    echo ">> [dep] Database Postgres '$db' (utente '$user')..."
    if ! pg_isready -q 2>/dev/null; then echo "!! Postgres non attivo: impossibile creare il DB."; return 1; fi
    if pg_exec "SELECT 1 FROM pg_roles WHERE rolname='$user'" | grep -q 1; then
        echo "   Ruolo '$user' già esistente."
    else
        if [ "$(id -u)" -eq 0 ]; then
            su postgres -c "psql -c \"CREATE ROLE $user LOGIN PASSWORD '$pass';\""
        else
            sudo -u postgres psql -c "CREATE ROLE $user LOGIN PASSWORD '$pass';"
        fi
        echo "   Ruolo '$user' creato."
    fi
    if pg_exec "SELECT 1 FROM pg_database WHERE datname='$db'" | grep -q 1; then
        echo "   Database '$db' già esistente."
    else
        pg_createdb "$user" "$db"
        echo "   Database '$db' creato (owner '$user')."
    fi
}

# Prepara backend/.env se mancante: da ENV (HUNTIX_DOTENV) o da .env.example.
ensure_backend_env() {
    if [ -f .env ]; then echo ">> [dep] backend/.env presente."; return 0; fi
    echo ">> [dep] backend/.env assente — tento di ricrearlo..."
    if [ -n "${HUNTIX_DOTENV:-}" ]; then
        printf '%s\n' "$HUNTIX_DOTENV" > .env
        echo "   .env creato da ENV HUNTIX_DOTENV."
    elif [ -f .env.example ]; then
        cp .env.example .env
        echo "   .env creato da .env.example (controlla le chiavi!)."
    else
        # template minimo: il backend PARTE ma i provider cloud senza chiavi falliranno.
        cat > .env <<'EOF'
DATABASE_URL=postgresql://chatai:chatai_secret@localhost:5432/huntix
REDIS_URL=redis://:f436958355c2375ee687c7d6ebe79c13b1fc978dd02f9ef5@localhost:6379/1
JWT_SECRET=changeme_genera_un_secret_random
PORT=5100
CHAT_PROVIDER=groq
GROQ_API_KEY=
GEMINI_API_KEY=
OLLAMA_BASE=http://localhost:11434
FORCE_LOCAL_FIRST=0
ENSEMBLE_ENABLED=1
EOF
        echo "!! .env di DEFAULT creato (SENZA API key): imposta le chiavi o esporta HUNTIX_DOTENV."
    fi
}

start_huntix_backend() {
    echo "============================================================"
    echo " Backend Huntix (Real Life) — setup & avvio"
    echo "============================================================"
    local BDIR="backend"
    if [ ! -d "$BDIR" ]; then
        echo "!! Backend dir '$BDIR' non trovata, salto la fase backend."; return 0
    fi

    # ── 1) Dipendenze di sistema (installa/avvia se mancano) ──
    ensure_postgres
    ensure_redis
    ensure_ollama

    cd "$BDIR"

    # ── 2) .env (ricrea da ENV/.example se assente) ──
    ensure_backend_env

    # ── 3) Database Postgres coerente con DATABASE_URL ──
    local DB_URL
    DB_URL=$(grep '^DATABASE_URL=' .env 2>/dev/null | cut -d= -f2-)
    ensure_pg_database "$DB_URL"

    # ── 4) venv + dipendenze Python ──
    if [ ! -d venv ]; then
        echo ">> Creo venv backend..."
        python3 -m venv venv
    fi
    if [ -f requirements.txt ]; then
        echo ">> pip install -r requirements.txt ..."
        ./venv/bin/pip install --upgrade pip >/dev/null 2>&1 || true
        ./venv/bin/pip install -r requirements.txt 2>&1 | tail -8
    fi

    local PORT
    PORT=$(grep '^PORT=' .env 2>/dev/null | cut -d= -f2-) || true
    PORT="${PORT:-5100}"

    # ── 5) Firewall ──
    ensure_fw_port "$PORT"

    # ── 6) Avvio/riavvio backend SEMPRE (idempotente e coerente) ──
    # Il backend va riavviato AD OGNI build: altrimenti potrebbe restare
    # attivo con codice vecchio (es. modifiche a city_realtime.py/chat) e la
    # pipeline non sarebbe davvero idempotente "dall'inizio alla fine".
    # `start_backend.sh` fa pkill sulla porta $PORT e rilancia uvicorn con il
    # codice CORRENTE; qui sotto si attende che risponda (ping tile server).
    local TILES_URL="http://localhost:$PORT/api/tiles/ping"
    local i
    echo ">> Riavvio backend huntix su porta $PORT (sempre, per non girare mai con codice vecchio)..."
    HUNTIX_BACKEND_PORT="$PORT" ./start_backend.sh >/dev/null 2>&1 &
    for i in $(seq 1 15); do
        sleep 2
        if curl -s -o /dev/null -m 3 -w "%{http_code}" "$TILES_URL" 2>/dev/null | grep -q 200; then
            echo ">> Backend huntix ATTIVO (tile server OK) su http://localhost:$PORT"
            cd ..
            return 0
        fi
    done
    echo "!! Backend non raggiungibile; controlla /tmp/huntix_backend.log"
    cd ..
}
start_huntix_backend || echo "!! Fase backend terminata con errori (vedi /tmp/huntix_backend.log)."

# ════════════════════════════════════════════════════════════════
#  INSTALLAZIONE SU DEVICE (--ultra-light / --install)
# ════════════════════════════════════════════════════════════════
install_on_device() {
    [ "$HUNTIX_INSTALL" = "1" ] || return 0
    if [ "${SKIP_INSTALL:-0}" = "1" ]; then
        echo ">> SKIP_INSTALL=1 — installazione su device saltata."
        return 0
    fi
    if ! command -v adb >/dev/null 2>&1; then
        echo "!! adb non trovato: APK pronto ma NON installato."
        echo "   Installa a mano: adb install -r $SIGNED_APK"
        return 0
    fi

    local ADB=(adb) target="${HUNTIX_ADB_TARGET:-}"
    if [ -z "$target" ]; then
        # Senza target esplicito scegliamo il primo device con stato 'device'.
        target=$("${ADB[@]}" devices 2>/dev/null | awk 'NR>1 && $2=="device" {print $1; exit}')
    fi
    if [ -z "$target" ]; then
        echo "!! Nessun device Android connesso: APK pronto ma NON installato."
        echo "   Collega il device (o avvia l'emulatore) e poi: adb install -r $SIGNED_APK"
        return 0
    fi
    ADB+=( -s "$target" )

    echo ">> Installazione su device $target (APK: $(du -h "$SIGNED_APK" | cut -f1))..."
    "${ADB[@]}" install -r "$SIGNED_APK" \
        && echo ">> Installazione completata: com.intelligame.huntix" \
        || { echo "!! Installazione fallita. Prova: adb install -r $SIGNED_APK" >&2; return 1; }
}
install_on_device || echo "!! Fase installazione con errori (APK comunque pronto: $SIGNED_APK)."
