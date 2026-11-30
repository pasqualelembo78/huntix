/*
 * huntix-progress.js — barra di avanzamento del client WebGL di HUNTIX.
 *
 * Due fasi, entrambe visibili senza guardare la console:
 *  1) dati iniziali (webgl.data/wasm), progresso dato dal loader Unity;
 *  2) pacco venue KCISA remoto, progresso dato da HuntixVenuePack via bridge.
 *
 * Il file viene copiato in build/webgl/ e caricato nella <head> insieme al
 * glue del profilo. Non tocca i sistemi di gioco: solo DOM e CustomEvent.
 */
(function () {
  'use strict';

  var root = null, fill = null, phaseEl = null, pctEl = null, detailEl = null;
  var hideTimer = null;
  var resume = { initial: false, remote: false };

  // Dimensioni reali scritte nel template dalla build (Build/* + bundle remoto).
  // I valori di ripiego servono solo se la pagina e' servita senza build_webgl.sh.
  function sizes() {
    var s = window.HuntixProgressSizes || {};
    return {
      initial: Number(s.initial) > 0 ? Number(s.initial) : 237 * 1048576,
      remote: Number(s.remote) > 0 ? Number(s.remote) : 304 * 1048576
    };
  }

  function mb(bytes) {
    return Math.round((Number(bytes) || 0) / 1048576);
  }

  function mbps(bytesPerSecond) {
    var v = (Number(bytesPerSecond) || 0) / 1048576;
    return v.toFixed(1).replace('.', ',') + ' MB/s';
  }

  // Quando il resume non e' disponibile, la velocita' si stima dal progresso
  // del loader Unity (con smoothing per non sfarfallare).
  var speedFallback = { initial: { t: 0, p: 0, s: 0 }, remote: { t: 0, p: 0, s: 0 } };
  var lastAverage = { initial: 0, remote: 0 };

  function progressSpeed(key, p, totalBytes) {
    var now = Date.now();
    var st = speedFallback[key];
    if (!st.t) { st.t = now; st.p = p; return 0; }
    var dt = (now - st.t) / 1000;
    if (dt < 0.2) return st.s;
    var v = Math.max(0, (p - st.p) * totalBytes / dt);
    st.s = st.s ? st.s * 0.6 + v * 0.4 : v;
    st.t = now;
    st.p = p;
    return st.s;
  }

  function ensure() {
    if (root) return;
    var css = document.createElement('style');
    css.textContent =
      '#huntix-progress{position:fixed;inset:0;z-index:10000;display:flex;' +
      'align-items:center;justify-content:center;background:#0b0f14;' +
      'color:#f7f3e8;font:15px/1.5 system-ui,sans-serif;transition:opacity .45s;' +
      'pointer-events:none}' +
      '#huntix-progress.huntix-hidden{opacity:0}' +
      '#huntix-progress .hx-card{width:min(560px,84vw);text-align:center}' +
      '#huntix-progress .hx-egg{font-size:44px;line-height:1;filter:drop-shadow(0 0 14px #ffd166)}' +
      '#huntix-progress .hx-title{margin:10px 0 2px;font-size:22px;font-weight:700;' +
      'letter-spacing:.04em;color:#ffd166}' +
      '#huntix-progress .hx-sub{margin-bottom:20px;opacity:.75;font-size:13px}' +
      '#huntix-progress .hx-track{height:12px;border-radius:99px;overflow:hidden;' +
      'background:#26313d;box-shadow:inset 0 1px 3px rgba(0,0,0,.6)}' +
      '#huntix-progress .hx-fill{height:100%;width:0%;border-radius:99px;' +
      'background:linear-gradient(90deg,#ffb703,#ffd166,#8ac926);' +
      'transition:width .18s linear}' +
      '#huntix-progress .hx-row{display:flex;justify-content:space-between;' +
      'margin-top:10px;font-size:13px;opacity:.9}';
    document.head.appendChild(css);

    root = document.createElement('div');
    root.id = 'huntix-progress';
    root.innerHTML =
      '<div class="hx-card">' +
      '<div class="hx-egg">🥚</div>' +
      '<div class="hx-title">HUNTIX · Caccia alle uova</div>' +
      '<div class="hx-sub" id="hx-phase">Preparazione del mondo…</div>' +
      '<div class="hx-track"><div class="hx-fill" id="hx-fill"></div></div>' +
      '<div class="hx-row"><span id="hx-detail"></span><span id="hx-pct">0%</span></div>' +
      '</div>';
    document.body.appendChild(root);
    fill = root.querySelector('#hx-fill');
    phaseEl = root.querySelector('#hx-phase');
    pctEl = root.querySelector('#hx-pct');
    detailEl = root.querySelector('#hx-detail');
  }

  function set(phase, progress, detail) {
    ensure();
    if (hideTimer) { clearTimeout(hideTimer); hideTimer = null; }
    var p = Math.max(0, Math.min(1, Number(progress) || 0));
    phaseEl.textContent = phase;
    detailEl.textContent = detail || '';
    pctEl.textContent = Math.round(p * 100) + '%';
    fill.style.width = (p * 100).toFixed(1) + '%';
    root.classList.remove('huntix-hidden');
  }

  function finish(phase, detail) {
    set(phase, 1, detail);
    hideTimer = setTimeout(function () {
      if (root) root.classList.add('huntix-hidden');
    }, 700);
  }

  window.HuntixProgress = {
    initial: function (p) {
      if (resume.initial) return; // il downloader riprendibile ha i byte esatti
      var s = sizes();
      var f = Math.max(0, Math.min(1, Number(p) || 0));
      var v = progressSpeed('initial', f, s.initial);
      set('Caricamento dei dati iniziali', p,
        'Scaricati ~' + mb(s.initial * f) + ' / ' + mb(s.initial) +
        ' MB' + (v > 0 ? ' · ' + mbps(v) : '') + ' · diario uova');
    },
    remote: function (p) {
      if (resume.remote) return;
      var s = sizes();
      var f = Math.max(0, Math.min(1, Number(p) || 0));
      var v = progressSpeed('remote', f, s.remote);
      set('Caricamento del pacco stadio KCISA', p,
        'Scaricati ~' + mb(s.remote * f) + ' / ' + mb(s.remote) +
        ' MB' + (v > 0 ? ' · ' + mbps(v) : ''));
    },
    download: function (phase, p, bytes, total, fromCache, speed, average) {
      var key = phase === 'remote' ? 'remote' : 'initial';
      resume[key] = true;
      var done = Math.min(Math.max(0, Number(bytes) || 0), Math.max(0, Number(total) || 0));
      var v = Math.max(0, Number(speed) || 0);
      if (v > 0) lastAverage[key] = Math.max(0, Number(average) || 0);
      var label = fromCache ? ' · già in cache'
                            : (v > 0 ? ' · ' + mbps(v) : ' · riprendibile');
      set(key === 'remote' ? 'Caricamento del pacco stadio KCISA'
                          : 'Caricamento dei dati iniziali',
        p, 'Scaricati ' + mb(done) + ' / ' + mb(total) + ' MB' + label);
    },
    ready: function () {
      var avg = lastAverage.initial > 0 ? ' · ' + mbps(lastAverage.initial) + ' medio' : '';
      finish('Mondo pronto',
        'Scaricati ' + mb(sizes().initial) + ' MB' + avg + ' · diario uova disponibile');
    },
    done: function () {
      var s = sizes();
      var avg = lastAverage.remote > 0 ? ' · ' + mbps(lastAverage.remote) + ' medio' : '';
      finish('Venue pronta', 'Scaricati ' + mb(s.initial + s.remote) +
        ' MB in totale' + avg + ' · uova stadio registrate');
    },
    error: function (message) {
      set('Caricamento interrotto', 0, message || 'Riprova ricaricando la pagina');
    }
  };

  // Direzione Unity → browser: stesso canale CustomEvent del bridge profilo/uova.
  window.addEventListener('huntix-progress', function (e) {
    var d = e.detail || {};
    var p = typeof d === 'number' ? d : Number(d.progress) || 0;
    var phase = typeof d === 'number' ? '' : (d.phase || '');
    // Il downloader riprendibile manda i byte esatti e vince sul progresso
    // approssimato del loader Unity.
    if (d.source === 'resume' && typeof d.bytes === 'number') {
      window.HuntixProgress.download(phase, p, d.bytes, d.total, d.fromCache,
        d.speed, d.average);
      return;
    }
    if (phase === 'remote') window.HuntixProgress.remote(p);
    else if (phase === 'done') window.HuntixProgress.done();
    else if (phase === 'error') window.HuntixProgress.error(d.message);
    else if (phase === 'ready') window.HuntixProgress.ready();
  });
})();
