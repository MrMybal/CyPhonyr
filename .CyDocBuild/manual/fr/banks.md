---
id: banks
title: Banques de sons et streaming
description: Regrouper le contenu, lire les sons longs et libérer les ressources.
section: Manuel
order: 8
sourceRevision: 1
parent: runtime
---

## Chaîne de contenu {#pipeline}

Construire `SoundBankData` avec sons, cues, événements, RTPC, switches, snapshots, groupes de concurrence et segments musicaux. `importSoundFile()` de Device importe l'audio. `saveBankFile()` écrit le format natif `.cybank` v1 avec CRC-32 par section et sauvegarde atomique.

Lire avec `loadBankFile()` sur un thread de chargement, puis appeler `engine.loadBank()` sur le thread de jeu. Vérifier chaque `Status`. Le chargement enregistre le contenu et fusionne cues/événements dans le catalogue immuable. Le codec natif n'exige ni CyKive ni CyFold.

`unloadBank()` arrête les instances des cues de la banque, retire les entrées du catalogue, retire sons/segments/snapshots et libère les pistes après acquittement. Continuer la [boucle de jeu et de rendu](doc:runtime#lifetime) pendant la libération différée.

## RAM ou streaming {#streaming}

`registerSound()` copie le PCM planaire dans des données préparées sur le thread de jeu. Utiliser la RAM pour les effets courts et pistes musicales. Les ambiances longues peuvent utiliser `SoundStorage::stream`, `registerStreamFile()` (Device) ou `registerStreamSound()` avec une `StreamSourceFactory` personnalisée.

Chaque voix ouvre sa propre source sur le thread de jeu. `StreamManager` remplit les anneaux SPSC anticipés sur son thread d'E/S ; le callback les consomme sans prendre le mutex d'E/S. Le remplissage synchrone est disponible pour les traitements hors ligne contrôlés.

Les flux sont rééchantillonnés à la fréquence du moteur avec hauteur et Doppler. Garder les fréquences sources entre la moitié et le double de celle du moteur pour la marge prévue. Le rapport unitaire utilise une copie directe. Consulter `streamStats()` et dimensionner les tampons selon la latence des sources.

## Interfaces d'extension {#extensions}

`ISoundBankCodec` remplace la sérialisation ; `IPayloadCompressor` fournit la compression. Injecter les implémentations sans cibles de pont. Les erreurs d'en-tête/CRC renvoient `format_error`, `version_mismatch` ou `checksum_mismatch` ; traiter les échecs avant de publier le contenu au moteur.
