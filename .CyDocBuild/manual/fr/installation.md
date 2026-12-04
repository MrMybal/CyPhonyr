---
id: installation
title: Compiler et installer
description: Configurer dépendances, cibles CMake et paquet installé.
section: Manuel
order: 1
sourceRevision: 3
parent: overview
---

## Prérequis {#requirements}

Utiliser CMake 3.24+, un compilateur C++20 et Python 3 pour les scripts. Les presets Windows utilisent Visual Studio 2022 ; ceux de Linux utilisent Ninja. Core requiert CySkalyr 0.12.0 ou ultérieur (qui apporte CySokl 0.3.1) et CyDSP 0.4.7 ou une 0.4.x ultérieure. Device ajoute CyAudioCore 0.2.1 ou une 0.2.x ultérieure, avec Devices et Files uniquement. Le développement utilise CySkalyr 0.12.0, CySokl 0.3.1, CyDSP 0.4.7 et CyAudioCore 0.2.1. Windows x64 est validé avec MSVC et clang-cl, Linux x64 avec GCC 13 et Clang 18 ; Android arm64 se compile avec le NDK r27.

## Compilation {#build}

~~~sh
git clone https://github.com/MrMybal/CyPhonyr.git
cd CyPhonyr
~~~

Après installation des dépendances dans un préfixe commun, compiler sous Windows :

~~~sh
python scripts/build.py --preset windows-x64 --prefix-path /path/to/prefix --install
~~~

Sous Linux, utiliser `linux-x64`. Le préfixe contient les paquets installés des dépendances (CySokl, CySkalyr, CyDSP, CyAudioCore), pas leurs sources. Le script installe dans `build/install`.

Pour des sources de dépendances placées ailleurs :

~~~sh
python scripts/build.py --preset windows-x64 -D CYPHONYR_CYDSP_SOURCE_DIR=/path/to/CyDSP -D CYPHONYR_CYAUDIOCORE_SOURCE_DIR=/path/to/CyAudioCore --install
~~~

Les presets `windows-x64-local` et `linux-x64-local` attendent CyDSP et CyAudioCore deux niveaux au-dessus de la racine de CyPhonyr, CySokl et CySkalyr à côté d'elle, et activent les cibles de régression. Pour Core seul, ajouter `-D CYPHONYR_BUILD_DEVICE=OFF`.

## Consommer le paquet {#consume}

~~~cmake
find_package(CyPhonyr 0.2 CONFIG REQUIRED)
target_link_libraries(game PRIVATE CyPhonyr::CyPhonyr)
~~~

| Cible | Contenu |
| --- | --- |
| `CyPhonyr::Core` | Moteur et rendu hors ligne ; CySkalyr et CyDSP |
| `CyPhonyr::Device` | Sortie matérielle et fichiers ; inclut Core |
| `CyPhonyr::CyPhonyr` | Core et Device si compilé |

Diriger `CMAKE_PREFIX_PATH` du consommateur vers l'installation et vers les préfixes de CySkalyr et CySokl. Les types de CySkalyr apparaissent dans l'API : lier la même compilation de CySkalyr (statique ou partagée) que le reste du processus. Inclure `<cyphonyr/CyPhonyr.h>`. Le lecteur installé est `share/CyPhonyr/Documentation/Documentation.html` ; conserver tout son dossier.

## Options et exemples {#options}

`CYPHONYR_BUILD_EXAMPLES`, `CYPHONYR_BUILD_TESTS` et `CYPHONYR_BUILD_MEASUREMENTS` valent OFF par défaut. Les exemples sont `LiveDevicePlayback`, `OfflineSpatialAndAcoustics`, `InteractiveMusicAndSnapshots` et `PhysicsImpactContactExciter`.

`CYPHONYR_ENABLE_CYKIVE`, `CYPHONYR_ENABLE_CYFOLD` et `CYPHONYR_ENABLE_CYPHYS` valent OFF par défaut. Ces squelettes de ponts exigent les paquets correspondants et renvoient `unsupported` pour les opérations non implémentées. Utiliser actuellement le codec natif ou vos propres interfaces.

## Passer de la 0.1 à la 0.2 {#upgrade}

La version 0.2 adopte le repère et les unités de Cyngine. L'API ne convertit rien : convertir les valeurs une seule fois, là où elles entrent dans l'application.

| Sujet | 0.1 | 0.2 |
| --- | --- | --- |
| Axes | +X avant, +Y gauche, +Z haut, main droite | +X avant, +Y droite, +Z haut, main gauche |
| Longueurs, vitesses | mètres, m/s | centimètres, cm/s |
| Physique | N.s, N | kg.cm/s, kg.cm/s² (×100) ; RTPC `physics_impulse` ×100 |
| Types | `WorldPos`, `Vec3f`, `Quatf`, `yawRotation()` | `cyskalyr::DVec3`, `cyskalyr::Vec3`, `cyskalyr::Quat`, `Quat::fromAxisAngle()` |
| Banques | `.cybank` format 1 | format 2 ; le format 1 est refusé avec `version_mismatch` |

Les distances de la configuration et du contenu sont 100 fois plus grandes : atténuation par défaut de 100 à 20 000 cm, `neuralDistance` 4 000 cm, `hoaDistance` 6 000 cm, `speedOfSound` 34 300 cm/s. `AcousticRoomInfo::volume` (cm³), `AcousticRoomInfo::surfaceArea` (cm²) et `AcousticPortalDesc::length` (cm) remplacent les membres nommés d'après le mètre. Initialiser `ListenerState` et `EmitterState` avec des initialiseurs désignés. Reconstruire toutes les banques avec la 0.2. À graine égale, les nœuds Random tirent une autre séquence qu'en 0.1.
