# Natura e veicoli statici Unreal Engine 5

Pacchetto importato da `_anim_sources/Huntix_Natura_Veicoli`.

## Import

- Script: `unreal/Tools/import_natura_veicoli.py`
- Report: `/tmp/huntix_natura_veicoli_import_report.json`
- 28 OBJ verificati come Static Mesh e scala convertita da metri a centimetri.
- 3 veicoli: `/Game/Huntix/Vehicles/Meshes/Huntix_Car_Blue`, `Huntix_Car_Red`, `Huntix_Utility_White`.
- Panorama: `/Game/Huntix/Environment/Textures/T_Huntix_Sky_Day_2K`.
- Materiali: `/Game/Huntix/Vegetation/Materials/Natura/MI_Huntix_*`, figli di `M_HuntixFlat`.

Tutte le mesh importate hanno `minZ=0` o vengono conservate con il minimo vicino alla base. Nessuna mesh usa Nanite in questa fase mobile.

## Uso runtime

- Cespugli, erba, fiori e felci sono istanziati con HISM dentro l'area verde/OSM con limiti mobili.
- Il traffico usa le tre mesh statiche reali tramite tre componenti HISM separati (`VehiclesRed`, `VehiclesBlue`, `VehiclesUtility`). I veicoli rimangono decorativi/procedurali nel traffico.
- Un Pawn separato `HuntixVehiclePawn` può essere posseduto dal player, usa una delle 3 mesh statiche reali e risponde agli assi `MoveForward`/`MoveRight` esistenti. Supporta entra/esci via `VehicleEnter`/`VehicleExit` e i comandi Android `VehicleThrottle`/`VehicleSteer`/`VehicleBrake`.
- Il movimento iniziale usa collisione/sweep Chaos Engine e guida mobile; non dichiara sospensioni o ruote finché la mesh OBJ non viene convertita in `Skeletal Mesh` con wheel bones/`Physics Asset` e configurazione `UChaosWheeledVehicleMovementComponent` completa.
- Il panorama cielo è importato ma deve essere assegnato a un materiale/panorama dedicato prima dell'uso definitivo; non viene falsamente dichiarato cielo funzionante finché non è collegato al `HuntixSkyDome`.

## Diagnostica app log

- `[VEG_DIAG] dettagli natura reali`: cespugli, erba, fiori e felci istanziati.
- `[VEHICLE_DIAG] auto statiche reali`: conteggio istanze red/blue/utility.
- `[VEG_DIAG]` continua a segnalare gli 4 alberi originali e nessun fallback a coni/cilindri.
