---
id: quickstart
title: Produire un premier son
description: Produire un son sans périphérique ni fichier externe.
section: Manuel
order: 2
sourceRevision: 1
parent: overview
---

## Un exemple hors ligne complet {#first-sound}

Lier `CyPhonyr::Core` avec le [paquet installé](doc:installation#consume). Ce programme crée une cue procédurale et un événement, puis produit une seconde de PCM stéréo. Allouer le tampon avant le rendu.

~~~cpp
#include <cyphonyr/CyPhonyr.h>
#include <cstdio>

int main() {
    cyphonyr::AudioEngine engine;
    if (engine.initialize() != cyphonyr::Status::ok) return 1;
    cyphonyr::SoundBankData bank;
    bank.id = cyphonyr::BankId{"Demo"};
    cyphonyr::CueBuilder cue(cyphonyr::CueId{"Tone"});
    cue.root(cue.procedural({cyphonyr::ProceduralKind::sine, 440, .25f}));
    cue.desc().spatial = false;
    bank.cues.push_back(cue.build());
    cyphonyr::EventDesc event;
    event.id = cyphonyr::EventId{"Play_Tone"};
    cyphonyr::EventAction action;
    action.cue = cyphonyr::CueId{"Tone"};
    event.actions.push_back(action);
    bank.events.push_back(event);
    if (engine.loadBank(bank) != cyphonyr::Status::ok) return 2;
    auto playing = engine.postEvent(cyphonyr::EventId{"Play_Tone"});
    if (!playing.isPlaying()) return 3;
    cydsp::AudioBuffer<float> pcm;
    if (pcm.resize(2, 48000) != cydsp::Status::ok) return 4;
    engine.update(0.0);
    if (engine.renderOffline(pcm, 48000) != cyphonyr::Status::ok) return 5;
    std::printf("Rendered %llu frames\n",
        static_cast<unsigned long long>(engine.renderedFrames()));
    return 0;
}
~~~

Le résultat est du PCM en mémoire ; cet exemple n'ouvre pas les haut-parleurs. Une réussite indique 48 000 trames produites. Le fichier `tests/consumer/main.cpp` du dépôt mesure aussi la crête de sortie.

## Sortie matérielle {#live}

Lier `CyPhonyr::Device` ou `CyPhonyr::CyPhonyr` et inclure `<cyphonyr/device/AudioDeviceHost.h>`. Appeler `AudioDeviceHost::open(engine, config)` puis `start()` en vérifiant les deux statuts. Faire correspondre les fréquences moteur/périphérique. Arrêter le périphérique avant le moteur.

Appeler `engine.update(dt)` à chaque image de jeu et laisser le callback effectuer le rendu. Ne pas appeler `renderOffline()` simultanément. L'exemple `LiveDevicePlayback` montre la durée de vie du périphérique et le backend optionnel `--null`.
