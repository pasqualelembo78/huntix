/*
 * huntix-resume.js — download riprendibile per il client WebGL di HUNTIX.
 *
 * Additivo: avvolge window.fetch SOLO per i file grandi (.unityweb e .bundle),
 * lascia tutto il resto alla rete. I byte parziali vanno in IndexedDB con
 * l'ETag del file: se la pagina viene chiusa e riaperta, si riprende da dove
 * era arrivata. Se il file sul server e' cambiato (ETag diverso) si riparte
 * da zero, così non si mescolano versioni diverse dello stesso asset.
 *
 * Per i .unityweb si legge la variante /raw/ (senza Content-Encoding): il
 * browser decomprime automaticamente le risposte gzip e non potrebbe riprendere
 * da metà stream. I byte grezzi vengono poi decompressi prima di consegnarli
 * al loader Unity (DecompressionStream, con fallback al decompression fallback
 * del loader stesso).
 */
(function () {
  'use strict';

  // v2: la versione 1 salvava byte decompressi per colpa del path relativo
  // "Build/..." (senza slash iniziale): quei record vanno scartati.
  var DB_NAME = 'huntix-resume-v2';
  var STORE = 'files';
  var nativeFetch = window.fetch ? window.fetch.bind(window) : null;
  var meta = {};
  var inflight = {};
  var progressState = {};
  var speedState = {};
  var installed = false;
  var CHUNK_SAVE = 4 * 1048576; // salva in IDB ogni ~4 MB

  function openDb() {
    return new Promise(function (resolve, reject) {
      if (!window.indexedDB) { reject(new Error('IndexedDB non disponibile')); return; }
      var req = indexedDB.open(DB_NAME, 1);
      req.onupgradeneeded = function () {
        var db = req.result;
        if (!db.objectStoreNames.contains(STORE)) db.createObjectStore(STORE, { keyPath: 'key' });
      };
      req.onsuccess = function () { resolve(req.result); };
      req.onerror = function () { reject(req.error || new Error('IndexedDB non aperto')); };
    });
  }

  function tx(db, mode, fn) {
    return new Promise(function (resolve, reject) {
      var t = db.transaction(STORE, mode);
      var req = fn(t.objectStore(STORE));
      req.onsuccess = function () { resolve(req.result); };
      req.onerror = function () { reject(req.error); };
    });
  }

  function read(db, key) {
    return tx(db, 'readonly', function (s) { return s.get(key); });
  }

  function write(db, rec) {
    return tx(db, 'readwrite', function (s) { return s.put(rec); });
  }

  function urlOf(input) {
    return typeof input === 'string' ? input : (input && input.url) || '';
  }

  function classify(url) {
    if (/\.unityweb(?:[?#]|$)/.test(url)) {
      // Il template usa URL relativi ("Build/..."), non assoluti ("/Build/...").
      // La regex deve funzionare in entrambi i casi, altrimenti si scarica il
      // file gzip normale: il browser lo decomprime e i byte non tornano più.
      return { kind: 'unityweb', fetchUrl: url.replace(/(^|\/)Build\//, '$1raw/Build/') };
    }
    if (/\.bundle(?:[?#]|$)/.test(url)) return { kind: 'bundle', fetchUrl: url };
    return null;
  }

  function report(phase, done, total, fromCache, speed, average) {
    try {
      window.dispatchEvent(new CustomEvent('huntix-progress', {
        detail: {
          phase: phase,
          progress: total > 0 ? Math.min(1, done / total) : 0,
          bytes: done,
          total: total,
          fromCache: !!fromCache,
          speed: speed || 0,
          average: average || 0,
          source: 'resume'
        }
      }));
    } catch (e) { console.warn('[HuntixResume] progress:', e); }
  }

  // I tre file iniziali (data, framework, wasm) arrivano in parallelo: la
  // barra deve mostrare la somma, non ripartire da zero a ogni file.
  function setProgress(url, phase, done, total, fromCache) {
    // Un record vecchio o una risposta decompressa non deve mai superare il
    // totale: mostrare 55/13 MB e 100% e' sempre un errore, non un progresso.
    var safeDone = Math.min(Math.max(0, done), Math.max(0, total));
    progressState[url] = { phase: phase, done: safeDone, total: total, cache: !!fromCache };
    var sumDone = 0, sumTotal = 0, allCache = true;
    for (var k in progressState) {
      var s = progressState[k];
      if (s.phase !== phase) continue;
      sumDone += s.done;
      sumTotal += s.total;
      allCache = allCache && s.cache;
    }
    // Velocita' sugli ultimi 2 secondi (istantanea) e media dall'inizio.
    var now = Date.now();
    var st = speedState[phase] || (speedState[phase] = {
      samples: [], start: now, startDone: sumDone
    });
    if (st.startDone === 0 && sumDone > 0) {
      st.start = now;
      st.startDone = sumDone;
    }
    st.samples.push({ t: now, done: sumDone });
    while (st.samples.length > 2 && now - st.samples[0].t > 2000) st.samples.shift();
    var first = st.samples[0];
    var span = (now - first.t) / 1000;
    var instant = span > 0.05 ? (sumDone - first.done) / span : 0;
    var avgSpan = (now - st.start) / 1000;
    var average = avgSpan > 0.1 ? Math.max(0, sumDone - st.startDone) / avgSpan : 0;
    report(phase, sumDone, sumTotal, allCache, Math.max(0, instant), average);
  }

  function head(url) {
    if (meta[url]) return Promise.resolve(meta[url]);
    return nativeFetch(url, { method: 'HEAD', cache: 'no-store' }).then(function (r) {
      if (!r.ok) throw new Error('HEAD ' + r.status);
      meta[url] = {
        etag: r.headers.get('ETag') || '',
        size: Number(r.headers.get('Content-Length')) || 0
      };
      return meta[url];
    });
  }

  function decompress(blob) {
    if (typeof DecompressionStream !== 'function') return Promise.resolve(null);
    try {
      var stream = blob.stream().pipeThrough(new DecompressionStream('gzip'));
      return new Response(stream).blob().then(function (b) { return b; },
        function () { return null; });
    } catch (e) { return Promise.resolve(null); }
  }

  function makeResponse(blob, kind, url) {
    var headers = {
      'Content-Type': /\.wasm/.test(url) ? 'application/wasm' : 'application/octet-stream',
      'Content-Length': String(blob.size),
      'Accept-Ranges': 'bytes'
    };
    if (kind === 'unityweb' && /\bdata\.unityweb/.test(url)) {
      // Il data e' un archivio, non wasm: resta octet-stream.
      headers['Content-Type'] = 'application/octet-stream';
    }
    return new Response(blob, { status: 200, headers: headers });
  }

  function deliver(blob, info, url, fromCache) {
    if (info.kind !== 'unityweb') {
      return Promise.resolve(makeResponse(blob, info.kind, url));
    }
    return decompress(blob).then(function (plain) {
      if (plain) return makeResponse(plain, info.kind, url);
      // Nessuna DecompressionStream: il loader Unity decompressa da solo
      // grazie all'estensione .unityweb.
      var r = makeResponse(blob, info.kind, url);
      r.headers.set('Content-Encoding', 'gzip');
      return r;
    });
  }

  function download(url, info, m, db) {
    var key = url + '|' + m.etag;
    var phase = info.kind === 'bundle' ? 'remote' : 'initial';
    return read(db, key).then(function (rec) {
      var saved = rec && rec.etag === m.etag && rec.blob ? rec : null;
      if (saved && saved.complete && saved.blob.size === m.size) {
        setProgress(url, phase, m.size, m.size, true);
        return saved.blob;
      }
      var offset = saved ? saved.blob.size : 0;
      if (offset >= m.size) offset = 0;
      var opts = { credentials: 'same-origin' };
      if (offset > 0 && m.etag) {
        opts.headers = { 'Range': 'bytes=' + offset + '-', 'If-Range': m.etag };
      }
      return nativeFetch(info.fetchUrl, opts).then(function (r) {
        if (r.status === 404 || r.status >= 500) throw new Error('HTTP ' + r.status);
        var resumeFrom = (r.status === 206 && offset > 0) ? offset : 0;
        var chunks = resumeFrom > 0 ? [saved.blob] : [];
        var received = resumeFrom;
        var lastSaved = received;
        function save(complete) {
          return write(db, {
            key: key, etag: m.etag, size: m.size,
            blob: new Blob(chunks), complete: !!complete
          });
        }
        if (!r.body || !r.body.getReader) return r.blob().then(function (b) {
          chunks.push(b);
          received += b.size;
          setProgress(url, phase, received, m.size, false);
          return save(true).then(function () { return new Blob(chunks); });
        });
        var reader = r.body.getReader();
        function step() {
          return reader.read().then(function (part) {
            if (part.done) {
              setProgress(url, phase, received, m.size, false);
              return save(true).then(function () { return new Blob(chunks); });
            }
            chunks.push(new Blob([part.value]));
            received += part.value.length;
            setProgress(url, phase, received, m.size, false);
            // Scrivere in IDB a ogni chunk sarebbe O(n^2): si salva ogni 4 MB.
            if (received - lastSaved >= CHUNK_SAVE) {
              lastSaved = received;
              return save(false).then(step);
            }
            return step();
          });
        }
        return step();
      });
    });
  }

  function handle(input, init) {
    var url = urlOf(input);
    var info = classify(url);
    if (!info || !nativeFetch) return nativeFetch(input, init);
    if (init && init.method && init.method !== 'GET') return nativeFetch(input, init);
    if (inflight[url]) return inflight[url];

    var job = head(url).then(function (m) {
      if (!m.etag || !m.size) return nativeFetch(input, init);
      return openDb().then(function (db) {
        return download(url, info, m, db).then(function (blob) {
          return deliver(blob, info, url, false);
        });
      });
    }).catch(function (e) {
      console.warn('[HuntixResume] ripristino non disponibile per ' + url + ':', e);
      return nativeFetch(input, init);
    });

    inflight[url] = job;
    job.then(function () { delete inflight[url]; }, function () { delete inflight[url]; });
    return job;
  }

  window.HuntixResume = {
    install: function () {
      if (installed || !nativeFetch) return false;
      installed = true;
      window.fetch = function (input, init) { return handle(input, init); };
      console.log('[HuntixResume] download riprendibile attivo');
      return true;
    },
    // Utile per prove e per liberare spazio su richiesta.
    clear: function () {
      return openDb().then(function (db) {
        return tx(db, 'readwrite', function (s) { return s.clear(); });
      });
    }
  };

  // Si installa subito: il loader Unity verra' creato piu' avanti nella pagina.
  window.HuntixResume.install();
})();
