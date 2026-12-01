---
id: overview
title: CyPhonyr
description: Un moteur audio de jeu C++20 autonome pour les grands mondes.
section: Manuel
order: 0
sourceRevision: 2
---

## Choisir un point de départ {#start}

CyPhonyr 0.2.0 est une bibliothèque statique C++20 pour les développeurs de jeux et de moteurs. Elle réunit événements, gestion des voix, mixage, musique interactive et acoustique 3D. Produire le son sur un périphérique ou dans un tampon préalloué sans carte son.

1. [Compiler et installer](doc:installation#build) avec CySkalyr, CyDSP et CyAudioCore. Depuis la 0.1, lire d'abord [passer de la 0.1 à la 0.2](doc:installation#upgrade).
2. [Produire un premier son](doc:quickstart#first-sound) sans fichier externe.
3. [Intégrer la boucle de mise à jour](doc:runtime#frame-loop).
4. Ajouter les [événements](doc:events#catalog), la [musique](doc:music#segments), l'[audio spatial](doc:spatial#outputs) et les [banques](doc:banks#pipeline).

## Fonctionnalités {#features}

Les événements résolvent les graphes de cues en voix ; RTPC, switches et états les adaptent au jeu. Des milliers de voix virtuelles partagent un nombre limité de traitements physiques. Le mixer hiérarchique combine volumes des bus, snapshots, atténuation par les dialogues, réverbération et limiteur principal.

CyPhonyr utilise le repère et les unités de Cyngine via CySkalyr : +X avant, +Y droite, +Z haut, main gauche, 1 unité = 1 cm. Les positions mondiales sont des `cyskalyr::DVec3` en double précision jusqu'à leur conversion dans le repère de l'auditeur. HRTF binaurale, NeuralHRTF optionnel, ambisonie d'ordre supérieur et VBAP couvrent casques et sorties multicanales. La géométrie de l'hôte pilote occlusion, diffraction, portails et premières réflexions ; les contacts produisent impacts et glissements.

CyPhonyr dépend de CySkalyr (avec CySokl), de CyDSP et, pour les périphériques/fichiers, de CyAudioCore. Cyngine, CyKive, CyFold et Cyphys ne sont pas nécessaires ; les ponts optionnels restent des squelettes. Lire la [compatibilité et les limites](doc:troubleshooting#limits) avant l'intégration.

## Lecture et licence {#manual}

Utiliser l'arbre des pages ou Ctrl+K pour rechercher. Anglais et français partagent les adresses de pages et de sections. Le dossier exporté complet s'ouvre depuis les fichiers locaux. Consulter les [licences et dépendances](doc:licenses#application).
