// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include "cyphonyr/core/Status.h"
#include "cyphonyr/mixer/Ducking.h"
#include <vector>
namespace cyphonyr {
enum class BusEffect : std::uint8_t {
    none,
    reverb,  // cydsp::FdnReverb (aux return, 100 % wet); driven by the acoustic engine
    limiter, // cydsp::Dynamics limiter (true-peak safety on the master)
};
struct AuxSendDesc {
    BusId target;
    float gainDb = 0;
};
struct BusDesc {
    BusId id;
    BusId parent; // invalid id = root (exactly one root: the master bus)
    float volumeDb = 0;
    BusEffect effect = BusEffect::none;
    float reverbDecaySeconds = 1.6f;
    float reverbPreDelayMs = 12;
    float limiterCeilingDb = -1;
    std::vector<AuxSendDesc> sends; // bus-level aux sends (fixed gain graph connections)
    // Binaural output only: far voices of this bus are encoded into a per-bus HOA field
    // decoded once (cydsp::HoaBinaural), at a cost independent of the number of sources.
    bool spatialHoa = false;
};
// Hierarchical mixer, compiled into a cydsp::MultiBusGraph at initialization:
// one graph input + one node per bus, child -> parent edges, aux sends, and sidechain inputs
// for ducking rules. Must be a DAG with a single root.
struct MixerDesc {
    std::vector<BusDesc> buses;
    std::vector<DuckingRule> ducking;
    // Master, SFX, Music, Dialogue, Ambience, UI, Reverb; Dialogue ducks Music by 9 dB.
    [[nodiscard]] static MixerDesc defaults();
    [[nodiscard]] Status validate() const;
    [[nodiscard]] int indexOf(BusId) const noexcept;
};
namespace buses {
inline constexpr BusId master{"Master"};
inline constexpr BusId sfx{"SFX"};
inline constexpr BusId music{"Music"};
inline constexpr BusId dialogue{"Dialogue"};
inline constexpr BusId ambience{"Ambience"};
inline constexpr BusId ui{"UI"};
inline constexpr BusId reverb{"Reverb"};
} // namespace buses
} // namespace cyphonyr
