HUNTIX - VEGETAZIONE LOW-POLY (OBJ)
====================================

Contenuto:
- Meshes/Tree_Pine.obj   : pino stilizzato, chioma a masse sfaccettate
- Meshes/Tree_Oak.obj    : albero a foglia larga, chioma non conica
- Meshes/Tree_Olive.obj  : ulivo stilizzato
- Meshes/Bush_Low.obj    : cespuglio
- Materials/Huntix_Vegetation.mtl : colori di riferimento per importatori OBJ

IMPORTAZIONE IN UNREAL ENGINE
1. Estrai la cartella Huntix_Vegetazione.
2. In Unreal Content Browser crea /Game/Huntix/Vegetation/Meshes.
3. Importa i quattro file OBJ (Import).
4. Attiva Combine Meshes solo se vuoi un singolo oggetto per file (consigliato: sì).
5. Crea/assegna materiali Unreal per tronco e fogliame: il file MTL è solo un riferimento colori
   e la conversione dei materiali dipende dalle opzioni/versione dell'importatore.
6. Verifica scala e orientamento nel livello; le mesh sono modellate con Z come asse verticale.

NOTE
- Pacchetto generato proceduralmente per questo progetto, senza dipendenze esterne.
- Sono mesh low-poly stilizzate, non scansioni fotorealistiche.
- Non sono ancora asset Unreal .uasset: vanno importate nell'editor e poi salvate nel progetto.
- Per Android: provare prima una scena con poche istanze e verificare materiali, ombre e LOD.
- Licenza: modelli originali generati per questa richiesta; nessuna texture o asset di terzi incluso.
