#!/usr/bin/env bash
#
# build-unreal.sh — Compila, firma e installa l'APK Android di Huntix (Unreal)
#
# Adattamento di build_release.sh alla pipeline Unreal Engine 5.4:
#   - niente AAR/licenza Unity, niente ultra-light: il contenuto e' cotto
#     e incorporato nell'APK (bPackageDataInsideApk=True);
#   - toolchain Android condivisa (SDK/NDK/JDK) e UAT BuildCookRun;
#   - stessa firma di release (keystore.properties + huntix-release.keystore);
#   - stesso backend tile server su porta 5100 (avvio se non risponde);
#   - stessa installazione finale su device con adb.
#
# Uso:
#   ./build-unreal.sh                  # interattivo: default Shipping release + Development debug
#                                      # (invio = entrambi; "n" = solo release)
#   ./build-unreal.sh --auto           # build completa senza prompt, nessuna installazione
#   ./build-unreal.sh --install        # build completa + installazione su device
#   ./build-unreal.sh --package        # solo stage+package (contenuti gia' cotti)
#   ./build-unreal.sh --build          # solo rebuild C++ + package (contenuti gia' cotti)
#   ./build-unreal.sh --no-build       # cook incrementale + package (niente C++)
#   ./build-unreal.sh --development    # SOLO Development (disattiva il default "entrambi")
#   ./build-unreal.sh --shipping       # SOLO Shipping (disattiva il default "entrambi")
#   ./build-unreal.sh --both           # genera entrambi i deliverable (Shipping + Development)
#   ./build-unreal.sh --debug-sign     # lascia la firma debug di UAT
#   ./build-unreal.sh --skip-backend   # non avvia/verifica il tile server
#   ./build-unreal.sh --skip-install   # non installa anche con --auto/--install
#   ./build-unreal.sh --app            # dopo l'APK standalone aggiorna l'app
#                                      # integrata (jniLibs/assets) e lancia
#                                      # ./gradlew app:assembleRelease
#
# ENV utili:
#   UE_ENGINE_DIR=/opt/unreal-engine/estrazione
#   ANDROID_HOME=/root/Android/Sdk  NDKROOT=...  JAVA_HOME=...
#   HUNTIX_CONFIG=Shipping|Development
#   HUNTIX_ARCHIVE_DIR=/root/huntix-builds/android-dev
#   HUNTIX_ADB_TARGET=<serial>  HUNTIX_RESTART_BACKEND=1
#   HUNTIX_APP_BUILD=1  SKIP_BACKEND=1  SKIP_INSTALL=1
#   HUNTIX_MIN_FREE_GB=8         soglia: sotto parte la pulizia profonda
#   HUNTIX_CRITICAL_FREE_GB=2    sotto questa soglia la build si interrompe
#   HUNTIX_KEEP_BUILD_LOGS=5     quanti log di build conservare
#   HUNTIX_DEEP_CLEAN=1          pulizia profonda opt-in (forza una ricompilazione)
#   HUNTIX_CLEAN_GRADLE_CACHE=1  rimuove SOLO ~/.gradle/caches/build-cache-1
#                                (mai modules-2/wrapper: le dipendenze restano)
#   HUNTIX_PUBLIC_APK_DIR=/var/www/huntix.it/apk  cartella pubblica dove vengono
#                                copiati gli APK a build riuscita
#
# Output:
#   unreal/Binaries/Android/Huntix-arm64.apk          (APK di UAT)
#   unreal/Binaries/Android/Huntix-arm64-signed.apk   (firma release, app standalone)
#   app/build/outputs/apk/release/app-release.apk    (con --app: app completa)
#   <HUNTIX_ARCHIVE_DIR>/Huntix-arm64.apk             (solo APK standalone del motore)
#   /var/www/huntix.it/apk/huntix.apk               (copia pubblica, release)
#   /var/www/huntix.it/apk/debug.apk                (copia pubblica, Development)
#
set -euo pipefail

cd "$(dirname "$0")"
ROOT_DIR="$PWD"
UNREAL_DIR="$ROOT_DIR/unreal"
PROJECT_FILE="$UNREAL_DIR/Huntix.uproject"
MAP="/Game/Huntix/Maps/HuntixStadium"

# ── Flag CLI + scelta interattiva della modalita' ───────────────
MODE="full"
BUILD_MODE_EXPLICIT=0
CONFIG_EXPLICIT=0
HUNTIX_INSTALL="${HUNTIX_INSTALL:-0}"
SIGN_MODE="release"
SKIP_BACKEND="${SKIP_BACKEND:-0}"
APP_BUILD="${HUNTIX_APP_BUILD:-0}"
BOTH="${HUNTIX_BOTH:-0}"
[ -n "${HUNTIX_INSTALL+x}" ] && BUILD_MODE_EXPLICIT=1
[ "${SKIP_INSTALL:-0}" = "1" ] && BUILD_MODE_EXPLICIT=1
CONFIG="${HUNTIX_CONFIG:-Shipping}"
[ -n "${HUNTIX_CONFIG:-}" ] && CONFIG_EXPLICIT=1

for arg in "$@"; do
    case "$arg" in
        --auto)         BUILD_MODE_EXPLICIT=1 ;;
        --install)      HUNTIX_INSTALL=1; BUILD_MODE_EXPLICIT=1 ;;
        --skip-install) HUNTIX_INSTALL=0; BUILD_MODE_EXPLICIT=1 ;;
        --package)      MODE="package"; BUILD_MODE_EXPLICIT=1 ;;
        --build)        MODE="buildonly"; BUILD_MODE_EXPLICIT=1 ;;
        --no-build)     MODE="cook"; BUILD_MODE_EXPLICIT=1 ;;
        --shipping)     CONFIG="Shipping"; CONFIG_EXPLICIT=1 ;;
        --development)  CONFIG="Development"; CONFIG_EXPLICIT=1 ;;
        --debug-sign)   SIGN_MODE="debug" ;;
        --skip-backend) SKIP_BACKEND=1 ;;
        --app)          APP_BUILD=1 ;;
        --both)         BOTH=1; APP_BUILD=1 ;;
        --menu)         BUILD_MODE_EXPLICIT=0 ;;
        *) echo ">> [args] argomento ignorato: $arg" ;;
    esac
done

# Di default si compilano sempre entrambi i deliverable (release + debug).
# Solo un --shipping/--development esplicito limita la build a una config.
if [ "$CONFIG_EXPLICIT" = "0" ] && [ "$BOTH" = "0" ] && [ "${HUNTIX_BOTH_RUNNING:-0}" != "1" ]; then
    BOTH=1
fi

# Nessun argomento: menu interattivo (se tty) oppure build automatica (se non-tty).
# Default: entrambi gli APK integrati (Shipping release + Development debug).
if [ $# -eq 0 ] && [ "${HUNTIX_BOTH:-0}" != "1" ] && [ "${HUNTIX_BOTH_RUNNING:-0}" != "1" ]; then
    APP_BUILD=1
    BOTH=1
    if [ -t 0 ]; then
        echo "============================================================"
        echo " Build APK Unreal (Huntix) - installazione completa predefinita"
        echo "   1) build completa + installazione su device [default]"
        echo "   2) build completa, solo APK"
        echo "   3) veloce: package (contenuti gia' cotti), solo APK"
        echo "============================================================"
        printf "Scelta [1/2/3, invio=1]: "
        MODE_RAW=""
        read -r MODE_RAW || true
        case "$(printf '%s' "$MODE_RAW" | tr '[:upper:]' '[:lower:]')" in
            2|solo|"solo apk")
                MODE="full"; HUNTIX_INSTALL=0
                echo ">> Scelta: BUILD COMPLETA, solo APK."
                ;;
            3|veloce|package|fast)
                MODE="package"; HUNTIX_INSTALL=1
                echo ">> Scelta: PACKAGE VELOCE + installazione."
                ;;
            *)
                MODE="full"; HUNTIX_INSTALL=1
                echo ">> Scelta: BUILD COMPLETA + installazione."
                ;;
        esac
        printf "Compilare anche l'APK debug (Development)? [invio = sì | n = solo release] > "
        DEBUG_RAW=""
        read -r DEBUG_RAW || true
        case "$(printf '%s' "$DEBUG_RAW" | tr '[:upper:]' '[:lower:]')" in
            n|no|nò|solo|release)
                BOTH=0
                CONFIG="Shipping"
                echo ">> Scelta: solo Shipping release (normale)."
                ;;
            *)
                BOTH=1
                echo ">> Scelta: Shipping release + Development debug."
                ;;
        esac
        BUILD_MODE_EXPLICIT=1
    else
        BUILD_MODE_EXPLICIT=1
        HUNTIX_INSTALL=1
        BOTH=1
        echo ">> Nessun argomento (non interattivo): installazione completa di entrambi gli APK integrati (release + debug)."
    fi
fi

# ── Pulizia sicura dello spazio disco ──────────────────────────
# Obiettivo: non far mai riempire l'HD durante le build, SENZA toccare cio'
# che serve alla compilazione. Regole:
#   - MAI toccati: ~/.gradle/caches/modules-2, ~/.gradle/wrapper, le cache di
#     Gradle necessarie, l'installazione Unreal e la binary dell'editor Linux
#     (unreal/Binaries/Linux/HuntixEditor, indispensabile al cook).
#   - Sempre rimossi (rigenerabili): staging di package, log di build vecchi,
#     crash, scratch temporaneo degli APK interrotti.
#   - La pulizia "profonda" (Intermediate, output Android, app-build: forza una
#     ricompilazione) NON e' automatica: parte SOLO con HUNTIX_DEEP_CLEAN=1, per
#     non perdere mai lo stato incrementale ne' rifare tutto da zero.
#   - Sotto HUNTIX_MIN_FREE_GB si avvisa (senza toccare nulla di necessario);
#     sotto HUNTIX_CRITICAL_FREE_GB la build si ferma con errore chiaro.
#   - La cache di build Gradle (caches/build-cache-1) e' rigenerabile ma viene
#     rimossa SOLO con HUNTIX_CLEAN_GRADLE_CACHE=1 (le dipendenze non si toccano).
HUNTIX_MIN_FREE_GB="${HUNTIX_MIN_FREE_GB:-8}"
HUNTIX_CRITICAL_FREE_GB="${HUNTIX_CRITICAL_FREE_GB:-2}"
HUNTIX_KEEP_BUILD_LOGS="${HUNTIX_KEEP_BUILD_LOGS:-5}"

free_mb() {
    local m
    m="$(df -Pk "$ROOT_DIR" 2>/dev/null | awk 'NR==2 {print int($4/1024)}')"
    echo "${m:-0}"
}

fmt_gb() {
    awk -v m="${1:-0}" 'BEGIN {printf "%.1f", m/1024}'
}

remove_path() {
    # rm idempotente e non-fatale (sicuro con set -e).
    local p="$1"
    [ -e "$p" ] || return 0
    local sz
    sz="$(du -sh "$p" 2>/dev/null | cut -f1)"
    if [ -d "$p" ]; then
        rm -rf -- "$p" 2>/dev/null || true
    else
        rm -f -- "$p" 2>/dev/null || true
    fi
    if [ ! -e "$p" ]; then
        echo "   - liberati ${sz:-?}: ${p#"$ROOT_DIR"/}"
    fi
}

cleanup_old_logs() {
    # Tiene gli ultimi N log di build, elimina i piu' vecchi.
    local keep="$HUNTIX_KEEP_BUILD_LOGS"
    local n=0 f
    for f in $(ls -1t "$ROOT_DIR"/log/build-unreal-*.log 2>/dev/null || true); do
        n=$((n + 1))
        if [ "$n" -gt "$keep" ]; then remove_path "$f"; fi
    done
}

deep_clean() {
    # $1=keep_apk: 1 = NON tocca Binaries/Android (contiene l'APK appena
    #                prodotto; usato a fine build). In ogni caso Binaries/Linux
    #                (editor per il cook) non viene MAI rimosso.
    local keep_apk="${1:-0}"
    remove_path "$UNREAL_DIR/Intermediate"
    remove_path "$UNREAL_DIR/Saved/StagedBuilds"
    if [ "$keep_apk" != "1" ]; then
        remove_path "$UNREAL_DIR/Binaries/Android"
    fi
    # app/build: conserva outputs/ (i due APK deliverable)
    local sub
    for sub in intermediates tmp generated .transforms; do
        remove_path "$ROOT_DIR/app/build/$sub"
    done
}

cleanup_space() {
    local phase="${1:-pre}"
    local min_mb=$(( ${HUNTIX_MIN_FREE_GB%.*} * 1024 ))
    local crit_mb=$(( ${HUNTIX_CRITICAL_FREE_GB%.*} * 1024 ))
    local before_mb after_mb
    before_mb="$(free_mb)"

    echo "============================================================"
    echo " Pulizia spazio ($phase): $(fmt_gb "$before_mb") GB liberi (soglia $HUNTIX_MIN_FREE_GB GB)"
    echo "============================================================"

    # Livello 1 — sempre sicuro: log vecchi, staging, crash, scratch APK.
    cleanup_old_logs
    remove_path "$UNREAL_DIR/Saved/StagedBuilds"
    remove_path "$UNREAL_DIR/Saved/Crashes"
    find "$UNREAL_DIR/Saved" -maxdepth 1 -type f -name 'AutoScreenshot*.png' \
        -delete 2>/dev/null || true
    find "${TMPDIR:-/tmp/opencode}" -maxdepth 1 -type d \
        -name 'huntix-apk-keep.*' -mmin +60 -exec rm -rf {} + 2>/dev/null || true

    # Cache di build Gradle: rigenerabile, ma opt-in esplicito. Le dipendenze
    # (modules-2) e il wrapper restano sempre intatti.
    if [ "${HUNTIX_CLEAN_GRADLE_CACHE:-0}" = "1" ]; then
        remove_path "${GRADLE_USER_HOME:-$HOME/.gradle}/caches/build-cache-1"
    fi

    after_mb="$(free_mb)"
    if [ "${HUNTIX_DEEP_CLEAN:-0}" = "1" ]; then
        # Opt-in esplicito: libera spazio extra ma forza una ricompilazione.
        echo ">> HUNTIX_DEEP_CLEAN=1: pulizia profonda (forza rebuild al prossimo giro); Saved/Cooked, Binaries/Linux, Gradle e APK preservati."
        if [ "$phase" = "post" ]; then
            deep_clean 1
        else
            deep_clean 0
        fi
        after_mb="$(free_mb)"
    elif [ "$after_mb" -lt "$min_mb" ]; then
        # Non tocchiamo Intermediate/app-build/Gradle: perderemmo lo stato
        # incrementale e dovremmo ricompilare tutto da zero.
        echo ">> ATTENZIONE: liberi $(fmt_gb "$after_mb") GB < soglia $HUNTIX_MIN_FREE_GB GB."
        echo "   Non tocco Intermediate/app-build/Gradle per non forzare un rebuild completo."
        echo "   Se serve spazio: HUNTIX_DEEP_CLEAN=1 (forza rebuild) oppure libera a mano."
    fi

    echo ">> Spazio libero dopo pulizia ($phase): $(fmt_gb "$after_mb") GB."

    if [ "$after_mb" -lt "$crit_mb" ]; then
        echo "!! Spazio insufficiente ($(fmt_gb "$after_mb") GB < $HUNTIX_CRITICAL_FREE_GB GB): build interrotta per non riempire il disco." >&2
        echo "   Libera spazio a mano e riprova (es. rm -rf ~/.gradle/caches/build-cache-1)." >&2
        exit 1
    fi
}

cleanup_space pre

ask_srtm_download() {
    if [ "${SKIP_SRTM_DOWNLOAD:-0}" = "1" ]; then
        echo ">> SKIP_SRTM_DOWNLOAD=1 — fase scaricamento celle SRTM saltata."
        return 0
    fi
    if [ ! -x "$ROOT_DIR/backend/preprocessing/srtm_download.sh" ]; then
        echo ">> srtm_download.sh non trovato — fase SRTM saltata."
        return 0
    fi
    local SRTM_LOCAL="${HUNTIX_SRTM_DIR:-$ROOT_DIR/backend/preprocessing/srtm}"
    if [ -d "$SRTM_LOCAL" ] && [ -n "$(ls -A "$SRTM_LOCAL" 2>/dev/null)" ]; then
        echo ">> SRTM locale gia' presente ($SRTM_LOCAL, $(ls "$SRTM_LOCAL" | wc -l) celle): nessun download."
        return 0
    fi
    echo "============================================================"
    echo " Scaricamento celle SRTM (altitudine offline per il DEM)"
    echo "============================================================"
    printf "Il DEM locale e' vuoto. Vuoi scaricarlo ora? [s = sì | invio = salta] > "
    local ANS=""
    read -r ANS || true
    case "${ANS:-}" in
        s|S|si|Si|SI|y|Y|yes|1)
            echo ">> Avvio scaricamento celle SRTM (Italia)..."
            ( cd "$ROOT_DIR/backend/preprocessing" && ./srtm_download.sh ) \
                || echo "!! SRTM download terminato con errori (la build prosegue; il DEM usera' la rete come fallback)."
            ;;
        *) echo ">> SRTM NON scaricato: il DEM usera' la rete come fallback." ;;
    esac
}

ask_map_update() {
    if [ "${SKIP_MAP_UPDATE:-0}" = "1" ]; then
        echo ">> SKIP_MAP_UPDATE=1 — fase aggiornamento mappa saltata."
        return 0
    fi
    if [ ! -x "$ROOT_DIR/backend/preprocessing/aggiorna_mappa.sh" ]; then
        echo ">> aggiorna_mappa.sh non trovato — fase aggiornamento mappa saltata."
        return 0
    fi
    echo "============================================================"
    echo " Aggiornamento mappa (tile: altitudine, strade, vegetazione, POI)"
    echo "============================================================"
    printf "Vuoi aggiornare la mappa (strade/POI/tile)? [s = sì | invio = prosegui] > "
    local ANS=""
    read -r ANS || true
    case "${ANS:-}" in
        s|S|si|Si|SI|sì|aggiorna|1|y|Y|yes)
            echo ">> Avvio aggiornamento mappa interattivo..."
            ( cd "$ROOT_DIR/backend/preprocessing" && ./aggiorna_mappa.sh )
            local PORT
            PORT=$(grep '^PORT=' "$ROOT_DIR/backend/.env" 2>/dev/null | cut -d= -f2-) || true
            if [ -n "${PORT:-}" ]; then
                HUNTIX_TILES_CACHE_PORT="${PORT}" "$ROOT_DIR/backend/preprocessing/cache_clear.sh" || true
            else
                "$ROOT_DIR/backend/preprocessing/cache_clear.sh" || true
            fi
            ;;
        *) echo ">> Mappa NON aggiornata: proseguo con la build." ;;
    esac
}

# Copia l'APK deliverable nell'area pubblica: release -> huntix.apk,
# Development -> debug.apk. Non blocca la build se la copia non e' possibile.
PUBLIC_APK_DIR="${HUNTIX_PUBLIC_APK_DIR:-/var/www/huntix.it/apk}"
publish_apk() {
    local src="$1" config="$2" name dest
    if [ "$config" = "Development" ]; then
        name="debug.apk"
    else
        name="huntix.apk"
    fi
    if [ ! -f "$src" ]; then
        echo "!! Copia pubblica saltata: $src non trovato." >&2
        return 0
    fi
    if ! mkdir -p "$PUBLIC_APK_DIR" 2>/dev/null; then
        echo "!! Impossibile creare $PUBLIC_APK_DIR: copia pubblica saltata." >&2
        return 0
    fi
    dest="$PUBLIC_APK_DIR/$name"
    cp -f "$src" "$dest"
    echo ">> Copiato in $dest"
}

# --both: genera sempre entrambi i deliverable (Shipping + Development).
# Riesegue questo script due volte (Shipping poi Development), poi esce.
# Il secondo pass usa --build (rebuild C++ + package, riusando il cook fatto dal
# primo pass): NON basta --package, che salta la compilazione e lascerebbe in
# piedi il vecchio binario Development (era il bug del binario stantio).
if [ "$BOTH" = "1" ] && [ "${HUNTIX_BOTH_RUNNING:-0}" != "1" ]; then
    export HUNTIX_BOTH_RUNNING=1
    # Domande opzionali una sola volta (prima dei due pass).
    if [ -t 0 ]; then
        ask_srtm_download
        ask_map_update
        # I figli non devono richiedere di nuovo.
        export SKIP_SRTM_DOWNLOAD=1
        export SKIP_MAP_UPDATE=1
    fi
    SELF_SCRIPT="$ROOT_DIR/build-unreal.sh"
    # Il backend viene gestito una sola volta dal processo parent.
    # I child devono usare le impostazioni gia' verificate, senza SKIP_BACKEND.
    COMMON_ARGS=(--app)
    [ "$MODE" = "package" ] && COMMON_ARGS+=(--package)
    [ "$MODE" = "cook" ] && COMMON_ARGS+=(--no-build)
    [ "$HUNTIX_INSTALL" = "0" ] && COMMON_ARGS+=(--skip-install)
    [ "$HUNTIX_INSTALL" = "1" ] && COMMON_ARGS+=(--install)
    [ "$SIGN_MODE" = "debug" ] && COMMON_ARGS+=(--debug-sign)
    echo "============================================================"
    echo " Build ENTRAMBI i deliverable (Shipping + Development)"
    echo "============================================================"
    bash "$SELF_SCRIPT" --shipping "${COMMON_ARGS[@]}"
    # Secondo pass: Development. Il contenuto e' gia' cotto dal primo pass,
    # quindi salta il cook ma RICOMPILA sempre il motore per la config
    # Development (--build = -build -skipcook).
    SECOND_COMMON=(--app --build)
    [ "$HUNTIX_INSTALL" = "0" ] && SECOND_COMMON+=(--skip-install)
    [ "$HUNTIX_INSTALL" = "1" ] && SECOND_COMMON+=(--install)
    [ "$SIGN_MODE" = "debug" ] && SECOND_COMMON+=(--debug-sign)
    bash "$SELF_SCRIPT" --development "${SECOND_COMMON[@]}"
    echo ">> Entrambi i deliverable pronti in $ROOT_DIR/app/build/outputs/apk/release/"
    ls -lh "$ROOT_DIR/app/build/outputs/apk/release/"Huntix-app-*.apk 2>/dev/null || true
    # Copia entrambi i deliverable nell'area pubblica.
    publish_apk "$ROOT_DIR/app/build/outputs/apk/release/Huntix-app-release.apk" Shipping
    publish_apk "$ROOT_DIR/app/build/outputs/apk/release/Huntix-app-development.apk" Development
    exit 0
fi

if [ "$BUILD_MODE_EXPLICIT" = "0" ]; then
    if [ -t 0 ]; then
        echo "============================================================"
        echo " Build APK Unreal (Huntix)"
        echo "   1) build completa + installazione"
        echo "   2) build completa, solo APK"
        echo "   3) veloce: solo package (contenuti gia' cotti) + installazione"
        echo "============================================================"
        printf "Scelta [1/2/3, invio=1]: "
        MODE_RAW=""
        read -r MODE_RAW || true
        case "$(printf '%s' "$MODE_RAW" | tr '[:upper:]' '[:lower:]')" in
            2|solo|"solo apk"|build|no|n)
                MODE="full"; HUNTIX_INSTALL=0
                echo ">> Scelta: BUILD COMPLETA (nessuna installazione)."
                ;;
            3|veloce|package|fast)
                MODE="package"; HUNTIX_INSTALL=1
                echo ">> Scelta: PACKAGE VELOCE + installazione."
                ;;
            *)
                MODE="full"; HUNTIX_INSTALL=1
                echo ">> Scelta: BUILD COMPLETA + installazione."
                ;;
        esac
    else
        echo ">> Stdin non interattivo: build completa con installazione su device se presente."
        echo "   HUNTIX_INSTALL=1 è il default; usa --skip-install per installazione esclusivamente via APK."
    fi
fi

[ "${SKIP_INSTALL:-0}" = "1" ] && HUNTIX_INSTALL=0

# ── Permessi di esecuzione (self-heal, idempotente) ──────────────
ensure_exec() {
    local f="$1"
    [ -f "$f" ] || return 0
    if [ ! -x "$f" ]; then
        chmod +x "$f" 2>/dev/null && echo ">> permesso di esecuzione aggiunto: $f"
    fi
}
ensure_exec build-unreal.sh
ensure_exec backend/start_backend.sh

# ── Toolchain Unreal / Android ──────────────────────────────────
UE_ENGINE_DIR="${UE_ENGINE_DIR:-/opt/unreal-engine/estrazione}"
RUNUAT="$UE_ENGINE_DIR/Engine/Build/BatchFiles/RunUAT.sh"
if [ ! -x "$RUNUAT" ]; then
    echo "!! RunUAT.sh non trovato in $UE_ENGINE_DIR." >&2
    echo "   Imposta UE_ENGINE_DIR al percorso dell'installazione Unreal." >&2
    exit 1
fi
if [ ! -f "$PROJECT_FILE" ]; then
    echo "!! Progetto non trovato: $PROJECT_FILE" >&2
    exit 1
fi

if [ -z "${ANDROID_HOME:-}" ]; then
    for dir in /root/Android/Sdk "$HOME/Android/Sdk" /home/unreal/Android/Sdk \
               /opt/android-sdk /usr/lib/android-sdk; do
        if [ -d "$dir" ]; then
            export ANDROID_HOME="$dir"
            break
        fi
    done
fi
if [ -z "${ANDROID_HOME:-}" ] || [ ! -d "$ANDROID_HOME" ]; then
    echo "!! ANDROID_HOME non impostato e SDK Android non trovato." >&2
    exit 1
fi

NDKROOT="${NDKROOT:-$ANDROID_HOME/ndk/25.1.8937393}"
if [ ! -d "$NDKROOT" ]; then
    NDKROOT="$(ls -d "$ANDROID_HOME"/ndk/* 2>/dev/null | sort -V | tail -1)"
fi
if [ -z "${NDKROOT:-}" ] || [ ! -d "$NDKROOT" ]; then
    echo "!! NDK Android non trovato in $ANDROID_HOME/ndk." >&2
    exit 1
fi

JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk-amd64}"
if [ ! -x "$JAVA_HOME/bin/java" ]; then
    echo "!! JDK 17 non trovato in $JAVA_HOME." >&2
    exit 1
fi

export ANDROID_HOME NDKROOT JAVA_HOME
export PATH="$JAVA_HOME/bin:$ANDROID_HOME/platform-tools:$PATH"

BUILD_TOOLS="$(ls -d "$ANDROID_HOME"/build-tools/* 2>/dev/null | sort -V | tail -1)"
ZIPALIGN="$BUILD_TOOLS/zipalign"
APKSIGNER="$BUILD_TOOLS/apksigner"
ADB="$ANDROID_HOME/platform-tools/adb"

echo ">> Unreal: $UE_ENGINE_DIR"
echo ">> Android: SDK=$ANDROID_HOME NDK=$NDKROOT"
echo ">> Java: $JAVA_HOME"
echo ">> Config: $CONFIG, modalita': $MODE, firma: $SIGN_MODE"

# ── Keystore di release (riuso di huntix-release.keystore) ──────
KEYSTORE_FILE="$ROOT_DIR/huntix-release.keystore"
PROPS_FILE="$ROOT_DIR/keystore.properties"
STORE_PASS=""; KEY_ALIAS=""; KEY_PASS=""

if [ "$SIGN_MODE" = "release" ]; then
    if [ ! -f "$PROPS_FILE" ]; then
        echo ">> $PROPS_FILE assente: lo genero (firma)."
        cat > "$PROPS_FILE" <<PROPS
# Generato automaticamente da build-unreal.sh (solo firma).
storeFile=huntix-release.keystore
storePassword=huntix123
keyAlias=huntix
keyPassword=huntix123
PROPS
    fi
    STORE_FILE_VAL="$(grep '^storeFile=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)"
    STORE_PASS="$(grep '^storePassword=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)"
    KEY_ALIAS="$(grep '^keyAlias=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)"
    KEY_PASS="$(grep '^keyPassword=' "$PROPS_FILE" 2>/dev/null | cut -d= -f2-)"
    [ -n "$STORE_FILE_VAL" ] && KEYSTORE_FILE="$ROOT_DIR/$STORE_FILE_VAL"
    STORE_PASS="${STORE_PASS:-huntix123}"
    KEY_ALIAS="${KEY_ALIAS:-huntix}"
    KEY_PASS="${KEY_PASS:-huntix123}"

    if [ ! -f "$KEYSTORE_FILE" ]; then
        echo ">> Keystore $KEYSTORE_FILE assente: lo genero..."
        keytool -genkeypair -v \
            -keystore "$KEYSTORE_FILE" \
            -alias "$KEY_ALIAS" -keyalg RSA -keysize 2048 -validity 10000 \
            -storepass "$STORE_PASS" -keypass "$KEY_PASS" \
            -dname "CN=Huntix, OU=Huntix, O=Huntix, L=IT, S=IT, C=IT"
        echo ">> Keystore generato (alias=$KEY_ALIAS)."
    else
        echo ">> Keystore release: $KEYSTORE_FILE"
    fi
fi

# ── Aggiornamento mappa/SRTM (facoltativo, interattivo) ─────────
# (nei sub-run --both è già stato chiesto/esportato SKIP_*=1)
if [ "${HUNTIX_BOTH_RUNNING:-0}" != "1" ]; then
    if [ -t 0 ]; then
        ask_srtm_download
        ask_map_update
    fi
fi

# ── Avvio / verifica del backend tile server ────────────────────
ensure_public_backend_reachability() {
    local PUBLIC_BASE="http://82.165.218.56:5100"
    local PUBLIC_PING="$PUBLIC_BASE/api/tiles/ping"
    local PUBLIC_HTTP
    PUBLIC_HTTP="$(curl -sS -o /dev/null -m 5 -w "%{http_code}" "$PUBLIC_PING" 2>/dev/null || true)"
    if [ "$PUBLIC_HTTP" = "200" ]; then
        echo ">> Backend pubblico raggiungibile: $PUBLIC_BASE"
    else
        echo "!! Backend pubblico NON raggiungibile ($PUBLIC_HTTP): la città Android potrebbe restare vuota finché 5100/TCP non risponde sull'IP pubblico." >&2
    fi
}

ensure_fw_port() {
    local PORT="$1"
    command -v ufw >/dev/null 2>&1 || return 0
    ufw status 2>/dev/null | grep -qi "Status: active" || return 0
    if ufw status 2>/dev/null | grep -qw "$PORT/tcp"; then
        echo ">> Firewall: porta $PORT/tcp gia' aperta."
    else
        echo ">> Firewall: apro la porta $PORT/tcp..."
        ufw allow "$PORT/tcp" comment "Huntix Real Life backend (auto build-unreal.sh)" >/dev/null 2>&1 || true
    fi
}

start_huntix_backend() {
    [ "$SKIP_BACKEND" = "1" ] && { echo ">> Backend: saltato (SKIP_BACKEND=1)."; return 0; }
    local BDIR="$ROOT_DIR/backend"
    if [ ! -d "$BDIR" ] || [ ! -f "$BDIR/start_backend.sh" ]; then
        echo ">> Backend assente: salto (l'APK usera' il server gia' configurato)."
        return 0
    fi
    local PORT
    PORT="$(grep '^PORT=' "$BDIR/.env" 2>/dev/null | cut -d= -f2-)" || true
    PORT="${PORT:-5100}"
    ensure_fw_port "$PORT"
    local PING="http://127.0.0.1:$PORT/api/tiles/ping"

    if [ "${HUNTIX_RESTART_BACKEND:-0}" != "1" ] && \
       curl -s -o /dev/null -m 3 -w "%{http_code}" "$PING" 2>/dev/null | grep -q 200; then
        echo ">> Backend tile server gia' attivo su :$PORT."
        ensure_public_backend_reachability
        return 0
    fi

    if [ ! -x "$BDIR/venv/bin/python3" ]; then
        echo ">> Creo venv backend e installo le dipendenze..."
        python3 -m venv "$BDIR/venv"
        "$BDIR/venv/bin/pip" install --upgrade pip >/dev/null 2>&1 || true
        "$BDIR/venv/bin/pip" install -r "$BDIR/requirements.txt" 2>&1 | tail -5 || return 0
    fi

    echo ">> Avvio backend tile server su :$PORT..."
    ( cd "$BDIR" && HUNTIX_BACKEND_PORT="$PORT" ./start_backend.sh >/dev/null 2>&1 & )
    local i
    for i in $(seq 1 15); do
        sleep 2
        if curl -s -o /dev/null -m 3 -w "%{http_code}" "$PING" 2>/dev/null | grep -q 200; then
            echo ">> Backend ATTIVO su http://localhost:$PORT (tile server OK)."
            ensure_public_backend_reachability
            return 0
        fi
    done
    echo "!! Backend non raggiungibile (log /tmp/huntix_backend.log)." >&2
    return 0
}
start_huntix_backend

# ── Rigenerazione materiali Unreal (condizionale, automatica) ─────
# Rigenera M_Huntix* solo quando lo script materiale o i suoi dati sorgente
# sono piu' recenti degli asset, oppure M_HuntixTerrain manca. Non usa prompt.
# Il commandlet gira come utente 'unreal' e i percorsi vengono resa scrivibili
# prima dell'esecuzione, inclusa la creazione iniziale della directory.
ensure_unreal_materials() {
    local SCRIPT_MAT="$UNREAL_DIR/Tools/make_huntix_materials.py"
    local MAT_DIR="$UNREAL_DIR/Content/Huntix/Materials"
    local TERRAINS="$MAT_DIR/M_HuntixTerrain.uasset"

    if [ "$MODE" != "full" ] && [ "$MODE" != "cook" ]; then
        return 0
    fi

    [ -f "$SCRIPT_MAT" ] || return 0

    local NEED=0
    if [ ! -f "$TERRAINS" ]; then
        NEED=1
    elif find "$UNREAL_DIR/Tools" "$UNREAL_DIR/Content/DowntownKit/Textures" -maxdepth 3 \
            -type f -newer "$TERRAINS" 2>/dev/null | grep -q .; then
        NEED=1
    fi

    if [ "$NEED" -ne 1 ]; then
        echo ">> Materiali Unreal: nessuna rigenerazione necessaria."
        return 0
    fi

    echo ">> Materiali Unreal: rigenerazione condizionale richiesta..."

    if [ "$(id -u)" -eq 0 ] && id unreal >/dev/null 2>&1; then
        mkdir -p "$MAT_DIR" "$UNREAL_DIR/Saved"
        chown -R unreal:unreal "$MAT_DIR" "$UNREAL_DIR/Saved" 2>/dev/null || true
        find "$MAT_DIR" -type d -exec chmod u+rwx,g+rwx,o+rx {} + 2>/dev/null || true
        find "$MAT_DIR" -type f -exec chmod u+rw,g+rw,o+r {} + 2>/dev/null || true

        local EDITOR_CMD="$UE_ENGINE_DIR/Engine/Binaries/Linux/UnrealEditor-Cmd"
        if [ -x "$EDITOR_CMD" ]; then
            echo "   - eseguo il rigeneratore come utente unreal"
            runuser -u unreal --preserve-environment -- env \
                HOME=/home/unreal "$EDITOR_CMD" "$PROJECT_FILE" \
                -run=pythonscript -script="$SCRIPT_MAT" -nullrhi || {
                echo "!! Rigenerazione materiali Unreal fallita; la build procede senza ricreare gli asset." >&2
                return 0
            }
        else
            echo "!! UnrealEditor-Cmd non trovato; salto la rigenerazione materiali." >&2
        fi
    else
        echo "!! Esecuzione non-root o utente unreal assente; rigenerazione materiali saltata." >&2
    fi
}
ensure_unreal_materials

# ── Build / cook / package con UAT ──────────────────────────────
ARCHIVE_DIR="${HUNTIX_ARCHIVE_DIR:-/root/huntix-builds/android-dev}"
mkdir -p "$ARCHIVE_DIR"
# UAT gira come utente 'unreal' ma ARCHIVE_DIR viene creato da root: senza
# questo chown la fase -archive fallisce con "Permission denied" (caso reale
# quando la cartella di archivio viene ricreata).
if [ "$(id -u)" -eq 0 ] && id unreal >/dev/null 2>&1; then
    chown -R unreal:unreal "$ARCHIVE_DIR" 2>/dev/null || true
fi
# Texture format Android: il target generico "Android" cuoce DXT/desktop e
# sul device Mali (SupportsBCTextureFormats=false) le texture restano senza
# mip -> "contains no miplevels (Format: 0)" e mondo nero. UAT seleziona il
# formato con -cookflavor=ASTC (NON con -targetplatform, che non esiste).
# Override con HUNTIX_COOKFLAVOR=Multi|ETC2|DXT se serve.
COOK_FLAVOR="${HUNTIX_COOKFLAVOR:-ASTC}"
COOK_PLATFORM="Android_$COOK_FLAVOR"
if [ "$MODE" = "package" ] && [ ! -d "$UNREAL_DIR/Saved/Cooked/$COOK_PLATFORM" ] && [ ! -d "$UNREAL_DIR/Saved/Cooked/Android" ]; then
    echo ">> Nessun contenuto cotto disponibile: passo a cook incrementale."
    MODE="cook"
fi
if [ "$MODE" = "buildonly" ] && [ ! -d "$UNREAL_DIR/Saved/Cooked/$COOK_PLATFORM" ] && [ ! -d "$UNREAL_DIR/Saved/Cooked/Android" ]; then
    echo ">> Nessun contenuto cotto disponibile: passo a build+cook completo."
    MODE="full"
fi
LOG_DIR="${HUNTIX_LOG_DIR:-$ROOT_DIR/log}"
mkdir -p "$LOG_DIR" 2>/dev/null || LOG_DIR="/tmp"
LOG="$LOG_DIR/build-unreal-$(date +%Y%m%d-%H%M%S).log"

UAT_ARGS=(BuildCookRun "-project=$PROJECT_FILE" -platform=Android "-cookflavor=$COOK_FLAVOR" "-clientconfig=$CONFIG")
case "$MODE" in
    full)    UAT_ARGS+=(-build -cook) ;;
    cook)    UAT_ARGS+=(-cook) ;;
    buildonly) echo ">> Modalita' build: ricompilo il motore e riuso i contenuti gia' cotti."
             UAT_ARGS+=(-build -skipcook) ;;
    package) echo ">> Modalita' package: uso i contenuti gia' cotti."
             UAT_ARGS+=(-skipcook) ;;
esac
UAT_ARGS+=(-stage -package -archive "-archivedirectory=$ARCHIVE_DIR"
           "-map=$MAP" -nop4 -utf8output -nocompileeditor -unattended)

# UAT non deve girare come root: se serve, usa l'utente 'unreal'.
if [ "$(id -u)" -eq 0 ] && id unreal >/dev/null 2>&1; then
    RUN_CMD=(runuser -u unreal --preserve-environment -- env HOME=/home/unreal)
else
    RUN_CMD=(env)
fi

echo "============================================================"
echo " UAT BuildCookRun ($MODE, $CONFIG)"
echo " Log: $LOG"
echo "============================================================"
BUILD_START_EPOCH="$(date +%s)"
set +e
"${RUN_CMD[@]}" "$RUNUAT" "${UAT_ARGS[@]}" 2>&1 | tee "$LOG"
UAT_STATUS="${PIPESTATUS[0]}"
set -e
if [ "$UAT_STATUS" -ne 0 ]; then
    echo "!! Build/cook/package fallito (exit $UAT_STATUS). Vedi $LOG" >&2
    exit "$UAT_STATUS"
fi

# UAT cambia il nome dell'APK base in base alla configurazione
# (es. Huntix-arm64.apk per Development, Huntix-Android-Shipping-arm64.apk
# per Shipping). Seleziona l'APK base piu' recente prodotto da questa build,
# ignorando copie firmate/allineate e l'APK accessorio AFS.
SRC_APK="$(find "$UNREAL_DIR/Binaries/Android" -maxdepth 1 -type f \
    -name 'Huntix*arm64*.apk' ! -name '*-signed.apk' ! -name '*-aligned.apk' \
    -newermt "@$BUILD_START_EPOCH" -printf '%T@ %p\n' 2>/dev/null \
    | sort -nr | head -1 | cut -d' ' -f2-)"
if [ -z "$SRC_APK" ]; then
    SRC_APK="$(find "$UNREAL_DIR/Binaries/Android" -maxdepth 1 -type f \
        -name 'Huntix*arm64*.apk' ! -name '*-signed.apk' ! -name '*-aligned.apk' \
        -printf '%T@ %p\n' 2>/dev/null | sort -nr | head -1 | cut -d' ' -f2-)"
fi
if [ -z "$SRC_APK" ] || [ ! -f "$SRC_APK" ]; then
    echo "!! APK base non trovato in $UNREAL_DIR/Binaries/Android" >&2
    exit 1
fi
echo ">> APK base selezionato: $SRC_APK ($(du -h "$SRC_APK" | cut -f1))"

# ── Controlli di sanita' sull'APK ───────────────────────────────
UNZIP_LIST="$(unzip -l "$SRC_APK" 2>/dev/null || true)"
if ! printf '%s\n' "$UNZIP_LIST" | grep -q "lib/arm64-v8a/libUnreal.so"; then
    echo "!! libUnreal.so assente nell'APK: build non valida." >&2
    exit 1
fi
if [ -f "$PROJECT_FILE" ] && grep -q '^bPackageDataInsideApk=True' "$UNREAL_DIR/Config/DefaultEngine.ini" 2>/dev/null; then
    if ! printf '%s\n' "$UNZIP_LIST" | grep -qE ' assets/'; then
        echo "!! bPackageDataInsideApk=True ma l'APK non contiene assets/: verifica il cook." >&2
        exit 1
    fi
fi

# ── Firma release (zipalign + apksigner) ────────────────────────
SIGNED_APK="$SRC_APK"
if [ "$SIGN_MODE" = "release" ]; then
    if [ ! -x "$ZIPALIGN" ] || [ ! -x "$APKSIGNER" ]; then
        echo "!! zipalign/apksigner non trovati in $BUILD_TOOLS." >&2
        exit 1
    fi
    ALIGNED_APK="$UNREAL_DIR/Binaries/Android/Huntix-arm64-aligned.apk"
    SIGNED_APK="$UNREAL_DIR/Binaries/Android/Huntix-arm64-signed.apk"
    rm -f "$ALIGNED_APK" "$SIGNED_APK"
    echo ">> Allineo e firmo con $KEYSTORE_FILE (alias $KEY_ALIAS)..."
    "$ZIPALIGN" -p -f 4 "$SRC_APK" "$ALIGNED_APK"
    "$APKSIGNER" sign \
        --ks "$KEYSTORE_FILE" \
        --ks-key-alias "$KEY_ALIAS" \
        --ks-pass pass:"$STORE_PASS" \
        --key-pass pass:"$KEY_PASS" \
        --out "$SIGNED_APK" \
        "$ALIGNED_APK"
    "$APKSIGNER" verify "$SIGNED_APK" >/dev/null
    rm -f "$ALIGNED_APK"
    echo ">> Firma release verificata."
else
    echo ">> Firma debug UAT mantenuta (--debug-sign)."
fi

# Copia firmata nell'archivio (sovrascrive quella debug di UAT).
cp -f "$SIGNED_APK" "$ARCHIVE_DIR/Huntix-arm64.apk"
if [ "$(id -u)" -eq 0 ] && id unreal >/dev/null 2>&1; then
    chown unreal:unreal "$SIGNED_APK" "$ARCHIVE_DIR/Huntix-arm64.apk" 2>/dev/null || true
fi
echo ">> APK: $SIGNED_APK ($(du -h "$SIGNED_APK" | cut -f1))"
echo ">> Archivio: $ARCHIVE_DIR/Huntix-arm64.apk"
echo ">> SHA-256: $(sha256sum "$SIGNED_APK" | cut -d' ' -f1)"

# ── App Android integrata (opzionale, --app) ────────────────────
# L'app completa (Home, profilo, inventario, AR) ospita il motore Unreal
# dentro di se': gli artefatti cotti vengono estratti dall'APK standalone e
# copiati nei punti che gradle impacchetta (jniLibs + assets). Un solo
# comando produce quindi entrambi gli APK con lo stesso contenuto Unreal.
if [ "$APP_BUILD" = "1" ]; then
    JNI_DIR="$ROOT_DIR/app/src/main/jniLibs/arm64-v8a"
    ASSETS_DIR="$ROOT_DIR/app/src/main/assets"
    mkdir -p "$JNI_DIR" "$ASSETS_DIR"
    echo ">> Estraggo gli artefatti Unreal dall'APK standalone..."
    # Nota: la lista va catturata una volta sola; unzip puo' uscire con codice
    # diverso da 0 (warning su APK allineati/firmati) e con pipefail farebbe
    # fallire il test di presenza anche quando l'entry esiste.
    APK_ENTRIES="$(unzip -Z1 "$SIGNED_APK" 2>/dev/null || true)"
    copy_entry() {
        local entry="$1" dest="$2" tmp="${2}.tmp.$$"
        if ! printf '%s\n' "$APK_ENTRIES" | grep -qx "$entry"; then
            echo ">> Nota: $entry assente nell'APK, mantengo quello gia' presente."
            return 0
        fi
        if unzip -p "$SIGNED_APK" "$entry" > "$tmp" 2>/dev/null && [ -s "$tmp" ]; then
            mv -f "$tmp" "$dest"
            echo ">> Estratto $entry"
        else
            rm -f "$tmp"
            echo ">> Nota: estrazione di $entry fallita, mantengo quello gia' presente."
        fi
    }
    for lib in libUnreal.so libhwcpipe.so libpsoservice.so; do
        copy_entry "lib/arm64-v8a/$lib" "$JNI_DIR/$lib"
    done
    for asset in main.obb.png UECommandLine.txt; do
        copy_entry "assets/$asset" "$ASSETS_DIR/$asset"
    done
    if [ ! -s "$JNI_DIR/libUnreal.so" ]; then
        echo "!! libUnreal.so non estratta dall'APK: build app annullata." >&2
        exit 1
    fi

    # Gradle assembleRelease puo' pulire la cartella release: preserva l'altro
    # deliverable (Shipping/Development) cosi' alla fine restano entrambi.
    OUT_DIR="$ROOT_DIR/app/build/outputs/apk/release"
    DELIVERABLE_BACKUP="$(mktemp -d "${TMPDIR:-/tmp/opencode}/huntix-apk-keep.XXXXXX")"
    for keep in Huntix-app-release.apk Huntix-app-development.apk; do
        if [ -f "$OUT_DIR/$keep" ]; then
            cp -f "$OUT_DIR/$keep" "$DELIVERABLE_BACKUP/$keep"
        fi
    done

    echo ">> App integrata: ./gradlew app:assembleRelease (puo' richiedere 10+ min)..."
    ./gradlew --console=auto app:assembleRelease \
        -PkeystorePropsFile="$PROPS_FILE" \
        -Dorg.gradle.jvmargs="-Xmx6144M"
    # Gradle firma gia' l'APK di release con signingConfig: il nome cambia tra
    # le versioni di AGP (app-release.apk vs app-release-signed.apk), quindi
    # accettiamo entrambi invece di fallire dopo aver buildato tutto.
    APP_APK="$ROOT_DIR/app/build/outputs/apk/release/app-release-signed.apk"
    if [ ! -f "$APP_APK" ]; then
        APP_APK="$ROOT_DIR/app/build/outputs/apk/release/app-release.apk"
    fi
    if [ ! -f "$APP_APK" ]; then
        echo "!! APK app integrata non trovato: $ROOT_DIR/app/build/outputs/apk/release/" >&2
        exit 1
    fi
    # Deliverable: nella cartella release devono restare solo i due APK
    # dell'app completa (Shipping e Development), con nomi fissi.
    case "$CONFIG" in
        Development) DELIVERABLE="$OUT_DIR/Huntix-app-development.apk" ;;
        *)           DELIVERABLE="$OUT_DIR/Huntix-app-release.apk" ;;
    esac
    cp -f "$APP_APK" "$DELIVERABLE"
    # Ripristina l'altro deliverable preservato prima del clean di Gradle.
    for keep in Huntix-app-release.apk Huntix-app-development.apk; do
        if [ ! -f "$OUT_DIR/$keep" ] && [ -f "$DELIVERABLE_BACKUP/$keep" ]; then
            cp -f "$DELIVERABLE_BACKUP/$keep" "$OUT_DIR/$keep"
            echo ">> Ripristinato deliverable esistente: $keep"
        fi
    done
    rm -rf "$DELIVERABLE_BACKUP"
    find "$OUT_DIR" -maxdepth 1 -type f -name '*.apk' \
        ! -name 'Huntix-app-release.apk' ! -name 'Huntix-app-development.apk' -delete
    find "$OUT_DIR" -maxdepth 1 -type f -name 'output-metadata.json' -delete
    SIGNED_APK="$DELIVERABLE"
    echo ">> APK app integrata ($CONFIG): $DELIVERABLE ($(du -h "$DELIVERABLE" | cut -f1))"
fi

# ── Installazione su device ─────────────────────────────────────
install_on_device() {
    [ "$HUNTIX_INSTALL" = "1" ] || return 0
    if [ "${SKIP_INSTALL:-0}" = "1" ]; then
        echo ">> SKIP_INSTALL=1: installazione saltata."
        return 0
    fi
    if [ ! -x "$ADB" ]; then
        echo "!! adb non trovato in $ADB: APK pronto ma NON installato." >&2
        return 0
    fi
    local target="${HUNTIX_ADB_TARGET:-}"
    if [ -z "$target" ]; then
        target="$("$ADB" devices 2>/dev/null | awk 'NR>1 && $2=="device" {print $1; exit}')"
    fi
    if [ -z "$target" ]; then
        echo "!! Nessun device Android connesso: APK pronto ma NON installato."
        echo "   Collega il device e ripeti: adb install -r \"$SIGNED_APK\""
        return 0
    fi
    echo ">> Installazione su device $target..."
    local pkg="com.YourCompany.Huntix"
    [ "$APP_BUILD" = "1" ] && pkg="com.intelligame.huntix"
    if ! "$ADB" -s "$target" install -r "$SIGNED_APK"; then
        echo "!! Installazione fallita." >&2
        echo "   Se sul device c'e' una build con firma diversa:" >&2
        echo "     adb -s $target uninstall $pkg" >&2
        echo "     adb -s $target install \"$SIGNED_APK\"" >&2
        return 1
    fi
    echo ">> Installazione completata ($pkg)."
}
install_on_device || echo "!! Fase installazione con errori (APK comunque pronto)."

# Pulizia di fine build: libera staging e artefatti rigenerabili se serve,
# senza toccare Gradle, Binaries/Linux (editor) ne' gli APK deliverable.
cleanup_space post

# Copia il deliverable nella cartella pubblica (huntix.apk / debug.apk).
if [ "$APP_BUILD" = "1" ]; then
    if [ "$CONFIG" = "Development" ]; then
        PUBLIC_APK="$ROOT_DIR/app/build/outputs/apk/release/Huntix-app-development.apk"
    else
        PUBLIC_APK="$ROOT_DIR/app/build/outputs/apk/release/Huntix-app-release.apk"
    fi
else
    PUBLIC_APK="$SIGNED_APK"
fi
publish_apk "$PUBLIC_APK" "$CONFIG"

echo "============================================================"
echo " Fatto: $SIGNED_APK"
echo " Spazio libero: $(fmt_gb "$(free_mb)") GB"
echo "============================================================"
