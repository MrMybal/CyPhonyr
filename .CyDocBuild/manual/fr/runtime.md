---
id: runtime
title: Exécution et threads
description: Relier mises à jour du jeu, rendu audio et durée de vie des ressources.
section: Manuel
order: 3
sourceRevision: 2
parent: overview
---

## Propriété des threads {#threads}

Utiliser un seul producteur de jeu/contrôle et un seul consommateur audio. Des files SPSC sans verrou transmettent commandes, notifications et télémétrie. Initialiser et arrêter avec le thread audio arrêté.

| Thread | Responsabilités |
| --- | --- |
| Jeu | Enregistrer le contenu ; créer les émetteurs ; définir les paramètres ; appeler `update(dt)` |
| Audio | Appeler `renderAudioBlock(out)` ou `renderOffline(buffer, frames)` |
| Chargement | Lire/écrire les banques et importer l'audio ; transmettre les données au thread de jeu |
| Physique | Mettre les contacts en file pour que le thread de jeu appelle `onContact()` |

Le chemin audio utilise une mémoire préparée et ne doit ni allouer, ni verrouiller, ni effectuer d'E/S, ni lever d'exception. Préparer tampons et DSP au préalable. Le rendu renvoie un `Status` ; traiter les erreurs hors du callback.

## Image de jeu {#frame-loop}

Définir transformations des auditeurs/émetteurs et paramètres de jeu, transmettre les contacts en attente, puis appeler `update(dt)`. Cette méthode classe les voix, traite le budget acoustique, actualise les modulations, distribue les notifications et libère les ressources acquittées.

Les positions sont des `cyskalyr::DVec3` en centimètres, dans le repère de Cyngine (+X avant, +Y droite, +Z haut). Transmettre les positions mondiales sans les réduire en float. Le moteur soustrait en double, passe dans le repère de l'auditeur, puis convertit en float. Les vitesses sont des `cyskalyr::Vec3` en cm/s et les orientations des `cyskalyr::Quat`. Jusqu'à quatre auditeurs sont pris en charge.

~~~cpp
// Thread de jeu ; les transformations viennent de l'hote.
engine.setListener(0, {.orientation = cameraRot, .position = cameraPos, .velocity = cameraVel});
engine.setRtpc(cyphonyr::RtpcId{"engine_rpm"}, rpm, vehicleEmitter);
engine.update(dt);
const auto levels = engine.telemetry();
~~~

## Sortie et durée de vie {#lifetime}

`renderAudioBlock()` remplit un bloc de `outputChannels()` canaux. Les callbacks sont découpés en portions de `blockFrames` au maximum. `renderOffline()` exige un tampon préalloué suffisamment grand.

`unregisterSound()`, `unregisterSnapshot()` et `unregisterMusicSegment()` retirent les ressources via le thread audio. Snapshots et segments actifs disparaissent progressivement avant acquittement. Continuer rendu et `update()` pour terminer la libération ; ne pas supposer les identifiants immédiatement réutilisables.

Un fournisseur de géométrie doit vivre plus longtemps que le moteur ou être détaché par `setAcousticProvider(nullptr)`. Arrêter le périphérique avant `shutdown()`. Consulter pertes et ruptures de flux dans la [télémétrie](doc:voices#telemetry).
