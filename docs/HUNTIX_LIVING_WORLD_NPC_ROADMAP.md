# HUNTIX – Fase futura: Living World / NPC intelligenti

> **Stato:** REGISTRATA (obiettivo futuro). **NON implementare ora.**
> **Data registrazione:** 2026-12-11
> **Prerequisito obbligatorio:** completare e verificare il sistema delle case (ingresso, interni, interazioni e animazioni) prima di iniziare qualunque implementazione di questa fase.

## Vincolo operativo

- Questa è una specifica di roadmap/documentazione.
- **Nessuna implementazione** in questa fase di registrazione.
- **Nessuna modifica** al codice/sistemi esistenti e funzionanti.
- Lo sviluppo potrà iniziare solo dopo verifica completa del sistema case.

## Obiettivo futuro

Realizzare un sistema di **NPC intelligenti e autonomi**, ispirato a comportamenti avanzati (riferimento: GTA 6), integrato nel mondo Huntix senza rompere il loop principale (caccia alle uova / mondo vivo).

## Funzionalità desiderate

1. **Memoria persistente**: gli NPC ricordano gli incontri precedenti con il giocatore.
2. **Riconoscimento**: riconoscono il giocatore, i suoi abiti e, dove possibile, i suoi veicoli.
3. **Reazioni contestuali**: si accorgono se vengono osservati, seguiti, minacciati o aiutati.
4. **Relazioni personali**: amicizie, antipatie, rapporti familiari e conoscenze tra NPC.
5. **Dialoghi dinamici**: conversazioni che tengono conto degli eventi e delle esperienze precedenti.
6. **Vita autonoma**: gli NPC svolgono attività quotidiane indipendentemente dal giocatore.
7. **Memoria degli eventi**: aggressioni, furti, incidenti e altri avvenimenti possono influenzare il comportamento futuro.
8. **Mondo persistente**: gli eventi importanti continuano ad avere conseguenze anche quando il giocatore si allontana.

## Requisiti tecnici

- Target: **Unreal Engine 5.4.4**, **Android**, dispositivi con **risorse limitate**.
- Architettura **modulare**.
- **Memoria persistente leggera** (stato NPC/eventi compatto, salvabile/serializzabile, budget mobile).
- **Simulazione LOD per distanza**:
  - NPC lontani: simulazione semplificata (schedule/stato a basso costo, tick ridotto o simulazione a slot).
  - NPC vicini al giocatore: AI completa (percezione, decisione, animazione, dialogo, reazione contestuale).
- Integrazione con sistemi esistenti solo quando la fase sarà avviata (bridge Android↔Unreal, persistenza, world streaming/chunk).
- Nessun impatto sul frame budget mobile quando la feature è inattiva/non implementata.

## Note di progettazione (da dettagliare nella fase di implementazione)

- Separare: dati identità NPC, memoria relazionale, stato routine, memoria eventi, layer dialogo.
- Definire budget massimi (NPC attivi completi, NPC simulati leggeri, dimensione stato persistito).
- Prevedere fallback deterministico/semplice per device low-end.
- Collegare gli eventi NPC al mondo di gioco in modo coerente con il Mandato Huntix (riflesso sulla caccia alle uova solo dove ha senso, senza canali paralleli).

## Posizione in roadmap

**Fase successiva al completamento del sistema delle case** (dopo verifica di: ingresso, interni, interazioni e animazioni). Fino ad allora: solo documentazione, nessun codice.
