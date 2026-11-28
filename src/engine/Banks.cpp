// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Game thread: streamed sounds and SoundBank loading/unloading.
#include "engine/EngineImpl.h"
#include <algorithm>
#include <cmath>
#include <new>
namespace cyphonyr {
using namespace detail;

Status AudioEngine::registerStreamSound(const SoundDesc& desc, std::size_t channels, std::uint64_t frames,
                                        StreamSourceFactory factory) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (!desc.id.valid() || channels == 0 || channels > 2 || frames == 0 || !factory)
        return Status::invalid_argument;
    if (std::fabs(desc.sampleRate - e.config.sampleRate) > .5)
        return Status::unsupported; // streams are not resampled: author them at the engine rate
    if (e.soundIndex.count(desc.id.value))
        return Status::rejected;
    if (e.freeSoundSlots.empty())
        return Status::capacity_exceeded;
    try {
        auto asset = std::make_unique<SoundAsset>();
        asset->desc = desc;
        asset->channels = channels;
        asset->frames = frames;
        asset->rateRatio = 1;
        asset->streamed = true;
        asset->looping = desc.loop;
        const auto slot = e.freeSoundSlots.back();
        asset->slot = slot;
        Command c;
        c.type = CommandType::registerSound;
        c.sound = {slot, asset.get()};
        if (!e.post(c))
            return Status::queue_full;
        e.freeSoundSlots.pop_back();
        e.sounds[slot].asset = std::move(asset);
        e.sounds[slot].factory = std::move(factory);
        e.soundIndex.emplace(desc.id.value, slot);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

StreamStats AudioEngine::streamStats() const noexcept {
    return impl_ ? impl_->streams.stats() : StreamStats{};
}

Status EngineImpl::rebuildCatalog() {
    EventRegistry reg;
    for (const auto& b : banks) {
        for (const auto& c : b.cues)
            if (auto s = reg.addCue(c); s != Status::ok)
                return s;
        for (const auto& ev : b.events)
            if (auto s = reg.addEvent(ev); s != Status::ok)
                return s;
    }
    std::shared_ptr<const EventCatalog> cat;
    if (auto s = reg.build(cat); s != Status::ok)
        return s;
    return owner->setCatalog(std::move(cat));
}

Status AudioEngine::loadBank(const SoundBankData& bank) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    if (!bank.id.valid())
        return Status::invalid_argument;
    if (isBankLoaded(bank.id))
        return Status::rejected;
    LoadedBank lb;
    lb.id = bank.id;
    auto rollback = [&](Status s) {
        for (auto id : lb.sounds)
            (void)unregisterSound(id);
        return s;
    };
    try {
        for (const auto& snd : bank.sounds) {
            auto data = std::make_shared<std::vector<float>>();
            if (auto s = snd.decode(*data); s != Status::ok)
                return rollback(s);
            if (snd.storage == SoundStorage::ram) {
                std::vector<float*> ptrs(snd.channels);
                for (std::uint32_t ch = 0; ch < snd.channels; ++ch)
                    ptrs[ch] = data->data() + std::size_t(ch) * snd.frames;
                const cydsp::AudioBlock<const float> view(ptrs.data(), snd.channels, std::size_t(snd.frames));
                if (auto s = registerSound(snd.desc, view); s != Status::ok)
                    return rollback(s);
            } else {
                const auto channels = std::size_t(snd.channels);
                const auto frames = snd.frames;
                const auto rate = snd.desc.sampleRate;
                std::shared_ptr<const std::vector<float>> shared = data;
                auto factory = [shared, channels, frames, rate]() -> std::unique_ptr<IStreamSource> {
                    return std::make_unique<MemoryStreamSource>(shared, channels, frames, rate);
                };
                if (auto s = registerStreamSound(snd.desc, channels, frames, std::move(factory)); s != Status::ok)
                    return rollback(s);
                e.sounds[e.soundIndex.at(snd.desc.id.value)].streamData = shared;
            }
            lb.sounds.push_back(snd.desc.id);
        }
        for (const auto& r : bank.rtpcs)
            if (auto s = defineRtpc(r); s != Status::ok)
                return rollback(s);
        for (const auto& g : bank.switchGroups)
            if (auto s = defineSwitchGroup(g); s != Status::ok)
                return rollback(s);
        for (const auto& c : bank.concurrency)
            if (auto s = registerConcurrencyGroup(c); s != Status::ok)
                return rollback(s);
        for (const auto& sn : bank.snapshots)
            if (auto s = registerSnapshot(sn); s != Status::ok && s != Status::rejected)
                return rollback(s);
        for (const auto& seg : bank.segments)
            if (auto s = registerMusicSegment(seg); s != Status::ok && s != Status::rejected)
                return rollback(s);
        lb.cues = bank.cues;
        lb.events = bank.events;
        e.banks.push_back(std::move(lb));
        if (auto s = e.rebuildCatalog(); s != Status::ok) {
            lb = std::move(e.banks.back());
            e.banks.pop_back();
            (void)e.rebuildCatalog();
            return rollback(s);
        }
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return rollback(Status::out_of_memory);
    }
}

Status AudioEngine::unloadBank(BankId id) {
    if (!impl_)
        return Status::not_initialized;
    auto& e = *impl_;
    const auto it = std::find_if(e.banks.begin(), e.banks.end(), [id](const LoadedBank& b) { return b.id == id; });
    if (it == e.banks.end())
        return Status::not_found;
    const auto sounds = it->sounds;
    e.banks.erase(it);
    if (auto s = e.rebuildCatalog(); s != Status::ok)
        return s;
    // Sounds still referenced by registered music segments stay resident (segments are
    // immutable for the lifetime of the engine).
    for (auto sid : sounds)
        (void)unregisterSound(sid);
    return Status::ok;
}

bool AudioEngine::isBankLoaded(BankId id) const noexcept {
    return impl_ && std::any_of(impl_->banks.begin(), impl_->banks.end(), [id](const LoadedBank& b) { return b.id == id; });
}
} // namespace cyphonyr
