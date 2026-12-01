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

# ── Fase 6: pacco venue remoto (fuori dal primo download) ────────────────
# Gli Addressables scrivono in build/webgl-remote/WebGL, servito come
# /remote/WebGL sul sito. Il catalogo resta locale e piccolo; i bundle del
# venue non devono mai finire dentro build/webgl/Build/webgl.data.unityweb.
REMOTE_DIR="$ROOT/build/webgl-remote/WebGL"
if [ ! -d "$REMOTE_DIR" ] || ! find "$REMOTE_DIR" -maxdepth 1 -name '*.bundle' | grep -q .; then
    echo "!! bundle remoto venue mancante in $REMOTE_DIR (Fase 6 non attiva)." >&2
    exit 1
fi
REMOTE_MB=$(du -sm "$REMOTE_DIR" | cut -f1)
echo ">> pacco remoto venue: $REMOTE_MB MB in $REMOTE_DIR"
if ! grep -q 'remote/WebGL/' "$OUT_DIR/StreamingAssets/aa/catalog.json"; then
    echo "!! il catalogo Addressables non punta a remote/WebGL/." >&2
    exit 1
fi
# Ripulisci i bundle remoto orfani: Addressables non sovrascrive mai i file
# vecchi e un bundle di una build precedente (es. venue rimosso) resterebbe
# sul sito anche se il catalogo non lo carica più.
python3 - "$OUT_DIR/StreamingAssets/aa/catalog.json" "$REMOTE_DIR" <<'PY'
import pathlib
import re
import sys
catalog, remote_dir = sys.argv[1:]
referenced = set(re.findall(r'[\w-]*\.bundle', pathlib.Path(catalog).read_text()))
removed = []
for bundle in pathlib.Path(remote_dir).glob('*.bundle'):
    if bundle.name not in referenced:
        removed.append(bundle.name)
        bundle.unlink()
print(f'>> bundle remoto orfani rimossi: {len(removed)}' + (f' ({", ".join(removed)})' if removed else ''))
PY
REMOTE_MB=$(du -sm "$REMOTE_DIR" | cut -f1)
echo ">> pacco remoto venue (bundle correnti): $REMOTE_MB MB"

# ── Bridge universale: stesso canale Android ↔ Unity, lato browser ─────
# Il glue della pagina e il .jslib (compilato in Build/webgl.framework.js)
# completano il percorso bidirezionale richiesto dal Mandato §3.
if [ ! -f "$ROOT/web/huntix-bridge.js" ]; then
    echo "!! web/huntix-bridge.js mancante: bridge browser non installato." >&2
    exit 1
fi
cp "$ROOT/web/huntix-bridge.js" "$OUT_DIR/huntix-bridge.js"

# Barra di avanzamento: primo blocco (loader Unity) + pacco venue remoto
# (evento huntix-progress dal .jslib). Stesso sorgente di Android/browser.
if [ ! -f "$ROOT/web/huntix-progress.js" ]; then
    echo "!! web/huntix-progress.js mancante: barra di caricamento non installata." >&2
    exit 1
fi
cp "$ROOT/web/huntix-progress.js" "$OUT_DIR/huntix-progress.js"

# Download riprendibile: Range + chunk in IndexedDB per i file grossi.
if [ ! -f "$ROOT/web/huntix-resume.js" ]; then
    echo "!! web/huntix-resume.js mancante: resume non installato." >&2
    exit 1
fi
cp "$ROOT/web/huntix-resume.js" "$OUT_DIR/huntix-resume.js"

python3 - "$OUT_DIR/index.html" "$OUT_DIR" "$REMOTE_DIR" <<'PY'
import glob
import json
import os
import re
import sys
path, out_dir, remote_dir = sys.argv[1:4]
html = open(path, encoding="utf-8").read()

# Dimensioni reali dei file scaricati, riscritte a ogni build: la barra mostra
# i MB effettivi invece di un numero fisso. Include il loader e i glue.
initial_bytes = sum(os.path.getsize(p) for p in glob.glob(os.path.join(out_dir, "Build", "*"))
                    if os.path.isfile(p))
for name in ("index.html", "huntix-bridge.js", "huntix-progress.js", "huntix-resume.js"):
    initial_bytes += os.path.getsize(os.path.join(out_dir, name))
remote_bytes = sum(os.path.getsize(p) for p in glob.glob(os.path.join(remote_dir, "*.bundle"))
                   if os.path.isfile(p))
sizes_js = '<script>window.HuntixProgressSizes = ' + json.dumps(
    {"initial": initial_bytes, "remote": remote_bytes}, separators=(",", ":")) + ';</script>'

# 1) Carica glue e barra prima del loader di Unity (idempotente).
#    I tag vanno in <head>: dentro lo <script> inline di Unity un </script>
#    chiuderebbe anticipatamente il blocco e il codice apparirebbe come testo.
tags = ['<script src="huntix-bridge.js"></script>',
        '<script src="huntix-progress.js"></script>',
        '<script src="huntix-resume.js"></script>']
for tag in tags:
    # Rimuove l'intera riga, qualunque sia l'indentazione ereditata da build precedenti.
    html = re.sub(r'^[ \t]*' + re.escape(tag) + r'[ \t]*\n?', '', html, flags=re.M)
# Rimuove anche i valori della build precedente (idempotenza).
html = re.sub(r'^[ \t]*<script>window\.HuntixProgressSizes = .*</script>[ \t]*\n?',
              '', html, flags=re.M)
head = re.search(r'^([ \t]*)</head>', html, flags=re.M)
if not head:
    raise SystemExit("!! template Unity cambiato: </head> non trovata")
indent = head.group(1)
head_tags = indent + '  ' + sizes_js + '\n'
head_tags += ''.join(indent + '  ' + tag + '\n' for tag in tags)
html = html[:head.start()] + head_tags + html[head.start():]

# Guardia: i tag non devono mai finire dentro lo script inline del template.
# Si cerca lo script di Unity dal suo marker, non dal primo <script>: quello
# delle dimensioni e' anch'esso nella head ed e' innocuo.
marker = 'var container = document.querySelector("#unity-container");'
marker_at = html.find(marker)
inline_start = html.rfind('<script>', 0, marker_at) if marker_at >= 0 else -1
inline_end = html.find('</script>', inline_start) if inline_start >= 0 else -1
inline_index = html[inline_start:inline_end] if inline_end > inline_start else ""
if inline_start >= 0 and inline_end > inline_start and any(
        tag in inline_index for tag in tags + [sizes_js]):
    raise SystemExit("!! script iniettati dentro lo script inline di Unity")

# 2) Espone l'istanza al bridge e scarica gli eventi accodati prima che
#    HuntixWebSendToUnity riceva la prima chiamata (idempotente).
anchor2 = '                loadingBar.style.display = "none";'
if 'window.huntixUnityInstance' not in html:
    if anchor2 not in html:
        raise SystemExit("!! template Unity cambiato: callback createUnityInstance non trovata")
    inject = (
        '                window.huntixUnityInstance = unityInstance;\n'
        '                if (window.huntixWebBridge && window.huntixWebBridge.pending) {\n'
        '                  window.huntixWebBridge.pending.forEach(function (p) {\n'
        '                    unityInstance.SendMessage(p.go, p.method, p.json);\n'
        '                  });\n'
        '                  window.huntixWebBridge.pending = [];\n'
        '                }\n'
    )
    html = html.replace(anchor2, inject + anchor2, 1)

# 3) Barra di caricamento: copertura del primo blocco, esito e errori del loader.
#    Il pacco remoto arriva invece come evento huntix-progress dal .jslib.
anchor3 = '      script.onload = () => {\n'
if 'HuntixProgress.initial(0)' not in html:
    if anchor3 not in html:
        raise SystemExit("!! template Unity cambiato: script.onload non trovato")
    html = html.replace(anchor3,
        anchor3 + '        if (window.HuntixProgress) window.HuntixProgress.initial(0);\n', 1)

anchor4 = '          progressBarFull.style.width = 100 * progress + "%";'
if 'HuntixProgress.initial(progress)' not in html:
    if anchor4 not in html:
        raise SystemExit("!! template Unity cambiato: callback progresso non trovata")
    html = html.replace(anchor4,
        anchor4 + '\n          if (window.HuntixProgress) window.HuntixProgress.initial(progress);', 1)

anchor5 = '                window.huntixUnityInstance = unityInstance;'
if 'HuntixProgress.ready()' not in html:
    if anchor5 not in html:
        raise SystemExit("!! template Unity cambiato: callback successo non trovata")
    html = html.replace(anchor5,
        anchor5 + '\n                if (window.HuntixProgress) window.HuntixProgress.ready();', 1)

anchor6 = '              }).catch((message) => {\n                alert(message);'
if 'HuntixProgress.error(' not in html:
    if anchor6 not in html:
        raise SystemExit("!! template Unity cambiato: callback errore non trovata")
    html = html.replace(anchor6,
        '              }).catch((message) => {\n'
        '                if (window.HuntixProgress) window.HuntixProgress.error(String(message));\n'
        '                alert(message);', 1)

# 4) UnityCache vedrebbe i file come già salvati e non chiamerebbe il nostro
#    fetch con Range: si disattiva solo la cache interna del loader. I byte
#    restano nel nostro IndexedDB, con ETag e ripresa parziale.
anchor7 = '        createUnityInstance(canvas, config, (progress) => {'
if 'config.cacheControl' not in html:
    if anchor7 not in html:
        raise SystemExit("!! template Unity cambiato: createUnityInstance non trovata")
    html = html.replace(anchor7,
        '        config.cacheControl = function () { return "no-store"; };\n' + anchor7, 1)

open(path, "w", encoding="utf-8").write(html)
print(">> bridge e barra di caricamento iniettati in index.html")
PY

# Il template WebGL comprime gli artefatti in *.unityweb (Gzip con fallback):
# l'elenco va preso da tutto Build/, non da *.wasm/*.js "nudi".
( cd "$OUT_DIR" && sha256sum index.html Build/* huntix-bridge.js huntix-progress.js huntix-resume.js > webgl.sha256 )
echo ">> WebGL pronto: $OUT_DIR/index.html"
echo ">> Per provarlo in locale: cd $OUT_DIR && python3 -m http.server 8080"
