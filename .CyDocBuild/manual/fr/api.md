---
id: api
title: Repères de l'API publique
description: Retrouver en-têtes, points d'entrée et contrats d'erreur.
section: Manuel
order: 9
sourceRevision: 2
parent: overview
---

## En-têtes et modules {#headers}

L'en-tête global est `<cyphonyr/CyPhonyr.h>`. Les outils Device exigent leurs en-têtes explicites et la cible Device. `AudioEngine::impl()` est un point d'extension interne, sans contrat d'intégration stable.

| En-tête sous `cyphonyr/` | API principale |
| --- | --- |
| `engine/AudioEngine.h` | `AudioEngine`, `EngineConfig`, cycle de vie, mise à jour et rendu |
| `core/Types.h`, `core/Hash.h`, `core/Status.h` | Repère et unités, handles, identifiants typés, `Status`, `toString()` ; positions et rotations sont les `DVec3`, `Vec3` et `Quat` de CySkalyr |
| `events/EventRegistry.h`, `events/CueNodes.h` | Catalogues, événements, cues et `CueBuilder` |
| `events/PlayingInstance.h`, `events/ParameterSystem.h` | Instances, RTPC, switches et états |
| `voices/VoicePool.h`, `voices/Virtualizer.h`, `voices/Concurrency.h` | Descriptions de voix, sélection et concurrence |
| `mixer/BusTree.h`, `mixer/Snapshot.h`, `mixer/Telemetry.h` | Routage, snapshots et télémétrie |
| `music/InteractiveMusic.h`, `music/TempoMap.h` | Segments, transitions, stingers et synchronisation musicale |
| `spatial/Spatializer.h`, `spatial/Listener.h` | Configuration de sortie et auditeurs |
| `spatial/AcousticEngine.h`, `spatial/PhysicsAudioDriver.h` | Géométrie, pièces, portails et contacts |
| `banks/SoundBank.h`, `banks/BankSerialization.h`, `banks/StreamManager.h` | Banques, codecs, compression et sources de flux |
| `device/AudioDeviceHost.h`, `device/AudioFiles.h` | Cycle de vie des périphériques et outils de fichiers audio |

## Signatures principales {#signatures}

Ces déclarations appartiennent à `cyphonyr::AudioEngine` :

```cpp
Status initialize(const EngineConfig& = {});
void update(double deltaSeconds);
PlayingInstance postEvent(EventId, EmitterHandle emitter = {}, Status* status = nullptr) noexcept;
Status loadBank(const SoundBankData&);
Status unloadBank(BankId);
Status renderAudioBlock(cydsp::AudioBlock<float> out) noexcept;
Status renderOffline(cydsp::AudioBuffer<float>& out, std::size_t numFrames) noexcept;
void shutdown() noexcept;
```

`deltaSeconds` est le temps de jeu écoulé. `postEvent()` peut indiquer pourquoi aucune instance ne démarre. La sortie doit avoir le nombre de canaux du moteur et suffisamment de trames allouées. Initialiser/arrêter avec l'audio arrêté ; contrôler sur le thread de jeu et rendre sur un seul thread audio.

## Résultats et identifiants {#status}

Vérifier `Status::ok` ou `succeeded(status)` ; `toString(status)` fournit son nom. Les erreurs courantes sont `invalid_argument`, `not_initialized`, `not_found`, `capacity_exceeded`, `queue_full`, `busy`, les erreurs de fichier/format et `unsupported`. Les traiter côté contrôle sans journaliser ni lever d'exception depuis le callback.

Les handles d'émetteurs sont générationnels : conserver ceux renvoyés et rejeter les anciens. Les identifiants d'événement, son, cue, bus et banque sont des valeurs typées sur 64 bits ; réutiliser les noms littéraux de façon cohérente. Consulter le [contrat d'exécution](doc:runtime#lifetime) pour les durées de vie.
