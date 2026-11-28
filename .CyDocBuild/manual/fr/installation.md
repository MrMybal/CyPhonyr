---
id: installation
title: Compiler et installer
description: Configurer dépendances, cibles CMake et paquet installé.
section: Manuel
order: 1
sourceRevision: 1
parent: overview
---

## Prérequis {#requirements}

Utiliser CMake 3.24+, un compilateur C++20 et Python 3 pour les scripts. Les presets Windows utilisent Visual Studio 2022 ; ceux de Linux utilisent Ninja. Core requiert CyDSP 0.4.x. Device ajoute CyAudioCore 0.2.x, avec Devices et Files uniquement. Le développement utilise CyDSP 0.4.6 et CyAudioCore 0.2.0.

## Compilation {#build}

~~~sh
git clone https://github.com/MrMybal/CyPhonyr.git
cd CyPhonyr
~~~

Après installation des dépendances dans un préfixe commun, compiler sous Windows :

~~~sh
python scripts/build.py --preset windows-x64 --prefix-path /path/to/prefix --install
~~~

Sous Linux, utiliser `linux-x64`. Le préfixe contient les paquets installés des dépendances, pas leurs sources. Le script installe dans `build/install`.

Pour des sources de dépendances placées ailleurs :

~~~sh
python scripts/build.py --preset windows-x64 -D CYPHONYR_CYDSP_SOURCE_DIR=/path/to/CyDSP -D CYPHONYR_CYAUDIOCORE_SOURCE_DIR=/path/to/CyAudioCore --install
~~~

Les presets `windows-x64-local` et `linux-x64-local` attendent CyDSP et CyAudioCore deux niveaux au-dessus de la racine de CyPhonyr et activent les cibles de régression. Pour Core seul, ajouter `-D CYPHONYR_BUILD_DEVICE=OFF`.

## Consommer le paquet {#consume}

~~~cmake
find_package(CyPhonyr 0.1 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)
~~~

| Cible | Contenu |
| --- | --- |
| `CyPhonyr::Core` | Moteur et rendu hors ligne ; CyDSP |
| `CyPhonyr::Device` | Sortie matérielle et fichiers ; inclut Core |
| `CyPhonyr::CyPhonyr` | Core et Device si compilé |

Diriger `CMAKE_PREFIX_PATH` du consommateur vers l'installation. Inclure `<cyphonyr/CyPhonyr.h>`. Le lecteur installé est `share/CyPhonyr/Documentation/Documentation.html` ; conserver tout son dossier.

## Options et exemples {#options}

`CYPHONYR_BUILD_EXAMPLES`, `CYPHONYR_BUILD_TESTS` et `CYPHONYR_BUILD_MEASUREMENTS` valent OFF par défaut. Les exemples sont `LiveDevicePlayback`, `OfflineSpatialAndAcoustics`, `InteractiveMusicAndSnapshots` et `PhysicsImpactContactExciter`.

`CYPHONYR_ENABLE_CYKIVE`, `CYPHONYR_ENABLE_CYFOLD` et `CYPHONYR_ENABLE_CYPHYS` valent OFF par défaut. Ces squelettes de ponts exigent les paquets correspondants et renvoient `unsupported` pour les opérations non implémentées. Utiliser actuellement le codec natif ou vos propres interfaces.
