# Versions de CyPhonyr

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

CyPhonyr est distribué sous forme de sources en développement. Windows x64/MSVC et Linux x64/GCC sont les cibles établies ; macOS, Android et Clang restent non validés pour 0.1.1. La lecture matérielle exige des essais sur les périphériques concernés.

* NeuralHRTF préparé sur un thread de travail est asynchrone et non reproductible bit à bit. Utiliser HRTF analytique ou conception synchrone pour les captures reproductibles, en tenant compte du coût de rendu.
* Les voix spatiales réduisent les sources stéréo en mono ; les premières réflexions utilisent le panoramique plutôt que la HRTF.
* Les voix de contact physique s'arrêtent lors de leur virtualisation. Le retrait de segments/snapshots effectue un fondu immédiat sans attendre une frontière musicale.
* Les cibles CyKive, CyFold et Cyphys sont des squelettes désactivés par défaut et renvoient `unsupported` pour les opérations non implémentées.

Consulter le [suivi des problèmes](https://github.com/MrMybal/CyPhonyr/issues) pour les bugs confirmés et nouveaux signalements. Ces notes décrivent les limites, sans constituer un inventaire exhaustif des bugs.
