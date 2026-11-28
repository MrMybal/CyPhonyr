---
id: voices
title: Voix et mixage
description: Budgéter les voix, gérer la concurrence et régler le mixage.
section: Manuel
order: 5
sourceRevision: 1
parent: runtime
---

## Voix physiques et virtuelles {#virtualization}

Les valeurs par défaut sont 64 voix physiques, 4 096 enregistrements de voix et 8 192 émetteurs. Les voix physiques possèdent les emplacements DSP. Les voix virtuelles conservent leur horloge et reprennent à la position courante lors de leur promotion.

Chaque `update()` classe les voix selon audibilité et priorité. Celles sous le seuil de -70 dB restent virtuelles. L'hystérésis favorise les voix déjà physiques. Les fondus de promotion/rétrogradation durent 10 ms par défaut. Régler capacités et `VirtualizerConfig` avant initialisation.

## Concurrence {#concurrency}

`ConcurrencyGroupDesc` limite les instances et fixe délais de réarmement et fondus de remplacement. Les politiques sont `rejectNew`, `stealOldest`, `stealQuietest` et `stealFarthest`. La politique `stealQuietest` peut rejeter un nouveau son plus faible. La saturation globale peut renvoyer `capacity_exceeded` ; traiter les échecs au démarrage.

## Bus, snapshots et ducking {#mixer}

SFX, Music, Dialogue, Ambience, UI et Reverb sont reliés à Master par défaut. Master possède un limiteur ; Reverb utilise un FDN. `MixerDesc` définit parents, envois et règles de ducking à l'initialisation.

`setBusVolume()` applique une rampe de gain. `registerSnapshot()` définit écarts de volume et changements de passe-bas ; `pushSnapshot()` et `popSnapshot()` effectuent leurs fondus. Les volumes empilés s'ajoutent en dB pondérés ; les filtres retiennent la plus basse coupure logarithmique pondérée. `unregisterSnapshot()` effectue le fondu puis retire les données.

Le ducking mesure un bus sidechain et lisse le gain avec attaque/relâchement. Dialogue atténue Music de 9 dB par défaut. Utiliser les snapshots pour pause/état sous-marin et le ducking pour préserver les dialogues.

## Télémétrie {#telemetry}

Lire `telemetry()` sur le thread de jeu après `update()` : états/modes des voix, crête vraie/RMS, limiteur, ducking, durées de blocs, pertes de commandes et ruptures de flux. `streamStats()`, `acousticStats()` et `physicsAudioStats()` détaillent les sous-systèmes.

Pour les pertes de commandes, réduire le trafic ou agrandir la file préparée. Pour les ruptures de flux, inspecter E/S et lecture anticipée avant d'augmenter le nombre de voix physiques.
