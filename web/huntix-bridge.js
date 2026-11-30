/*
 * huntix-bridge.js — glue lato pagina per il client WebGL di HUNTIX.
 *
 * Viene copiato in build/webgl/ e caricato dal template generato da Unity.
 * Non duplica la logica di gioco: riceve gli eventi dal bridge C#/.jslib e
 * espone la posizione del browser verso Unity (stesso profilo dell'APK).
 */
(function () {
  'use strict';

  window.HuntixProfile = null;
  window.HuntixEvents = [];
  window.HuntixEggs = [];

  function showToast(message) {
    var box = document.getElementById('huntix-toast');
    if (!box) {
      box = document.createElement('div');
      box.id = 'huntix-toast';
      box.style.cssText = 'position:fixed;left:50%;bottom:24px;transform:translateX(-50%);' +
        'background:rgba(20,20,20,.88);color:#fff;padding:10px 18px;border-radius:10px;' +
        'font:14px sans-serif;z-index:9999;pointer-events:none;transition:opacity .25s';
      document.body.appendChild(box);
    }
    box.textContent = message;
    box.style.opacity = '1';
    clearTimeout(box._hideTimer);
    box._hideTimer = setTimeout(function () { box.style.opacity = '0'; }, 3200);
  }

  function readProfile(detail) {
    try {
      window.HuntixProfile = typeof detail === 'string' ? JSON.parse(detail) : detail;
    } catch (e) {
      window.HuntixProfile = null;
    }
    var counter = document.getElementById('huntix-egg-count');
    if (counter && window.HuntixProfile) {
      counter.textContent = String(window.HuntixProfile.eggCount || 0);
    }
  }

  window.addEventListener('huntix-toast', function (e) {
    showToast(e.detail || '');
  });

  window.addEventListener('huntix-profile', function (e) {
    readProfile(e.detail);
  });

  // Diario uova: stessa posizione "dove l'ho trovata" del profilo Android.
  window.addEventListener('huntix-egg', function (e) {
    var payload = e.detail;
    if (typeof payload === 'string') {
      try { payload = JSON.parse(payload); } catch (err) { payload = {}; }
    }
    try {
      window.HuntixEggs = JSON.parse(localStorage.getItem('huntix_eggs') || '[]');
    } catch (err) {
      window.HuntixEggs = [];
    }
    var counter = document.getElementById('huntix-egg-count');
    if (counter) counter.textContent = String(payload && payload.total || window.HuntixEggs.length);
  });

  window.addEventListener('huntix-event', function (e) {
    var payload = e.detail;
    if (typeof payload === 'string') {
      try { payload = JSON.parse(payload); } catch (err) { payload = { name: payload }; }
    }
    window.HuntixEvents.push(payload);
    if (window.HuntixEvents.length > 200) window.HuntixEvents.shift();
    console.log('[HuntixWeb] evento ' + (payload && payload.name) + ' → ' +
      (payload && payload.data ? JSON.stringify(payload.data).slice(0, 160) : ''));
  });

  // API pubblica per la pagina: posizione reale (Geolocation) → Unity.
  window.HuntixWeb = {
    setLocation: function (lat, lng, mock) {
      localStorage.setItem('huntix_location', JSON.stringify({
        lat: lat, lng: lng, mock: !!mock, acc: 0
      }));
      if (window.huntixUnityInstance) {
        // Stesso protocollo di UnitySendMessage usato da Android: "nome|json".
        window.huntixUnityInstance.SendMessage(
          'GameManager', 'OnEvent',
          'LocationChanged|' + JSON.stringify({ lat: lat, lng: lng, mock: !!mock })
        );
      }
    },
    requestLocation: function () {
      if (!navigator.geolocation) return;
      navigator.geolocation.watchPosition(function (pos) {
        window.HuntixWeb.setLocation(pos.coords.latitude, pos.coords.longitude, false);
      }, function () {
        window.HuntixWeb.setLocation(0, 0, true);
      }, { enableHighAccuracy: true, maximumAge: 30000 });
    },
    // Inbound generico: qualunque evento Android via UnitySendMessage ha il
    // suo equivalente qui (es. OnEvent, OnPoisReceived, navigateToHouse).
    sendToUnity: function (method, json) {
      if (!window.huntixUnityInstance) return false;
      window.huntixUnityInstance.SendMessage('GameManager', method,
        typeof json === 'string' ? json : JSON.stringify(json || {}));
      return true;
    }
  };

  readProfile(localStorage.getItem('huntix_profile') || '{}');
  try {
    window.HuntixEggs = JSON.parse(localStorage.getItem('huntix_eggs') || '[]');
  } catch (e) {
    window.HuntixEggs = [];
  }
  var eggCounter = document.getElementById('huntix-egg-count');
  if (eggCounter) eggCounter.textContent = String(window.HuntixEggs.length);
})();
