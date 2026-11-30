#!/usr/bin/env bash
#
# build_all.sh — un solo codebase, tutti i target disponibili.
#
#   ./build_all.sh            # android + webgl
#   ./build_all.sh android    # solo APK firmato
#   ./build_all.sh webgl      # solo sito WebGL
#
# Artefatti (generati, gitignorati):
#   build/android/app-release-signed.apk
#   build/webgl/index.html
#
# I target girano in sequenza: una sola build alla volta per non contendersi
# Editor, licenza Unity e cache. Nessuna cartella di cache/Gradle viene pulita
# (Mandato §14): se le fonti non cambiano, i build seguenti riusano il già fatto.
#
set -euo pipefail

cd "$(dirname "$0")"
TARGET="${1:-all}"

case "$TARGET" in
    android|webgl|all) ;;
    *) echo "Uso: $0 [android|webgl|all]" >&2; exit 2 ;;
esac

# Guardia anti-build sovrapposte (serve anche quando si lanciano due terminali).
# ATTENZIONE: build_release.sh avvia il backend in background (uvicorn). Se il
# figlio eredita il fd 9, il lock resta preso per sempre dal demone anche dopo
# la fine della build. Il fd viene quindi chiuso nei figli (vedi run_isolated).
exec 9>/tmp/huntix-build.lock.v2
if ! command -v flock >/dev/null 2>&1; then
    echo "!! flock non disponibile: impossibile garantire una build alla volta." >&2
    exit 1
fi
if ! flock -n 9; then
    echo "!! Un'altra build Huntix è già in corso. Attendere e ripetere." >&2
    exit 1
fi

# Esegue un target in un subshell che NON eredita il fd del lock: i servizi
# avviati in background (backend Real Life) non devono trattenere il lock.
# Il processo principale lo mantiene aperto fino al termine del subshell.
run_isolated() {
    ( exec 9>&- ; "$@" )
}

mkdir -p build/android build/webgl

build_android() {
    echo "============================================================"
    echo " BUILD ANDROID — APK firmato"
    echo "============================================================"
    SKIP_MAP_UPDATE=1 SKIP_SRTM_DOWNLOAD=1 SKIP_INSTALL=1 AUTH_MODE=api \
        ./build_release.sh
    local apk="app/build/outputs/apk/release/app-release-signed.apk"
    [ -f "$apk" ] || { echo "!! APK non prodotto: $apk" >&2; return 1; }
    cp "$apk" build/android/app-release-signed.apk
    ( cd build/android && sha256sum app-release-signed.apk > app-release-signed.sha256 )
    echo ">> Android: build/android/app-release-signed.apk"
}

build_webgl() {
    echo "============================================================"
    echo " BUILD WEBGL — stesso sorgente Unity"
    echo "============================================================"
    ./build_webgl.sh
}

case "$TARGET" in
    android) run_isolated build_android ;;
    webgl)   run_isolated build_webgl ;;
    all)     run_isolated build_android; run_isolated build_webgl ;;
esac

echo "============================================================"
echo " RIEPILOGO BUILD ($TARGET)"
echo "============================================================"
[ -f build/android/app-release-signed.apk ] && ls -lh build/android/app-release-signed.apk || true
[ -f build/webgl/index.html ] && ls -lh build/webgl/index.html || true
