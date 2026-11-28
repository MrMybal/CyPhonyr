// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/core/Hash.h"
#include <vector>
namespace cyphonyr {
struct SnapshotBusSetting {
    BusId bus;
    float volumeDb = 0;  // offset added to the bus volume at full snapshot weight
    float lowpassHz = 0; // 0 = no filtering; otherwise a lowpass cutoff (e.g. Underwater)
};
// A mixer state ("Underwater", "InsideSpaceship", "Combat", "Pause"...). Snapshots stack:
// each active snapshot has a weight in [0,1] ramped sample-accurately on the audio thread;
// volume offsets add (weighted, in dB) and cutoffs combine as the lowest weighted cutoff.
struct SnapshotDesc {
    SnapshotId id;
    std::vector<SnapshotBusSetting> buses;
    float fadeInMs = 250;
    float fadeOutMs = 250;
};
namespace snapshots {
inline constexpr SnapshotId underwater{"Underwater"};
inline constexpr SnapshotId insideSpaceship{"InsideSpaceship"};
inline constexpr SnapshotId combat{"Combat"};
inline constexpr SnapshotId pause{"Pause"};
} // namespace snapshots
} // namespace cyphonyr
