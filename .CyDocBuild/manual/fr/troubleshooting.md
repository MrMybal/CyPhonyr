---
id: troubleshooting
title: Dépannage et limites
description: Diagnostiquer silence, ruptures de flux et limites d'intégration.
section: Manuel
order: 10
sourceRevision: 1
parent: overview
---

## Aucun son {#silence}

Vérifier initialisation, chargement des banques et statuts des événements. Faire correspondre identifiants et contenu chargé. Appeler `update()` avant le rendu, allouer assez de trames et respecter `outputChannels()`.

Pour la sortie matérielle, vérifier ouverture/démarrage et accord des fréquences. Le backend `--null` n'émet volontairement aucun son matériel. Pour une source spatiale muette, examiner distance, atténuation, gain du bus, état physique/virtuel et concurrence. Essayer une cue procédurale non spatiale pour isoler la sortie du contenu.

## Coupures ou opérations rejetées {#dropouts}

Lire la télémétrie après `update()`. Les ruptures de flux indiquent des données anticipées insuffisantes : examiner débit, tampons et planification des E/S. Les pertes de commandes indiquent une surcharge : réduire les actualisations redondantes ou agrandir la capacité préparée. Pour `capacity_exceeded`, réduire le contenu ou augmenter les limites avant initialisation. Les ressources retirées restent indisponibles jusqu'à l'acquittement du rendu puis une mise à jour.

## Compatibilité et limites {#limits}

Windows x64/MSVC et Linux x64/GCC sont les cibles établies. macOS, Android et Clang ne sont pas validés pour cette version ; un script et un preset Android sont fournis. Tester la sortie matérielle avec votre périphérique réel.

NeuralHRTF reçoit les filtres de façon asynchrone et n'est pas reproductible bit à bit. Pour les captures hors ligne reproductibles, utiliser la HRTF analytique ou la conception neurale synchrone en tenant compte du coût de rendu ajouté. Les voix spatiales réduisent la stéréo en mono. Les premières réflexions utilisent le panoramique plutôt que la HRTF. Les voix de contact s'arrêtent lors de leur virtualisation.

Le retrait de segments musicaux/snapshots actifs déclenche leur fondu immédiatement sans attendre une frontière musicale. Les ponts CyKive, CyFold et Cyphys sont des squelettes renvoyant `unsupported` pour les opérations non implémentées.

## Signaler un problème {#issues}

Utiliser le [suivi des problèmes](https://github.com/MrMybal/CyPhonyr/issues). Indiquer version, plateforme/compilateur, mode de sortie, statuts et exemple minimal reproductible. Décrire comportements attendu et observé sans joindre de ressources privées ou de configuration locale.
