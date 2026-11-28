// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include "cyphonyr/events/CueNodes.h"
#include "cyphonyr/music/InteractiveMusic.h"
#include <memory>
#include <unordered_map>
#include <vector>
namespace cyphonyr {
enum class ActionType : std::uint8_t {
    playCue,
    stopCue,      // stops the instances of `cue` started from the same emitter (all if none)
    setSwitch,    // per event emitter (global when posted without emitter)
    setState,     // global switch
    setRtpc,      // global RTPC
    pushSnapshot,
    popSnapshot,
    setBusVolume,
    playMusic,
    transitionMusic,
    triggerStinger,
    setStemVolume,
    stopMusic,
};
struct EventAction {
    ActionType type = ActionType::playCue;
    CueId cue;
    float fadeMs = 10;
    SwitchGroupId group;
    SwitchValueId value;
    RtpcId rtpc;
    float number = 0; // RTPC value, bus volume dB, stem volume dB
    SnapshotId snapshot;
    BusId bus;
    SegmentId segment;
    MusicSync sync = MusicSync::nextBar;
    SoundId sound;         // stinger
    std::uint32_t stem = 0;
};
struct EventDesc {
    EventId id;
    std::vector<EventAction> actions;
};

// Immutable catalogue of cue graphs and events. Playing instances keep a shared reference
// to the catalogue they were started from, so a new catalogue can be swapped in at any time
// on the game thread (hot reload) without invalidating anything that is playing.
class EventCatalog {
  public:
    [[nodiscard]] const CueDesc* cue(CueId) const noexcept;
    [[nodiscard]] const EventDesc* event(EventId) const noexcept;
    [[nodiscard]] std::size_t cueCount() const noexcept {
        return cues_.size();
    }
    [[nodiscard]] std::size_t eventCount() const noexcept {
        return events_.size();
    }
    [[nodiscard]] const std::vector<CueDesc>& cues() const noexcept {
        return cues_;
    }
    [[nodiscard]] const std::vector<EventDesc>& events() const noexcept {
        return events_;
    }

  private:
    friend class EventRegistry;
    std::vector<CueDesc> cues_;
    std::vector<EventDesc> events_;
    std::unordered_map<std::uint64_t, std::size_t> cueIndex_, eventIndex_;
};

// Mutable builder; build() validates and freezes a catalogue.
class EventRegistry {
  public:
    [[nodiscard]] Status addCue(CueDesc);
    [[nodiscard]] Status addEvent(EventDesc);
    // Shorthand: event `id` playing cue `cue`.
    [[nodiscard]] Status addPlayEvent(EventId id, CueId cue);
    [[nodiscard]] Status build(std::shared_ptr<const EventCatalog>& out) const;
    void clear() noexcept {
        cues_.clear();
        events_.clear();
    }
    [[nodiscard]] const std::vector<CueDesc>& cues() const noexcept {
        return cues_;
    }
    [[nodiscard]] const std::vector<EventDesc>& events() const noexcept {
        return events_;
    }

  private:
    std::vector<CueDesc> cues_;
    std::vector<EventDesc> events_;
};
} // namespace cyphonyr
