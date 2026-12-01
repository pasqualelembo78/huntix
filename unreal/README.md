# HUNTIX — progetto Unreal Engine 5

Migrazione completa del **motore grafico** da Unity a Unreal Engine 5, autorizzata
dal proprietario il 01/12/2026 (emendamento `HUNTIX_MANDATO.md` §15).
Tutto il resto dell'universo resta invariato: profilo Android, backend OSM/DEM,
tile, uova posizionali e bridge bidirezionale.

> `unity-project/` è **conservato** intatto per la regola §7 del Mandato: nessun
> sistema viene eliminato o disattivato senza conferma esplicita. L'Editor Unity
> è stato disinstallato solo per liberare spazio; i sorgenti restano a disposizione.

## Stato attuale

Fondazione del progetto: modulo C++ `Huntix`, registro uova, bridge JNI e
shim Android. **Non ancora compilato**: Unreal Engine non è installato su questa
macchina (spazio libero insufficiente per l'installazione completa).

## Struttura

| Percorso | Contenuto |
|---|---|
| `Huntix.uproject` | Progetto UE 5.4 (versione da allineare a quella installata) |
| `Config/` | GameMode di default, input, impostazioni Android |
| `Source/Huntix/Public/HuntixEggTypes.h` | rarità unica a 5 livelli + record uovo |
| `Source/Huntix/Private/HuntixEggSubsystem.cpp` | registro uova, snapshot, eventi bridge |
| `Source/Huntix/Private/HuntixAndroidBridge.cpp` | JNI Unreal↔Android |
| `Source/Huntix/Private/HuntixEggActor.cpp` | uovo 3D raccoglibile per overlapping |
| `Source/Huntix/Private/HuntixGameMode.cpp` | scena iniziale con le 3 uova dello stadio |
| `Source/Huntix/Android/java/.../UnrealBridge.java` | shim Android verso `Bridge.kt` |

## Contratto del bridge (invariato rispetto a Unity)

| Direzione | Evento | Payload |
|---|---|---|
| Unreal → Android | `FeatureEggHidden` | `feature`, `label`, `lat`, `lng`, `place`, `tsMt` |
| Unreal → Android | `EggCapturedInCity` | `eggId`, `kind`, `rarityId`, `fantasyName`, `power`, `xpReward`, `gems`, `tsMt`, `lat`, `lng`, `place` |
| Android → Unreal | `GeoOrigin` | `lat`, `lng` |
| Android → Unreal | `CityStateSnapshot` / `PlayerProfileSnapshot` | `collected`: id delle uova già raccolte |

Lato Android gli eventi arrivano a `Bridge.onUnityMessage(event, json)`, lo
stesso dispatcher di prima: nessuna modifica richiesta al profilo esistente.

## Riflesso della caccia alle uova

Lo stadio di calcio ospita tre uova con posizione registrata e luogo testuale:

- `stadio-ingresso` — ingresso Sud-Est (44, 62), `stadio→ingresso`
- `stadio-tribuna` — tribuna Ovest (−36,6, 0), `stadio→tribuna ovest`
- `stadio-centro-campo` — centro campo (0, 0), `stadio→centro campo`

All'avvio vengono emessi tre `FeatureEggHidden`; la raccolta emette
`EggCapturedInCity` con id stabile (`unreal_<id>`), quindi l'inventario Android
resta idempotente.

## Prossimi passi della migrazione

1. Installare UE 5.4+ (serve spazio: liberarne altro prima di procedere) e
   aprire `Huntix.uproject`: UE genererà i file `.umap` e la soluzione.
2. Creare `/Game/Huntix/Maps/HuntixStadium` e impostare i dati del campo.
3. Portare i sistemi Unity in ordine di dipendenze: tile/POI chunk streaming →
   traffico → interni → eventi sportivi → AR indoor. Ogni portazione mantiene
   il bridge e il riflesso uova.
4. Aggiornare la build Android: sostituire l'AAR Unity con l'APK/AAR Unreal,
   conservando `Bridge.kt` e `PlayerProfile` esistenti. `Bridge.kt` importa
   ancora `com.unity3d.player.UnityPlayer`: andrà scollegato solo in questa
   fase, con verifica del dispatcher, non prima.
5. Verificare che il Java del plugin Unreal veda la classe `Bridge` del modulo
   app durante il packaging Gradle (dipendenza di compilazione esplicita).
6. Solo a migrazione verificata, chiedere al proprietario la conferma per
   disattivare i sistemi Unity (oggi conservati per il Mandato §7).
