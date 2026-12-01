# CyPhonyr — Plan d'Architecture & Spécification Complète

> **Document historique (plan de la 0.1).** Depuis la 0.2.0, CyPhonyr travaille dans le repère et les unités de Cyngine (+X avant, +Y droite, +Z haut, main gauche, centimètres) avec les types de CySkalyr : les `WorldPos`, `Vec3f` et `Quatf` cités ci-dessous n'existent plus (`cyskalyr::DVec3`, `Vec3`, `Quat`), et les distances en mètres sont désormais en centimètres. Voir [MigrationTo0.2.md](MigrationTo0.2.md) et [Architecture.md](Architecture.md).

> **Document de référence & brief d'implémentation** destiné à guider le développement complet de **CyPhonyr** (Moteur Audio de Jeu 3D de **Cyngine**), **100 % indépendant de base** : construit uniquement sur les librairies audio existantes **`CyDSP`** (`https://github.com/MrMybal/CyDSP`) et **`CyAudioCore`** (`https://github.com/MrMybal/CyAudioCore`, modules `Devices` et `Files` uniquement, sans la couche DAW/Plugins).
>
> **Indépendance & Intégrations ultérieures** : `CyPhonyr` ne dépend **pas** de `CyKive`, `CyFold`, `Cyphys`, `CyOrbe` ni `Cyngine` pour compiler, sauvegarder/charger ses SoundBanks ou passer 100 % de ses tests (Jalons 0 → 5). Il expose des interfaces propres (`ISoundBankCodec`, `IPayloadCompressor`, `IAcousticGeometryProvider`) permettant de brancher **plus tard** (en modules optionnels) **`CyKive`** (`CyKive`), **`CyFold`** (`CyFold`) et **`Cyphys`** une fois terminés.

---

## 1. Vision & Positionnement dans l'écosystème Cyngine

**CyPhonyr** est un moteur audio temps réel **orienté jeu vidéo (façon Wwise / FMOD / Unreal MetaSounds + Steam Audio)**, écrit en **C++20 standalone (licence MIT)**.

* **Zéro réinvention inutile** :
  * **`CyDSP::CyDSP`** fournit déjà tout le cœur numérique temps réel : **HRTF / NeuralHRTF, HOA7, VBAP, Doppler, `AcousticPaths`, `AcousticRooms`, `Diffraction`, `HybridReverb`, `FdnReverb`, `MultiBusGraph`, `SourceBatch`, `ContactExciter`, `Dynamics`, `TruePeakMeter`, `SpscQueue`**, avec SIMD x64/ARM64.
  * **`CyAudioCore::Devices`** (`miniaudio` → Windows WASAPI, Linux ALSA/Pulse/PipeWire, macOS CoreAudio, Android AAudio/OpenSLES) et **`CyAudioCore::Files`** (décodage/streaming read-ahead) fournissent la couche matérielle et fichiers — compilés avec **`CYAUDIOCORE_BUILD_PLUGINS=OFF`** (aucun plugin VST3/CLAP/LV2, aucun MIDI DAW, aucun worker process).
* **Ce que `CyPhonyr` apporte par-dessus** :
  1. **Events, Cue Graphs & RTPC** *(Random, Switch, Sequence, Blend, Layer, modulations temps réel)*.
  2. **Voice Pool & Virtualisation** *(milliers de sources en monde ouvert LWC → 32–128 voix physiques actives max, zéro allocation sur le thread audio)*.
  3. **Mixer Hiérarchique, Snapshots & Sidechain/Ducking** *(états `Underwater`, `InsideSpaceship`, `Combat`, `Pause`, ducking automatique des dialogues)*.
  4. **Musique Interactive** *(stems verticaux synchronisés au sample près + transitions horizontales quantisées beat/bar + stingers)*.
  5. **Spatialisation LWC, Acoustique Géométrique & Audio Physique** *(relatif Listener en `double`, occlusion/diffraction/reverb pilotées par raycasts `Cyphys`, impacts physiques alimentant `CyDSP::ContactExciter`)*.
  6. **SoundBanks & Streaming** *(sérialisation/versioning via `CyKive`, compression via `CyFold`, chargement RAM pour SFX courts + streaming disque pour musiques/ambiances)*.

---

## 2. Standards d'ingénierie (alignés sur `CyDSP` & `CyAudioCore`)

* **Langage & Build** : CMake **3.24+**, **C++20**, bibliothèques statiques portables exportées via `find_package(CyPhonyr CONFIG REQUIRED)`.
* **Plateformes cibles** : Windows x64, Linux x64, macOS (ARM64/x64), Android ARM64.
* **Règle d'or Temps Réel (Audio Thread Contract)** :
  * **Strictement zéro `malloc`/`new`/`free`**, **zéro mutex/lock bloquant**, **zéro I/O disque** et **zéro exception** dans le callback de rendu audio (`renderAudioBlock`).
  * Communication Game Thread ↔ Audio Thread 100 % lock-free via `cydsp::SpscQueue`, double-buffers de paramètres et pools fixes préalloués.
* **Mode Offline / Headless Déterministe** :
  * `renderOffline(AudioBuffer& out, size_t numFrames)` permet de faire tourner 100 % du moteur sans aucune carte son → tests automatisés, CI headless, rendu vidéo/cinématique et validation bit-à-bit.
* **Zéro téléchargement au configure CMake**, aucune dépendance externe en dehors des librairies **Cy-*** (`CyDSP`, `CyAudioCore`, et ponts optionnels `CyKive`, `CyFold`, `Cyphys`).
* **Validation opt-in** : `CYPHONYR_BUILD_TESTS`, `CYPHONYR_BUILD_MEASUREMENTS`, `CYPHONYR_SANITIZE_ADDRESS` (OFF par défaut).
* **Licence** : MIT, Copyright © 2026 MrMybal CyberAlien.

---

## 3. Architecture des Cibles CMake & Arborescence

### 3.1 Cibles exportées
| Cible CMake | Rôle | Dépendances |
| --- | --- | --- |
| `CyPhonyr::Core` | Moteur complet : Events/Cues/RTPC, VoicePool/Virtualisation, Mixer/Snapshots/Ducking, Musique interactive, Spatialisation LWC, Acoustique (`IAcousticGeometryProvider`), `PhysicsAudioDriver`, rendu offline. | `CyDSP::CyDSP` |
| `CyPhonyr::Device` *(ON par défaut)* | Pont sortie audio matérielle (`miniaudio`) & décodage/streaming fichiers audio via `CyAudioCore` (`CYAUDIOCORE_BUILD_PLUGINS=OFF`). | `CyPhonyr::Core`, `CyAudioCore::Devices`, `CyAudioCore::Files` |
| `CyPhonyr::CyKive` *(opt-in)* | Sérialisation & versioning (`.cykive` / JSON Git-friendly) des SoundBanks, Cues, Courbes RTPC, Mixer & Snapshots (compatible inspecteurs `CyGameSDK` / `CyUI`). | `CyPhonyr::Core`, `CyKive::CyKive` |
| `CyPhonyr::CyFold` *(opt-in)* | Compression/décompression rapide des payloads PCM/banques audio (profil `Structured` / `Balanced`). | `CyPhonyr::Core`, `CyFold::Core` |
| `CyPhonyr::CyphysBridge` *(opt-in)* | Implémentation de `IAcousticGeometryProvider` via raycasts `Visibility` de `Cyphys` + réception directe de `Cyphys::IContactListener` vers `PhysicsAudioDriver`. | `CyPhonyr::Core`, `Cyphys::Runtime` |
| `CyPhonyr::CyPhonyr` | Cible principale (`Core` + `Device`). | — |

### 3.2 Arborescence du dépôt
```text
CyPhonyr/
├── CMakeLists.txt
├── CMakePresets.json
├── LICENSE
├── README.md
├── README.fr.md
├── VERSION.md
├── .clang-format
├── .gitignore
├── cmake/
│   ├── CyPhonyrConfig.cmake.in
│   └── toolchains/
├── docs/
│   ├── Architecture.md
│   ├── RealtimeContract.md            # Zéro alloc, lock-free SPSC, budgets CPU
│   ├── EventsAndCueGraphs.md          # Conteneurs, RTPC, Switches, variations
│   ├── VoiceVirtualization.md         # Scoring LWC, voix virtuelles, concurrency/stealing
│   ├── AcousticsAndPhysicsAudio.md    # Raycasts Cyphys, Diffraction/Rooms, ContactExciter
│   ├── InteractiveMusic.md            # TempoMap, stems verticaux, transitions quantisées
│   ├── ConsumerHandoff.md             # Contrat prêt pour Cyngine / CyOrbe / CyGameSDK
│   └── Validation.md
├── include/
│   └── cyphonyr/
│       ├── CyPhonyr.h                 # Umbrella header
│       ├── core/
│       │   ├── CommandQueue.h         # Enveloppe lock-free SPSC (Game -> Audio & Audio -> Game)
│       │   ├── Hash.h                 # EventId / BusId / RtpcId / SwitchId 64-bit déterministes
│       │   ├── Status.h
│       │   ├── Types.h                # WorldPos (double3), Vec3 (float3), handles générationnels
│       │   └── Version.h
│       ├── events/
│       │   ├── CueNodes.h             # Wave, Random, Sequence, Switch, Blend, Layer, Procedural
│       │   ├── EventRegistry.h        # Catalogue immuable/swap-safe des définitions d'événements
│       │   ├── ParameterSystem.h      # RTPC globaux & par instance, courbes, Switch/State groups
│       │   └── PlayingInstance.h      # Handle d'instance (stop, fadeOut, setRtpc, setWorldPos)
│       ├── voices/
│       │   ├── Concurrency.h          # Groupes de concurrence & politiques de vol (Steal*)
│       │   ├── VoicePool.h            # Pool fixe zéro-alloc (voix physiques + voix virtuelles)
│       │   └── Virtualizer.h          # Scoring audibilité LWC + promotion/démotion sans clic
│       ├── mixer/
│       │   ├── BusTree.h              # Arbre de bus sur CyDSP::MultiBusGraph + Aux Sends
│       │   ├── Ducking.h              # Sidechain / Ducking automatique entre bus
│       │   ├── Snapshot.h             # AudioSnapshot empilables avec transitions lissées
│       │   └── Telemetry.h            # Niveaux RMS/TruePeak, voix actives/virtuelles, charge CPU
│       ├── music/
│       │   ├── InteractiveMusic.h     # Stems verticaux, transitions horizontales, Stingers
│       │   └── TempoMap.h             # BPM, signature rythmique, quantisation Beat/Bar/Grid
│       ├── spatial/
│       │   ├── AcousticEngine.h       # Interface IAcousticGeometryProvider + budget rayons/frame
│       │   ├── Listener.h             # WorldPos double3, orientation, vélocité, multi-listeners
│       │   ├── PhysicsAudioDriver.h   # ContactImpactEvent -> Cues ou CyDSP::ContactExciter
│       │   └── Spatializer.h          # Relatif Listener -> CyDSP HRTF/NeuralHRTF/HOA7/VBAP/Doppler
│       ├── banks/
│       │   ├── SoundBank.h            # Conteneur RAM + tables de streaming disque
│       │   ├── StreamManager.h        # Thread I/O read-ahead asynchrone (zéro blocage audio)
│       │   └── BankSerialization.h    # Cible CyPhonyr::CyKive (+ compression CyPhonyr::CyFold)
│       ├── device/
│       │   └── AudioDeviceHost.h      # Cible CyPhonyr::Device (CyAudioCore::Devices/Files)
│       ├── bridge/
│       │   └── CyphysBridge.h         # Cible CyPhonyr::CyphysBridge (raycasts & impacts)
│       └── engine/
│           └── AudioEngine.h          # Façade principale update(dt), renderOffline(), postEvent()
├── src/
│   ├── core/
│   ├── events/
│   ├── voices/
│   ├── mixer/
│   ├── music/
│   ├── spatial/
│   ├── banks/
│   ├── device/
│   └── bridge/
├── examples/
│   ├── OfflineSpatialAndAcoustics.cpp
│   ├── InteractiveMusicAndSnapshots.cpp
│   ├── PhysicsImpactContactExciter.cpp
│   └── LiveDevicePlayback.cpp
├── tests/
│   ├── Contracts.cpp                  # IDs stables, alignement, limites pool, contrats SPSC
│   ├── VoiceAndMixerRegression.cpp    # 2000 sources -> 32 voix, virtualisation, snapshots, ducking
│   ├── EventAndMusicRegression.cpp    # Random no-repeat, Switch, Blend RTPC, transitions beat/bar
│   ├── SpatialAcousticRegression.cpp  # LWC 10^8 km, Doppler, occlusion/diffraction, ContactExciter
│   ├── BanksAndStreamingRegression.cpp# SoundBanks, streaming asynchrone, CyKive/CyFold round-trip
│   ├── RealtimeAllocationRegression.cpp # Hook global operator new -> PROUVE 0 alloc dans le callback!
│   └── Measurements.cpp               # Coût CPU ms/block pour 64 voix HRTF + reverb + acoustique
├── scripts/
│   ├── build.py
│   ├── validate.py
│   └── build_android.py
└── third_party/
    └── manifest.json                  # Vide (dépend uniquement de CyDSP / CyAudioCore / Cy-*)
```

---

## 4. Spécifications Techniques Clés

### 4.1 Modèle de Threading & Zéro Allocation Temps Réel
* **Game Thread** : appelle `postEvent()`, `setEmitterTransform(WorldPos)`, `setRtpc()`, `setSwitch()`, `pushSnapshot()`, `update(dt)` (calcule les scores de virtualisation, planifie les rayons acoustiques amortis, pousse des commandes compactes dans le `cydsp::SpscQueue`).
* **Streaming I/O Thread** : alimente des ring-buffers préalloués en lecture anticipée pour les fichiers streamés depuis le disque (`CyAudioCore::Files`).
* **Audio Render Thread** : lit les commandes en attente sans bloquer, avance les voix physiques et les horloges virtuelles, appelle les processeurs `CyDSP` (`SpatialRendering`, `AcousticPaths`, `HybridReverb`, `MultiBusGraph`, `ContactExciter`), et écrit les métriques dans un snapshot atomique de télémétrie.
* **Vérification automatique** : `RealtimeAllocationRegression.cpp` installe un compteur sur `operator new` pendant l'exécution de `renderOffline()` et échoue immédiatement si **une seule allocation** survient sur le chemin audio !

### 4.2 Events, Cue Graphs & Paramètres RTPC
* Un **Event** déclenche une liste d'actions (`PlayCue`, `StopCue`, `SetSwitch`, `SetRtpc`, `PushSnapshot`, `TriggerStinger`).
* Un **Cue Graph** est un arbre compact compilé en tableau plat (cache-friendly) :
  * `WaveNode` (sample RAM ou stream), `RandomNode` (poids + historique anti-répétition), `SequenceNode`, `SwitchNode` (clé = `SwitchGroupId`), `BlendNode` (crossfade multi-couches piloté par RTPC ex. `engine_rpm`), `LayerNode`, `ProceduralNode` (oscillateur / granulateur / `CyDSP::ContactExciter`).
* **RTPC (Real-Time Parameter Controls)** : lissés sans zipper-noise côté audio thread, mappables via courbes (`Linear`, `Exp`, `Log`, `PiecewiseSpline`) vers gain, pitch, fréquence de coupure LPF/HPF, reverb send ou paramètres du `ContactExciter`.

### 4.3 Voice Pool, Concurrency & Virtualisation (Grands Mondes LWC)
* Capacités configurables à l'init : ex. `maxPhysicalVoices = 64`, `maxVirtualVoices = 4096`.
* Chaque voix active ou virtuelle reçoit un **score d'audibilité** déterministe basé sur : `priority`, atténuation de distance (calculée en `double` relatif au Listener puis convertie en `float`), occlusion et volume du bus.
* **Promotion / Démotion sans clic** : quand une voix passe de virtuelle à physique (ou inversement), un micro-fondu lissé de 5–15 ms élimine tout artefact sonore.
* **Concurrency Groups** : limite le nombre d'instances simultanées par catégorie (`MaxInstances`, `StealQuietest`, `StealFarthest`, `StealOldest`, `RejectNew`, `CooldownMs`).

### 4.4 Spatialisation 3D LWC, Acoustique Géométrique & Audio Physique
* **Précision LWC** : `Listener` et `AudioEmitter` stockent leurs positions en `WorldPos` (`double3`). Avant d'alimenter `CyDSP::SpatialRendering` et `CyDSP::Doppler`, le moteur calcule `relPos = float3(emitter.pos - listener.pos)` et `relVel` → précision sub-millimétrique même à 100 millions de km ou dans un vaisseau spatial mobile.
* **Modes de spatialisation** *(selon config sortie et distance)* :
  * Casque / VR : **HRTF / NeuralHRTF** (`CyDSP`) pour les sources proches et moyennes, bascule optionnelle en **HOA7** (Ambisonics ordre 7 décodé binauralement) pour les très nombreuses sources lointaines (coût constant quel que soit le nombre de sources !).
  * Enceintes 2.0 / 5.1 / 7.1 : **VBAP** (`CyDSP`).
* **Acoustique Géométrique (`IAcousticGeometryProvider`)** :
  * Budget strict de rayons par frame (ex. 32–128 rayons amortis en round-robin sur les sources audibles les plus proches).
  * Calcule l'occlusion directe (LPF + gain), la diffraction autour des obstacles (`CyDSP::Diffraction`), l'estimation de volume/matériaux de pièce (`CyDSP::AcousticRooms` / `AcousticPaths`) et pilote dynamiquement le `CyDSP::HybridReverb` / `FdnReverb`.
  * Le pont optionnel `CyPhonyr::CyphysBridge` connecte directement `IAcousticGeometryProvider` aux requêtes **`QueryComplexity::Visibility`** de **`Cyphys`**.
* **Audio Physique (`PhysicsAudioDriver`)** :
  * Consomme des `ContactImpactEvent` (`impulse`, `relativeNormalSpeed`, `tangentialSlideSpeed`, `materialA`, `materialB`, `worldPos`) provenant de `Cyphys::IContactListener`.
  * Génère des impacts réalistes sans répétition en modulant des Cues et/ou en excitant **`CyDSP::ContactExciter`** proportionnellement à l'énergie physique réelle (y compris les frottements/roulements continus !).

### 4.5 Musique Interactive
* `TempoMap` précis au sample près (évite toute dérive d'horloge entre les stems).
* **Couches verticales** (stems synchronisés qui montent/baissent en fondu selon l'état du jeu).
* **Transitions horizontales quantisées** (`Immediate`, `NextBeat`, `NextBar`, `ExitCue`) avec queues de réverbération (*post-exit tails*) propres et déclenchement de **Stingers** synchronisés.

---

## 5. Feuille de Route par Jalons (Exécution Séquentielle)

Chaque jalon doit compiler sans warnings critiques (`/W4` / `-Wall -Wextra`) et passer tous ses tests (en mode offline déterministe sans carte son) avant d'entamer le suivant.

### Jalon 0 — Socle Projet, Intégration `CyDSP` & `CyAudioCore` (`Devices/Files`)
* [ ] Initialiser le dépôt (`LICENSE` MIT © 2026 MrMybal CyberAlien, `CMakeLists.txt`, `CMakePresets.json`, export `CyPhonyrConfig.cmake`).
* [ ] Brancher `find_package(CyDSP CONFIG REQUIRED)` (ou `CYPHONYR_CYDSP_SOURCE_DIR`) et optionnellement `CyAudioCore::Devices` + `CyAudioCore::Files` (`CYAUDIOCORE_BUILD_PLUGINS=OFF`).
* [ ] Implémenter `core/Version.h`, `core/Types.h`, `core/Status.h`, `core/Hash.h`, `core/CommandQueue.h` (sur `cydsp::SpscQueue`), `engine/AudioEngine.h` (mode offline déterministe + `AudioDeviceHost` optionnel).
* **Validation** : `Contracts.cpp` (IDs, SPSC lock-free, rendu offline d'une onde test sans carte son).

### Jalon 1 — Voice Pool, Virtualisation, Concurrency & Mixer Hiérarchique
* [ ] Implémenter `voices/VoicePool.h`, `voices/Virtualizer.h`, `voices/Concurrency.h` (pool fixe, promotion/démotion anti-clic, règles `Steal*`).
* [ ] Implémenter `mixer/BusTree.h` (sur `CyDSP::MultiBusGraph`), `mixer/Snapshot.h` (transitions lissées), `mixer/Ducking.h` (sidechain), `mixer/Telemetry.h` (True-Peak Limiter & compteurs).
* **Validation** : `VoiceAndMixerRegression.cpp` (2 000 émetteurs → max 32 voix physiques, continuité temporelle des voix virtuelles, transitions de snapshots sans clic, ducking mesuré en dB).

### Jalon 2 — Events, Cue Graphs, RTPC & Musique Interactive
* [ ] Implémenter `events/ParameterSystem.h` (RTPC, courbes, Switch/State), `events/CueNodes.h` (`Wave`, `Random` no-repeat, `Sequence`, `Switch`, `Blend`, `Layer`, `Procedural`), `events/EventRegistry.h`, `events/PlayingInstance.h`.
* [ ] Implémenter `music/TempoMap.h` & `music/InteractiveMusic.h` (stems synchronisés au sample près, transitions quantisées beat/bar, stingers, callbacks `OnBeat`/`OnBar`).
* **Validation** : `EventAndMusicRegression.cpp` (vérification anti-répétition, crossfade RTPC lissé, alignement au sample près des transitions musicales).

### Jalon 3 — Spatialisation 3D LWC, Acoustique Géométrique & Audio Physique
* [ ] Implémenter `spatial/Listener.h` (`WorldPos` `double3`, multi-listeners) et `spatial/Spatializer.h` (relatif Listener → `CyDSP` HRTF / NeuralHRTF / HOA7 / VBAP + Doppler).
* [ ] Implémenter `spatial/AcousticEngine.h` (`IAcousticGeometryProvider` + budget de rayons amortis → Occlusion, `CyDSP::Diffraction`, `CyDSP::AcousticRooms`, `CyDSP::AcousticPaths`, `CyDSP::HybridReverb`).
* [ ] Implémenter `spatial/PhysicsAudioDriver.h` (`ContactImpactEvent` → Cues / `CyDSP::ContactExciter` avec synthèse d'impact et de frottement continu).
* **Validation** : `SpatialAcousticRegression.cpp` (précision LWC à `10^8` km, différence de niveau/spectre avec mur occluant vs ouvert, énergie de sortie `ContactExciter` proportionnelle à l'impulsion).

### Jalon 4 — SoundBanks Autonomes, Streaming Disque & Interfaces d'Extension
* [ ] Implémenter `banks/SoundBank.h` (codec binaire `.cybank` autonome intégré + interfaces pluggables `ISoundBankCodec` et `IPayloadCompressor` pour futurs ponts `CyKive` / `CyFold`) et `banks/StreamManager.h` (chargement RAM SFX courts + thread I/O read-ahead ring-buffer pour musiques/ambiances sans xrun).
* [ ] Préparer les squelettes de cibles optionnelles *(désactivées par défaut tant que `CyKive`, `CyFold` et `Cyphys` ne sont pas finalisés)* :
  * `CyPhonyr::CyKive` (`CYPHONYR_ENABLE_CYKIVE=OFF`, futur pont vers `CyKive`)
  * `CyPhonyr::CyFold` (`CYPHONYR_ENABLE_CYFOLD=OFF`, futur pont vers `CyFold`)
  * `CyPhonyr::CyphysBridge` (`CYPHONYR_ENABLE_CYPHYS=OFF`, futur pont raycasts `Visibility` & `IContactListener`)
* **Validation** : `BanksAndStreamingRegression.cpp` (streaming continu sans underrun, round-trip complet SoundBank `.cybank` autonome, tests d'injection de mocks sur `ISoundBankCodec`, `IPayloadCompressor` et `IAcousticGeometryProvider` — **100 % autonome sans `CyKive`/`CyFold`/`Cyphys`**).

### Jalon 5 — Preuve Zéro-Allocation Temps Réel, Benchmarks & Handoff **Cyngine**
* [ ] Implémenter `tests/RealtimeAllocationRegression.cpp` (override de `operator new` prouvant **0 allocation dynamique** sur 10 000 blocs audio complets avec 64 voix spatiales + acoustique + snapshots + musique).
* [ ] Implémenter `tests/Measurements.cpp` (temps moyen & p99 du callback audio en µs pour 64 voix HRTF + HOA7 + reverb, marge temps réel à 48 kHz / 256 samples).
* [ ] Finaliser `scripts/build.py`, `scripts/validate.py`, `scripts/build_android.py`, les 4 exemples dans `examples/` et `docs/ConsumerHandoff.md` (prêt pour **`Cyngine`**, **`CyOrbe`** et **`CyGameSDK`**).

---

## 6. Consignes Opérationnelles pour l'Agent d'Implémentation

1. **Ne jamais dupliquer `CyDSP` ni `CyAudioCore`** : inspecter directement les headers réels de `CyDSP` (`include/cydsp/`) et `CyAudioCore` (`include/cyaudio/`) avant de coder les adaptateurs. Utiliser exclusivement les processeurs de `CyDSP` pour le DSP/spatial/acoustique/reverb/ContactExciter et `CyAudioCore::Devices/Files` pour la carte son et les fichiers.
2. **Ne jamais embarquer la partie DAW** : `CyPhonyr` ne doit jamais linker `CyAudioCore::Plugins`, MIDI ou le plugin worker (`CYAUDIOCORE_BUILD_PLUGINS=OFF`).
3. **Zéro allocation dans le callback audio** : maintenir et exécuter `RealtimeAllocationRegression.cpp` dès que le VoicePool existe.
4. **Tests autonomes sans matériel audio** : 100 % des tests de régression doivent tourner en mode offline déterministe (`renderOffline`) avec des signaux synthétiques générés en mémoire (impulsions, sinus, bruit filtré) afin de passer sur toute machine / CI sans carte son.
5. **Avancer jalon par jalon** : compiler sans warnings critiques et passer 100 % des tests du jalon `N` avant d'ouvrir le jalon `N+1`.
