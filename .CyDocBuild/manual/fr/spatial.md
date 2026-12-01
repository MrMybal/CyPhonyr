---
id: spatial
title: Audio spatial et acoustique
description: Choisir le rendu et relier géométrie et contacts physiques.
section: Manuel
order: 7
sourceRevision: 2
parent: runtime
---

## Modes de sortie {#outputs}

Définir `EngineConfig::outputMode` avant initialisation : `binaural`, `stereo`, `quad`, `surround51` ou `surround71`. Le nombre de canaux découle du réglage.

| Chemin | Comportement |
| --- | --- |
| Binaural proche | HRTF analytique ; aucune mesure externe requise |
| Binaural proche avec modèle CYHRTF02 | NeuralHRTF sous `neuralDistance` (4 000 cm par défaut) |
| Binaural éloigné sur bus HOA | Champ ACN/SN3D partagé, ordre jusqu'à 7 ; ordre 3 au-delà de 6 000 cm par défaut |
| Haut-parleurs | VBAP bidimensionnel ; LFE exclu du panoramique spatial |

Fournir les octets du modèle par `SpatializerConfig::neuralModel`. Prédictions/conception des filtres s'effectuent normalement sur un thread de travail ; la HRTF analytique est utilisée avant réception. Leur arrivée asynchrone empêche la reproductibilité bit à bit. La conception synchrone facilite les captures hors ligne mais ajoute un coût de rendu.

Les changements de mode utilisent un fondu. Le Doppler utilise les vitesses radiales source/auditeur et modifie la hauteur, y compris des flux. L'absorption de l'air ajoute un passe-bas dépendant de la distance. Les sources stéréo spatialisées sont réduites en mono.

## Géométrie {#geometry}

Implémenter `IAcousticGeometryProvider::traceOcclusion()` et éventuellement `queryRoom()` et `traceReflections()`. Installer avec `setAcousticProvider()` et conserver le fournisseur jusqu'au détachement ou à l'arrêt du moteur.

Les voix proches audibles sont parcourues à tour de rôle dans la limite de `AcousticConfig::raysPerUpdate` (64 par défaut). Les transmissions grave/médium/aigu déterminent gain/filtrage d'occlusion lissés. Une arête d'obstacle permet la diffraction. `setAcousticPortals()` relie les pièces ; celle de l'auditeur pilote la réverbération. Les premières réflexions par sources images ajoutent des trajets retardés et orientés par panoramique.

## Audio physique {#physics}

Enregistrer les `PhysicsMaterialDesc`, ajouter les `ImpactSoundRule` par paire de matériaux, puis transmettre les `ContactImpactEvent` sur le thread de jeu. Les contacts utilisent des unités dérivées du centimètre : impulsion en kg.cm/s (1 N.s = 100 kg.cm/s), vitesses en cm/s, force normale en kg.cm/s². Les impacts au-dessus du seuil déclenchent excitateur de contact et résonateur modal. Les contacts persistants dépassant le seuil de glissement produisent glissement/roulement ; une fin de contact ou 250 ms sans mise à jour les libère.

Les règles règlent seuils/réarmements et peuvent déclencher une cue avec le RTPC d'instance `physics_impulse`. Les voix de contact s'arrêtent lors de leur virtualisation. Mettre les contacts en file depuis le thread physique. CyphysBridge reste un squelette ; fournisseurs et transferts personnalisés sont déjà utilisables.
