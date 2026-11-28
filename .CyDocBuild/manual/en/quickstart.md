---
id: quickstart
title: Render a first sound
description: Render a tone without devices or external files.
section: Manual
order: 2
revision: 1
parent: overview
---

## A complete offline example {#first-sound}

Link `CyPhonyr::Core` using the [installed package](doc:installation#consume). This program creates a procedural cue and an event, then renders one second of stereo PCM. Allocate the buffer before rendering.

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

The result is PCM in memory; this example does not open speakers. Success reports 48,000 rendered frames. The source repository's `tests/consumer/main.cpp` also measures the output peak.

## Live output {#live}

Link `CyPhonyr::Device` or `CyPhonyr::CyPhonyr` and include `<cyphonyr/device/AudioDeviceHost.h>`. Call `AudioDeviceHost::open(engine, config)` then `start()`, checking both statuses. Match engine/device sample rates. Stop the device before engine shutdown.

Call `engine.update(dt)` every game frame and let the device callback render. Do not call `renderOffline()` concurrently. The `LiveDevicePlayback` example demonstrates device lifetime and the optional `--null` backend.
