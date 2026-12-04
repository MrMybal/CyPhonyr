# Versions de CyPhonyr

## 0.2.3 — 2026-12-04

Mise à jour des dépendances. Aucun changement d'API, de format de fichier ni de comportement.

* Requiert CySkalyr 0.12.0+ (`find_package`, le `CyPhonyrConfig.cmake` installé, `scripts/deps.py` et la suite `CySkalyrLink`). CySokl reste en 0.3.1, CyDSP en 0.4.7 et CyAudioCore en 0.2.1. Validé avec CySkalyr `a1414a4` (0.12.0), CySokl `a2a6c2d` (0.3.1), CyDSP `9eb42b9` et CyAudioCore `4324ee3` ; tous les préfixes `build/deps/` ont été reconstruits à partir de ces commits.
* CySkalyr 0.12.0 ne change aucun résultat de la 0.11 et CyPhonyr produit les mêmes bits : les empreintes des 19 scènes hors ligne sont celles de la 0.2.1 sous MSVC, GCC et Clang. CyPhonyr n'utilise pas encore les nouveaux types `Vec3A` / `Vec3Wide`.
* Le squelette du pont `CyPhonyr::CyKive` (désactivé par défaut) se compile et passe les suites avec CyKive 0.5.0 construit sur les mêmes CySkalyr et CySokl.

## 0.2.2 — 2026-12-04

Mise à jour des dépendances. Aucun changement d'API, de format de fichier ni de comportement.

* Requiert CySkalyr 0.11.1+ (qui apporte CySokl 0.3.1+), CyDSP 0.4.7+ et, pour Device, CyAudioCore 0.2.1+ (`find_package`, le `CyPhonyrConfig.cmake` installé et `scripts/deps.py`, qui compare désormais aussi le numéro de correctif). Validé avec CySokl `b9a4545` (0.3.1), CySkalyr `24ba251` (0.11.1), CyDSP `9eb42b9` (0.4.7) et CyAudioCore `4324ee3` (0.2.1).
* La trace optionnelle épingle CyInsightLib 0.1.1 (tag `v0.1.1`, commit `bc84472`, dépôt désormais public) et demande 0.1.1 à un paquet installé. La récupération est déclarée avec `OVERRIDE_FIND_PACKAGE` : les dépendances compilées dans le même arbre trouvent le même runtime.
* Avec `CYPHONYR_TRACE=ON`, CyDSP et CyAudioCore compilés depuis leurs sources sont aussi instrumentés (`CYPHONYR_TRACE_CYDSP`, `CYPHONYR_TRACE_CYAUDIOCORE`, activés par défaut) et émettent dans la même session. Le rendu de CyPhonyr n'appelle aucune des quatre classes CyDSP instrumentées par la 0.4.7 : seules les portées fichiers de CyAudioCore apparaissent aujourd'hui à côté de celles de CyPhonyr. Les paquets installés gardent le mode avec lequel ils ont été compilés.
* Le squelette du pont `CyPhonyr::CyKive` (désactivé par défaut) se compile et passe les suites avec CyKive 0.4.1 construit sur les mêmes CySkalyr et CySokl.

## 0.2.1 — 2026-12-01

Validation avec CySkalyr 0.10.0. Aucun changement d'API, de format de fichier ni de comportement.

* Validé avec CySkalyr 0.10.0 (`cb58923`) et CySokl `6893421` : 10 suites sur 10 et 0 warning dans les 13 variantes. Les empreintes des 19 scènes hors ligne sont celles de la 0.2.0 avec MSVC et GCC. CyPhonyr n'appelle aucune des deux fonctions de pose que la 0.10.0 modifie.
* Coût CPU du rendu avec CySkalyr 0.10.0 et 0.8.0, mêmes sources, passages alternés : p50 entre −1,6 % et +0,7 % (bruit de mesure).
* Le squelette du pont `CyPhonyr::CyKive` (désactivé par défaut) se configure, se compile et passe les suites avec CyKive 0.4.0 construit sur les mêmes CySkalyr et CySokl.

## 0.2.0 — 2026-12-01

Portage sur CySkalyr, la bibliothèque mathématique commune de Cyngine. **Changements incompatibles** : voir le [guide de migration](docs/MigrationTo0.2.md).

* Un seul repère et une seule unité pour toutes les bibliothèques Cyngine : +X avant, **+Y droite**, +Z haut, main gauche, **1 unité = 1 cm** (0.1 : +Y gauche, main droite, mètres). Grandeurs physiques en unités dérivées du centimètre (impulsion kg.cm/s, force kg.cm/s²) : le RTPC `physics_impulse` vaut 100 fois sa valeur précédente. La seule conversion est interne, à la frontière avec CyDSP.
* Types de CySkalyr dans l'API publique : `cyskalyr::DVec3` pour les positions mondiales, `Vec3`, `Quat`. `WorldPos`, `Vec3f`, `Quatf`, `yawRotation` et leurs fonctions sont supprimés, sans alias. `AcousticRoomInfo::volume` / `surfaceArea` et `AcousticPortalDesc::length` remplacent les membres nommés d'après le mètre. `ListenerState` / `EmitterState` rangent leurs membres du plus aligné au moins aligné (utiliser les initialiseurs désignés).
* `.cybank` format 2 (distances en cm). Le format 1 est refusé avec `version_mismatch` ; `NativeBankCodec::checkHeader()` en donne la raison.
* Exact par défaut : gains, atténuation, Doppler, score des voix, cartes de tempo et quantification des échantillons utilisent les fonctions exactes de CySkalyr et la famille saturante `roundToI64`. Les mêmes voix sont choisies et les mêmes bits rendus sur toutes les plateformes et tous les compilateurs (sauf les filtres binauraux de CyDSP). Les tirages des cues Random et le bruit procédural utilisent `cysokl::Pcg32` : à graine égale, les nœuds Random tirent autrement qu'en 0.1.
* `update()` avec 2 000 émetteurs : 253 µs en p50, contre 294 µs en 0.1.1 (gains de bus en cache, poids de priorité tabulés à la compilation) ; rendu à +1,2 % au plus de la 0.1.1.
* Requiert CySkalyr 0.7+ (validé avec 0.8.0) et CySokl 0.2+, liés en PUBLIC.
* Validation : `scripts/validate.py --toolchain msvc|clang-cl|gcc|clang|android`, `--asan` (AddressSanitizer, plus UBSan avec clang-cl, GCC et Clang), `--shared` ; Android arm64 est compilé et lié. `scripts/deps.py` construit CySokl et CySkalyr depuis leur dernier commit pour chaque variante. Nouvelles suites `CySkalyrLink` et `FrameBoundaryRegression` (10 au total).

## 0.1.1 — 2026-11-28

* Prise en charge Linux x64 établie sous Ubuntu 24.04/GCC 13 ; corrections de portabilité des tests (`<cstddef>`, captures de lambdas).
* Prédiction NeuralHRTF et conception des filtres déplacées vers un thread de travail (`SpatializerConfig::neuralDesignThread`, actif par défaut). Le thread audio applique les filtres publiés ; la HRTF analytique reste active avant leur arrivée. Pour 64 voix NeuralHRTF, la mesure p99 passe d'environ 10,4 ms à 3,2 ms par bloc de 256 trames. Valeurs par défaut : `neuralDistance` 40 m, `neuralUpdateDegrees` 2 et historique rejoué de 128 trames.
* Rééchantillonnage des sons en streaming avec `cydsp::Resampler` et rapport variable ×0,25 à ×4 : fréquences sources dans une octave de marge, hauteur et Doppler applicables aux flux. Le rapport unitaire conserve une copie exacte.
* Ajout de `unregisterSnapshot` et `unregisterMusicSegment` avec fondu, acquittement audio puis libération. `unloadBank` retire aussi segments, snapshots et pistes retenues, et arrête les instances issues des cues de la banque.

## 0.1.0 — 2026-11-28

Première implémentation complète du plan d'architecture, jalons 0 à 5.

* Jalon 0 : paquet CMake (`CyPhonyr::Core`, `CyPhonyr::Device`, `CyPhonyr::CyPhonyr`), CyDSP 0.4.6 et CyAudioCore 0.2.0 (Devices/Files, plugins désactivés), types fondamentaux (`WorldPos` LWC, `Vec3f`, handles générationnels, identifiants FNV-1a, `Status`), file de commandes sans verrou sur `cydsp::SpscQueue`, rendu hors ligne déterministe et `AudioDeviceHost`.
* Jalon 1 : pool et virtualisation des voix (milliers d'émetteurs sur 32 à 128 voix physiques, horloges virtuelles et fondus anticlics de 10 ms), groupes de concurrence, mixer hiérarchique sur `cydsp::MultiBusGraph`, snapshots empilés, ducking sidechain, limiteur et télémétrie.
* Jalon 2 : courbes/lissage RTPC, switches/états, graphes de cues (Wave, Random sans répétition, Sequence, Switch, Blend, Layer, Procedural), catalogue d'événements remplaçable à chaud, instances de lecture, carte de tempo à l'échantillon près et musique interactive (pistes, transitions quantifiées, queues, stingers, notifications de temps/mesures).
* Jalon 3 : spatialisation LWC (HRTF, NeuralHRTF, HOA jusqu'à l'ordre 7, VBAP, Doppler, absorption de l'air), acoustique géométrique via `IAcousticGeometryProvider` (budget de rayons, occlusion, diffraction, portails, réverbération des pièces et premières réflexions), audio physique avec `ContactExciter` et `ModalResonator` pour impacts et glissements.
* Jalon 4 : codec autonome `.cybank` v1, interfaces `ISoundBankCodec` et `IPayloadCompressor`, `StreamManager` anticipé avec thread ou synchrone, import/streaming des fichiers audio dans Device et squelettes de pont CyKive/CyFold/Cyphys désactivés.
* Jalon 5 : contrôle des allocations temps réel sur 10 000 blocs, mesures, scripts, exemples et contrat d'intégration consommateur.

## Limites connues et suivi des problèmes

CyPhonyr est distribué sous forme de sources en développement. Windows x64 (MSVC, clang-cl) et Linux x64 (GCC, Clang) sont validés, y compris sous sanitizers ; Android arm64 est compilé mais ses tests ne sont pas exécutés sur un appareil ; macOS n'est pas compilé. La lecture matérielle exige des essais sur les périphériques concernés.

* NeuralHRTF préparé sur un thread de travail est asynchrone et non reproductible bit à bit. Utiliser HRTF analytique ou conception synchrone pour les captures reproductibles, en tenant compte du coût de rendu.
* Les voix spatiales réduisent les sources stéréo en mono ; les premières réflexions utilisent le panoramique plutôt que la HRTF.
* Les voix de contact physique s'arrêtent lors de leur virtualisation. Le retrait de segments/snapshots effectue un fondu immédiat sans attendre une frontière musicale.
* Les cibles CyKive, CyFold et Cyphys sont des squelettes désactivés par défaut et renvoient `unsupported` pour les opérations non implémentées.

Consulter le [suivi des problèmes](https://github.com/MrMybal/CyPhonyr/issues) pour les bugs confirmés et nouveaux signalements. Ces notes décrivent les limites, sans constituer un inventaire exhaustif des bugs.
