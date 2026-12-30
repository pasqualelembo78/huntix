# Vegetazione reale in Unreal Engine 5

La vegetazione della città OSM usa **mesh 3D reali** importate da OBJ, non coni,
cilindri o colori sostitutivi. Sorgente: `assets/vegetazione/Huntix_Vegetazione/`
(`alberi.zip`), quattro modelli low-poly originali generati per HUNTIX.

## Asset

| Mesh Unreal | Origine OBJ | Dimensioni (cm) | Slot materiali |
| --- | --- | --- | --- |
| `/Game/Huntix/Vegetation/Meshes/Tree_Oak` | `Tree_Oak.obj` | 310 × 257 × 562 | `Bark`, `LeafGreen` |
| `/Game/Huntix/Vegetation/Meshes/Tree_Pine` | `Tree_Pine.obj` | 210 × 186 × 705 | `Bark`, `PineGreen` |
| `/Game/Huntix/Vegetation/Meshes/Tree_Olive` | `Tree_Olive.obj` | 303 × 281 × 412 | `Bark`, `OliveGreen` |
| `/Game/Huntix/Vegetation/Meshes/Bush_Low` | `Bush_Low.obj` | 227 × 169 × 113 | `LeafGreen` |

Tutte le mesh hanno pivot alla base (`minZ = 0`), asse Z verticale e scala già
convertita da metri a centimetri. I materiali sono
`/Game/Huntix/Vegetation/Materials/MI_Veg_{Bark,LeafGreen,PineGreen,OliveGreen}`,
figli di `/Game/Huntix/Materials/M_HuntixFlat` con i colori `Kd` del file `.mtl`.

## Re-import

```bash
su - unreal -c 'cd /opt/unreal-engine/estrazione && \
  ./Engine/Binaries/Linux/UnrealEditor-Cmd /root/giochi/huntix/unreal/Huntix.uproject \
  -run=pythonscript -script=/root/giochi/huntix/unreal/Tools/import_vegetation.py \
  -unattended -nop4 -nosplash -nullrhi'
```

Lo script crea/aggiorna materiali e mesh e scrive il report
`/tmp/huntix_vegetation_import_report.json`.

## Runtime (`HuntixWorldBuilder`)

Quattro `UHierarchicalInstancedStaticMeshComponent` dedicati (`TreesOak`,
`TreesPine`, `TreesOlive`, `BushesLow`) con culling per istanza. La variante,
rotazione e scala (±20%) sono deterministiche dalle coordinate (`VegetationHash`),
così i rebuild dello streaming non spostano gli alberi. Gli alberi poggiano
sull'elevazione DEM (`ElevationAt * 100 + 2 cm`); i cespugli vengono sparsi
accanto a una parte degli alberi nelle aree verdi/OSM `natural=tree`.

## Diagnostica nell'app log (`city3d_debug.log`)

`FHuntixAndroidBridge::Diag` invia i tag `[VEG_DIAG]` direttamente ad Android:

- all'avvio: per ogni mesh, percorso, dimensioni, `minZ`, slot materiali e
  riepilogo `mesh reali: N/4`; se una mesh manca, riga `ERRORE: mesh ... NON
  CARICATA` con il percorso esatto atteso;
- a fine costruzione: conteggio istanze per variante, totale alberi/cespugli e
  posizione/scala/yaw della prima istanza di ciascuna variante;
- `vicino allo spawn (raggio 50m)`: numero di alberi/cespugli entro 50 m dal
  GeoOrigin (punto di spawn) e distanza/posizione dell'istanza più vicina.

`AppLog.kt` include `[VEG_DIAG]` e `[WORLD_MAT_DIAG]` nella whitelist
`focusedUnrealPrefixes`, altrimenti il filtro diagnostico dell'app scarta
queste righe prima di scriverle su disco.

Nessun fallback a coni o cilindri: una mesh mancante resta semplicemente vuota
e viene segnalata nel log.
