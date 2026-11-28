# CyPhonyr

Moteur audio de jeu 3D de **Cyngine** — C++20, MIT, bibliothèques statiques. Événements,
cue graphs et RTPC, virtualisation de voix pour mondes immenses (LWC), mixer hiérarchique avec
snapshots et ducking sidechain, musique interactive au sample près, spatialisation
binaurale/HOA/VBAP, acoustique géométrique et audio physique, SoundBanks `.cybank` autonomes
avec streaming à lecture anticipée.

CyPhonyr est **100 % autonome** : ses seules dépendances sont **CyDSP** (`CyDSP::CyDSP`, tout
le DSP : HRTF/NeuralHRTF/HOA/VBAP, Doppler, AcousticPaths/Rooms, Diffraction, Fdn/HybridReverb,
MultiBusGraph, Dynamics, ContactExciter, TruePeakMeter, SpscQueue…) et **CyAudioCore**
(`Devices` + `Files` uniquement, toujours avec `CYAUDIOCORE_BUILD_PLUGINS=OFF` : aucun
VST3/CLAP/LV2, aucun worker de plugins, aucune source DAW).

`CyKive`, `CyFold` et `Cyphys` ne sont **pas** nécessaires : ils se brancheront plus tard via
`ISoundBankCodec`, `IPayloadCompressor` et `IAcousticGeometryProvider`
(options `CYPHONYR_ENABLE_CYKIVE/CYFOLD/CYPHYS`, toutes à `OFF`).

## Cibles

| Cible | Contenu |
| --- | --- |
| `CyPhonyr::Core` | tout le moteur (rendu offline inclus) — dépend uniquement de `CyDSP::CyDSP` |
| `CyPhonyr::Device` | `AudioDeviceHost` (sortie matérielle), import/streaming de fichiers audio |
| `CyPhonyr::CyPhonyr` | `Core` + `Device` |
| `CyPhonyr::CyKive` / `CyFold` / `CyphysBridge` | squelettes de ponts optionnels (OFF) |

## Compilation

```powershell
python scripts/build.py                  # preset windows-x64-local : checkouts CyDSP/CyAudioCore voisins, tests ON
python scripts/validate.py --measure     # build + 8 suites de régression + mesures + install + projet consommateur
```

Avec des paquets installés : `cmake --preset windows-x64 -DCMAKE_PREFIX_PATH=<prefix>`, puis
`find_package(CyPhonyr 0.1 CONFIG REQUIRED)` et `target_link_libraries(jeu PRIVATE CyPhonyr::CyPhonyr)`.

## Règles d'or

* Callback audio : zéro `malloc`/`new`, zéro mutex, zéro I/O, zéro exception — prouvé par
  `tests/RealtimeAllocationRegression.cpp` (10 000 blocs complets, 0 allocation).
* Tous les tests tournent en offline déterministe (`renderOffline`), sans carte son.
* Positions Listener/Émetteurs en `double3` (LWC), converties en `float3` relatif au listener
  avant spatialisation et Doppler.

Documentation détaillée (en anglais) dans [docs/](docs/). Licence MIT, © 2026 MrMybal CyberAlien.
