---
id: music
title: Musique interactive
description: Synchroniser pistes, transitions et stingers sur la grille des échantillons.
section: Manuel
order: 6
sourceRevision: 1
parent: runtime
---

## Segments et pistes {#segments}

`MusicSegmentDesc` contient jusqu'à huit pistes en RAM, une carte de tempo, une durée en temps, une cue de sortie, un indicateur de boucle et un bus. Enregistrer avec `registerMusicSegment()` et démarrer par `playMusic()`. Les pistes partagent l'horloge d'un lecteur et restent synchrones à l'échantillon près.

`setMusicStemVolume(index, dB, fadeMs)` fait évoluer une couche progressivement et persiste entre les segments. Préparer durées et alignements musicaux cohérents. Consulter `InteractiveMusicAndSnapshots` pour un exemple complet.

## Planification {#transitions}

`TempoMap` convertit directement les temps en trames absolues, sans dérive cumulative d'arrondi. Elle gère changements de tempo/mesure et propose `nextBeatFrame()`, `nextBarFrame()` et `barBeatAt()`.

`transitionMusic()` choisit cible, synchronisation et durées de fondu. `MusicSync` accepte `immediate`, `nextBeat`, `nextBar` et `exitCue`. Le bloc audio est découpé à l'échantillon exact. Le lecteur précédent peut continuer en queue avec fondu ; jusqu'à deux queues sont possibles.

`triggerStinger()` planifie un son ponctuel à la frontière choisie. `stopMusic(fadeMs)` applique le fondu des lecteurs. Un stinger est un son ; un segment regroupe des pistes synchronisées.

## Notifications et retrait {#callbacks}

`setMusicCallback()` reçoit les notifications de temps, mesures et segments sur le thread de jeu pendant `update()`, avec leur trame audio absolue. Leur livraison arrive à une image ultérieure ; utiliser la valeur de trame pour une synchronisation exacte.

`unregisterMusicSegment()` applique un fondu aux lecteurs utilisant le segment, attend l'acquittement audio et libère ses pistes. Ce retrait n'attend ni temps ni mesure. Décharger une banque retire aussi segments et snapshots. Continuer rendu et mises à jour pendant la libération différée.
