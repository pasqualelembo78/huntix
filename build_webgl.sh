#!/usr/bin/env bash
#
# build_webgl.sh — build WebGL di HUNTIX dallo STESSO sorgente Unity di Android.
#
# Non crea una copia del progetto: usa unity-project/ così com'è e produce
# l'artefatto in build/webgl/ (generato, gitignorato). Nessuna cache viene
# cancellata: il modulo WebGL e la Library di Unity vengono riusati (Mandato §14).
#
# Uso:
#   ./build_webgl.sh
#   UNITY_EDITOR=/percorso/Unity ./build_webgl.sh
#   SKIP_UNITY_LICENSE_CHECK=1 ./build_webgl.sh   # solo se la licenza è già valida
#
set -euo pipefail

cd "$(dirname "$0")"
ROOT="$(pwd)"
OUT_DIR="$ROOT/build/webgl"

EDITOR="${UNITY_EDITOR:-}"
if [ -z "$EDITOR" ]; then
    EDITOR="$(ls -d /root/Unity/Hub/Editor/*/Editor/Unity 2>/dev/null | sort -V | tail -1)"
fi
if [ -z "$EDITOR" ] || [ ! -x "$EDITOR" ]; then
    echo "!! Editor Unity non trovato. Imposta UNITY_EDITOR=/percorso/Unity." >&2
    exit 1
fi

EDITOR_DIR="$(dirname "$EDITOR")"
WEBGL_SUPPORT="$EDITOR_DIR/Data/PlaybackEngines/WebGLSupport"
if [ ! -d "$WEBGL_SUPPORT" ]; then
    echo "!! Modulo WebGL Support mancante in: $WEBGL_SUPPORT" >&2
    echo "   Installa il modulo per la versione corrente di Unity prima di continuare." >&2
    exit 1
fi

if [ "${SKIP_UNITY_LICENSE_CHECK:-0}" != "1" ] && [ -x unitylic/ensure_unity_license.sh ]; then
    echo ">> Verifica licenza Unity..."
    unitylic/ensure_unity_license.sh
else
    echo ">> SKIP_UNITY_LICENSE_CHECK=1 — verifica licenza saltata."
fi

mkdir -p "$OUT_DIR"
LOG="$OUT_DIR/unity-webgl-build.log"
echo ">> [Unity] Build WebGL (stesso codice di Android) in $OUT_DIR ..."
echo "   Log: $LOG"

"$EDITOR" -batchmode -nographics -quit \
    -projectPath "$ROOT/unity-project" \
    -executeMethod Huntix.EditorTools.HuntixBuild.BuildWebGL \
    -logFile "$LOG"

if [ ! -f "$OUT_DIR/index.html" ]; then
    echo "!! index.html non trovato in $OUT_DIR: build WebGL incompleta (vedi $LOG)." >&2
    exit 1
fi

# Il template WebGL comprime gli artefatti in *.unityweb (Gzip con fallback):
# l'elenco va preso da tutto Build/, non da *.wasm/*.js "nudi".
( cd "$OUT_DIR" && sha256sum index.html Build/* > webgl.sha256 )
echo ">> WebGL pronto: $OUT_DIR/index.html"
echo ">> Per provarlo in locale: cd $OUT_DIR && python3 -m http.server 8080"
