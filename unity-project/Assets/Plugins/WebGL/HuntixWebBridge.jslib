// HuntixWebBridge.jslib — ponte WebGL ↔ profilo/eventi del browser.
// Additivo: non sostituisce UnityBridge.cs né alcun canale Android.
// Lato Unity: Assets/Scripts/Platform/WebHuntixPlatform.cs
//
// ATTENZIONE: Emscripten incorpora solo le funzioni dichiarate dentro
// mergeInto. Le funzioni helper definite fuori dall'oggetto vengono eliminate
// dal linker e generano ReferenceError a runtime. Per questo gli helper stanno
// DENTRO il corpo delle funzioni esportate (funzioni locali, non simboli JS
// separati). Il framework generato deve contenere huntix_eggs e le tre helper.
//
// Le stringhe restituite a C# usano allocateUTF8 MINUSCOLO: e' l'helper del
// runtime Emscripten di Unity 2022.3. "AllocateUTF8" maiuscolo non esiste e
// produce ReferenceError appena il gioco legge una preferenza.

mergeInto(LibraryManager.library, {
  HuntixWebInit: function () {
    if (!window.huntixWebBridge) {
      window.huntixWebBridge = { ready: true, pending: [] };
    }
    console.log('[HuntixWeb] bridge inizializzato');
  },

  HuntixWebSaveProfile: function (ptr) {
    var json = UTF8ToString(ptr) || '{}';
    localStorage.setItem('huntix_profile', json);
    function emit(type, detail) {
      try {
        window.dispatchEvent(new CustomEvent(type, { detail: detail }));
      } catch (e) {
        console.warn('[HuntixWeb] dispatch ' + type + ':', e);
      }
    }
    emit('huntix-profile', json);
  },

  HuntixWebLoadProfile: function () {
    return allocateUTF8(localStorage.getItem('huntix_profile') || '{}');
  },

  HuntixWebSendEvent: function (namePtr, jsonPtr) {
    var name = UTF8ToString(namePtr);
    var raw = UTF8ToString(jsonPtr) || '{}';
    var data = {};
    try { data = JSON.parse(raw); } catch (e) { data = { raw: raw }; }

    // Helper locali: sopravvivono alla generazione del framework WebGL.
    function HuntixWebBridgeEmit(type, detail) {
      try {
        window.dispatchEvent(new CustomEvent(type, { detail: detail }));
      } catch (e) {
        console.warn('[HuntixWeb] dispatch ' + type + ':', e);
      }
    }

    function HuntixWebApplyMutation(data) {
      var profile = {};
      try { profile = JSON.parse(localStorage.getItem('huntix_profile') || '{}'); } catch (e) { profile = {}; }
      if (typeof data.value !== 'undefined') {
        profile[data.field] = data.value;
      } else if (typeof data.delta === 'number') {
        var current = Number(profile[data.field] || 0);
        profile[data.field] = current + data.delta;
      }
      localStorage.setItem('huntix_profile', JSON.stringify(profile));
      HuntixWebBridgeEmit('huntix-profile', JSON.stringify(profile));
    }

    // Diario uova del browser: stessa forma del payload Android. L'eggId e'
    // la chiave di idempotenza (un uovo budget puo' essere raccolto due volte).
    function HuntixWebRecordEgg(data) {
      if (!data) return;
      var eggs = [];
      try { eggs = JSON.parse(localStorage.getItem('huntix_eggs') || '[]'); } catch (e) { eggs = []; }
      if (!Array.isArray(eggs)) eggs = [];
      var id = String(data.eggId || '');
      if (!id) id = 'egg_' + Date.now();
      for (var i = 0; i < eggs.length; i++) {
        if (eggs[i] && eggs[i].eggId === id) return; // già registrato: nessun premio doppio
      }
      eggs.push({
        eggId: id,
        kind: data.kind || 'city',
        rarityId: data.rarityId || 'common',
        fantasyName: data.fantasyName || '',
        lat: String(data.lat || '0'),
        lng: String(data.lng || '0'),
        place: data.place || '',
        gems: Number(data.gems || 0),
        power: Number(data.power || 0),
        xpReward: Number(data.xpReward || 0),
        tsMt: Number(data.tsMt || Date.now()),
        foundAt: new Date().toISOString()
      });
      if (eggs.length > 500) eggs = eggs.slice(-500);
      localStorage.setItem('huntix_eggs', JSON.stringify(eggs));

      HuntixWebApplyMutation({ field: 'eggCount', value: eggs.length });
      HuntixWebApplyMutation({ field: 'eggsFound', value: eggs.length });
      if (data.gems) HuntixWebApplyMutation({ field: 'gems', delta: Number(data.gems) });
      if (data.xpReward) HuntixWebApplyMutation({ field: 'xp', delta: Number(data.xpReward) });
      if (data.power) HuntixWebApplyMutation({ field: 'power', delta: Number(data.power) });
      HuntixWebBridgeEmit('huntix-egg', JSON.stringify({ egg: eggs[eggs.length - 1], total: eggs.length }));
    }

    // Coda locale: nessun evento uovo perso se il backend non è ancora raggiungibile.
    try {
      var queue = JSON.parse(localStorage.getItem('huntix_events') || '[]');
      queue.push({ name: name, data: data, ts: Date.now() });
      if (queue.length > 200) queue = queue.slice(-200);
      localStorage.setItem('huntix_events', JSON.stringify(queue));
    } catch (e) { console.warn('[HuntixWeb] coda eventi:', e); }

    if (name === 'UnityProfileMutation' && data && data.field) {
      HuntixWebApplyMutation(data);
    }
    // Riflesso della caccia alle uova: stesso evento di Android, stessa
    // posizione "dove l'ho trovata". Il browser conserva il diario e il
    // contatore con le stesse chiavi del profilo (un solo universo).
    if (name === 'EggCapturedInCity') {
      HuntixWebRecordEgg(data);
    }
    HuntixWebBridgeEmit('huntix-event', JSON.stringify({ name: name, data: data }));

    // Fase 4: sincronizzazione col backend autorevole, se la pagina lo configura.
    if (window.HUNTIX_API) {
      try {
        fetch(window.HUNTIX_API + '/api/unity/events', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ event: name, data: data })
        }).catch(function () {});
      } catch (e) { /* offline: la coda locale resta intatta */ }
    }
  },

  HuntixWebToast: function (msgPtr) {
    try {
      window.dispatchEvent(new CustomEvent('huntix-toast', { detail: UTF8ToString(msgPtr) }));
    } catch (e) {
      console.warn('[HuntixWeb] dispatch huntix-toast:', e);
    }
  },

  HuntixWebLog: function (tagPtr, msgPtr) {
    console.log('[HuntixWeb][' + UTF8ToString(tagPtr) + '] ' + UTF8ToString(msgPtr));
  },

  HuntixWebGetPref: function (keyPtr) {
    return allocateUTF8(localStorage.getItem('huntix_pref_' + UTF8ToString(keyPtr)) || '');
  },

  HuntixWebSetPref: function (keyPtr, valPtr) {
    localStorage.setItem('huntix_pref_' + UTF8ToString(keyPtr), UTF8ToString(valPtr));
  },

  HuntixWebGetLocation: function () {
    return allocateUTF8(localStorage.getItem('huntix_location') ||
      '{"lat":0.0,"lng":0.0,"mock":false}');
  },

  // Piattaforma → Unity: stesso canale di UnitySendMessage usato da Android.
  HuntixWebSendToUnity: function (goPtr, methodPtr, jsonPtr) {
    var inst = window.huntixUnityInstance || window.unityInstance;
    if (!inst || typeof inst.SendMessage !== 'function') {
      console.warn('[HuntixWeb] istanza Unity non pronta: evento accodato');
      (window.huntixWebBridge.pending || []).push({
        go: UTF8ToString(goPtr), method: UTF8ToString(methodPtr), json: UTF8ToString(jsonPtr)
      });
      return;
    }
    inst.SendMessage(UTF8ToString(goPtr), UTF8ToString(methodPtr), UTF8ToString(jsonPtr));
  },

  HuntixWebOpenActivity: function (classNamePtr) {
    console.log('[HuntixWeb] OpenActivity ignorata sul browser: ' + UTF8ToString(classNamePtr));
  },

  HuntixWebExitHome: function () {
    try {
      window.dispatchEvent(new CustomEvent('huntix-event', {
        detail: JSON.stringify({ name: 'NavigateHome', data: {} })
      }));
    } catch (e) {
      console.warn('[HuntixWeb] dispatch NavigateHome:', e);
    }
  },

  // Fase 6: avanzamento del caricamento dati verso la barra della pagina.
  // Stesso canale CustomEvent gia' usato per profilo, eventi e uova.
  HuntixWebProgress: function (progress, phasePtr) {
    try {
      window.dispatchEvent(new CustomEvent('huntix-progress', {
        detail: { progress: progress, phase: UTF8ToString(phasePtr) }
      }));
    } catch (e) {
      console.warn('[HuntixWeb] dispatch huntix-progress:', e);
    }
  },

  HuntixWebFree: function (ptr) { _free(ptr); }
});
