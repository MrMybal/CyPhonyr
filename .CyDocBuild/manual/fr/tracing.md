---
id: tracing
title: Tracer avec CyInsightLib
description: Capturer les durées CPU et compteurs de CyPhonyr depuis votre application.
section: Manuel
order: 12
sourceRevision: 1
parent: runtime
---

## Activer et capturer {#enable}

Compiler avec `CYPHONYR_TRACE=ON`, ou utiliser le script du dépôt source :

```sh
python scripts/validate.py --trace
build/windows-x64-local-trace/Release/TraceCapture.exe build/example.cytrace
```

Linux utilise `build/linux-x64-local-trace/TraceCapture`. L'exemple produit 128 blocs
et écrit le fichier `.cytrace` indiqué. `python scripts/build.py --trace` compile
sans exécuter les suites de validation. Les traces utilisent un dossier séparé.

CyPhonyr réutilise la cible CyInsightLib de l'application ou un paquet 0.1.1 installé ;
sinon CMake récupère la version 0.1.1 (tag `v0.1.1`, commit
`bc844721f2c1be0d037cc506be4f7d0d921329a4`) dans son dépôt GitHub public. Un dépôt local hors
ligne peut être fourni par `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB`.

Quand CyDSP et CyAudioCore sont compilés depuis leurs sources (presets locaux), ils sont
aussi instrumentés et émettent dans la même session. CyAudioCore 0.2.1 enregistre
`CyAudioCore.AudioFileReader.*` / `AudioFileWriter.*` quand CyPhonyr lit ou écrit des
fichiers audio. CyDSP 0.4.7 instrumente `Gain`, `Biquad`, `RealFft` et `TimeStretch`, que
le rendu de CyPhonyr n'appelle pas aujourd'hui : aucune portée `CyDSP.` n'apparaît encore.
`CYPHONYR_TRACE_CYDSP=OFF` ou `CYPHONYR_TRACE_CYAUDIOCORE=OFF` en exclut un. Un paquet
installé garde le mode avec lequel il a été compilé.

## Session appartenant à l'application {#session}

L'application démarre `cyi::Session` avec une `cyi::Config` ; CyPhonyr y émet ses
événements. Un `config.file` vide active seulement le suivi en direct. Le programme
`examples/TraceCapture.cpp` montre démarrage, frontières d'images et arrêt. Le
travail s'exécute même si le démarrage de la capture échoue.

Appeler `session.Read()` sur un thread de contrôle/interface : cette méthode peut
allouer et verrouiller. Utiliser le collecteur de fond ou appeler `Pump()` depuis
le contrôle s'il est désactivé. Détruire le moteur et rejoindre ses workers audio
et de streaming avant `Stop()`. Garder un runtime partagé compatible commun à
l'application et à ses modules instrumentés ; Windows exige une seule
`CyInsightLib.dll` à côté de l'exécutable.

## Portées et valeurs {#metrics}

Les portées commençant par `CyPhonyr.` couvrent mises à jour, événements,
virtualisation, banques, rendu, mixage, musique, décodage spatial, streaming et
callbacks des périphériques. Seul CyPhonyr est instrumenté ; les traitements internes
des dépendances sont exclus. L'application conserve ses frontières d'images et
les noms de ses threads.

À l'intervalle de télémétrie (50 ms par défaut), les valeurs exposent nombres de voix,
nanosecondes par bloc, maximums de crête/RMS gauche-droite, limiteur, promotions/rétrogradations,
pertes de commandes/notifications et statistiques de flux. Les jauges indiquent le
dernier moteur publié lorsque plusieurs coexistent. Les portées sont séparées par
site et thread.

Un échec de callback produit un log d'erreur `CyPhonyr.Device`. Consulter
`Snapshot::dropped` de CyInsightLib pour repérer les tampons de trace saturés ; ce
compteur diffère des pertes de commandes du moteur. Augmenter les capacités des
anneaux/threads avant la session si nécessaire. L'instrumentation ajoute du travail
CPU même si les producteurs n'allouent pas et ne bloquent pas.

## Désactiver les traces {#disable}

`CYPHONYR_TRACE=OFF` est le mode par défaut : aucune recherche/récupération de
CyInsightLib, aucun lien au runtime et aucune évaluation des arguments de trace.
Recompiler pour changer de mode. `python scripts/validate.py` valide la configuration
normale sans instrumentation. Les paquets instrumentés exposent
`CyPhonyr_HAS_TRACE=ON` et exigent un paquet CyInsightLib compatible à leur consommation.
