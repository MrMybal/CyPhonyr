---
id: events
title: Événements, cues et RTPC
description: Créer des comportements sonores réutilisables pilotés par le jeu.
section: Manuel
order: 4
sourceRevision: 1
parent: runtime
---

## Catalogue et instances {#catalog}

Construire un `EventCatalog` avec `EventRegistry` et le publier par `setCatalog()`, ou charger une banque d'événements. Le catalogue est immuable ; son remplacement laisse les instances existantes liées à leur catalogue d'origine.

`postEvent(EventId, emitter)` exécute les actions ordonnées et renvoie une `PlayingInstance` regroupant les voix de ses actions de cue. La conserver pour arrêter l'instance, remplacer ses RTPC ou la déplacer. Les identifiants comme `EventId{"Play_Footstep"}` utilisent un hachage FNV-1a stable sur 64 bits.

Les actions jouent/arrêtent les cues, définissent switches/états/RTPC, empilent/retirent les snapshots, changent les volumes et pilotent la musique. Vérifier la sortie de statut optionnelle si l'événement échoue.

## Graphes de cues {#cues}

`CueDesc` contient un tableau plat de nœuds, indices d'enfants et racine. `CueBuilder` facilite sa construction. Une cue définit aussi bus, priorité, groupe de concurrence, atténuation, envoi de réverbération, fondu d'entrée et spatialisation.

| Nœud | Comportement |
| --- | --- |
| `wave` | Son en RAM ou en streaming |
| `procedural` | Sinusoïde, bruit ou composante continue |
| `random` | Sélection pondérée ; `avoidRepeat` exclut les choix récents |
| `sequence` | Avancer au déclenchement ; boucler ou conserver le dernier enfant |
| `switchNode` | Sélection par switch d'émetteur/global, avec enfant par défaut |
| `blend` | Fondu à puissance égale selon un RTPC |
| `layer` | Jouer tous les enfants |

Volume/hauteur peuvent varier aléatoirement au déclenchement. L'état random/sequence persiste par cue, initialisé par `EngineConfig::randomSeed`. `ParameterBinding` relie une courbe RTPC au volume, à la hauteur, au passe-bas ou à la réverbération. Les valeurs statiques sont résolues au déclenchement ; les poids de blend et modulations sont actualisés à chaque image.

## Paramètres {#parameters}

Définir plages, valeurs par défaut et lissage avec `RtpcDesc`. La priorité est : instance, émetteur, puis globale. `setRtpc()` fixe une cible ; le lissage côté jeu et les rampes de gain/hauteur par échantillon évitent les changements brusques. La rampe audio par défaut dure 20 ms.

Les courbes proposent interpolations linéaire, exponentielle, logarithmique et spline monotone par morceaux. Les groupes de switches ont des valeurs par défaut. `setSwitch()` peut cibler un émetteur ; `setState()` est global. Pour un véhicule, utiliser un RTPC d'émetteur pour le régime et un switch pour le matériau de surface.
