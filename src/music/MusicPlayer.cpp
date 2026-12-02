// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// Interactive music on the audio thread: decks of vertically layered stems read from one
// sample-exact clock, horizontal transitions quantised on the TempoMap, post-exit tails and
// stingers. Real-time safe: everything is preallocated in prepare().
#include "music/MusicPlayer.h"
#include "core/Trace.h"
#include "engine/SoundAsset.h"
#include <cyskalyr/core/Scalar.h>
#include <algorithm>
#include <new>
namespace cyphonyr::detail {
Status MusicPlayer::prepare(double sampleRate, std::size_t blockFrames, std::uint16_t defaultBus) {
    rate_ = sampleRate;
    defaultBus_ = defaultBus;
    try {
        deckGain_.assign(blockFrames, 0.f);
        stemGain_.assign(blockFrames, 0.f);
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
    stemTargets_.fill(1.f);
    return fromDsp(scratch_.resize(2, blockFrames));
}

MusicPlayer::Deck* MusicPlayer::currentDeck() noexcept {
    for (auto& d : decks_)
        if (d.active && d.current)
            return &d;
    return nullptr;
}
const MusicPlayer::Deck* MusicPlayer::currentDeck() const noexcept {
    return const_cast<MusicPlayer*>(this)->currentDeck();
}
bool MusicPlayer::playing() const noexcept {
    for (const auto& d : decks_)
        if (d.active)
            return true;
    return pending_.active;
}

std::uint64_t MusicPlayer::boundary(std::uint64_t clock, MusicSync sync) const noexcept {
    const Deck* d = currentDeck();
    if (!d || sync == MusicSync::immediate || clock < d->start)
        return clock;
    const auto& s = *d->seg;
    const std::uint64_t local = clock - d->start;
    const std::uint64_t len = std::max<std::uint64_t>(1, s.lengthFrames);
    const std::uint64_t inLoop = s.loop ? local % len : local;
    std::uint64_t target = inLoop;
    switch (sync) {
    case MusicSync::nextBeat:
        target = s.tempo.nextBeatFrame(inLoop);
        break;
    case MusicSync::nextBar:
        target = s.tempo.nextBarFrame(inLoop);
        break;
    case MusicSync::exitCue:
        if (inLoop <= s.exitFrame)
            target = s.exitFrame;
        else
            target = s.loop ? len + s.exitFrame : inLoop;
        break;
    case MusicSync::immediate:
        break;
    }
    if (s.loop && sync != MusicSync::exitCue && target > len)
        target = len; // the loop point is a bar/beat boundary
    return clock + (target - inLoop);
}

void MusicPlayer::transition(std::uint64_t clock, const CompiledSegment* seg, MusicSync sync,
                             std::uint32_t fadeOut, std::uint32_t fadeIn) noexcept {
    if (!seg)
        return;
    pending_ = {seg, boundary(clock, sync), fadeOut, fadeIn, true};
}

void MusicPlayer::setStem(std::uint32_t stem, float gain, std::uint32_t fade) noexcept {
    if (stem >= maxMusicStems)
        return;
    stemTargets_[stem] = gain;
    stemFade_ = fade;
    for (auto& d : decks_)
        if (d.active && !d.stopping)
            d.stems[stem].set(gain, fade);
}

void MusicPlayer::stinger(std::uint64_t clock, const SoundAsset* asset, MusicSync sync, float gain) noexcept {
    if (!asset)
        return;
    for (auto& s : stingers_)
        if (!s.active) {
            s = {asset, boundary(clock, sync), 0, gain, true};
            return;
        }
}

void MusicPlayer::stop(std::uint32_t fade) noexcept {
    pending_.active = false;
    for (auto& d : decks_)
        if (d.active) {
            d.stopping = true;
            d.gain.set(0, std::max<std::uint32_t>(1, fade));
        }
}

void MusicPlayer::forget(const SoundAsset* a) noexcept {
    for (auto& s : stingers_)
        if (s.asset == a)
            s.active = false;
}

void MusicPlayer::forgetSegment(const CompiledSegment* seg, std::uint32_t fade) noexcept {
    if (!seg)
        return;
    if (pending_.active && pending_.seg == seg)
        pending_.active = false;
    bool queued = false;
    for (auto& r : retiring_)
        if (!r || r == seg) {
            r = seg;
            queued = true;
            break;
        }
    for (auto& d : decks_)
        if (d.active && d.seg == seg) {
            if (!queued) {
                d.active = false; // no retire slot left: cut
                continue;
            }
            d.stopping = true;
            d.gain.set(0, std::max<std::uint32_t>(1, fade));
        }
}

void MusicPlayer::reportReleased(CommandQueue<Notification>& out) noexcept {
    for (auto& r : retiring_) {
        if (!r)
            continue;
        bool used = pending_.active && pending_.seg == r;
        for (const auto& d : decks_)
            used = used || (d.active && d.seg == r);
        if (used)
            continue;
        Notification n;
        n.type = NotificationType::extension;
        n.kind = musicReleased;
        n.c = r->slot;
        if (out.push(n))
            r = nullptr;
    }
}

void MusicPlayer::startPending(std::uint64_t at, CommandQueue<Notification>& out) noexcept {
    for (auto& d : decks_)
        if (d.active && d.current) {
            d.current = false;
            if (pending_.fadeOut == 0) {
                d.active = false;
            } else {
                d.stopping = true;
                d.gain.set(0, pending_.fadeOut);
            }
        }
    Deck* slot = nullptr;
    for (auto& d : decks_)
        if (!d.active) {
            slot = &d;
            break;
        }
    if (!slot) { // all decks busy with tails: recycle the quietest
        slot = &decks_[0];
        for (auto& d : decks_)
            if (d.gain.value < slot->gain.value)
                slot = &d;
    }
    *slot = Deck{};
    slot->seg = pending_.seg;
    slot->start = at;
    slot->active = slot->current = true;
    slot->gain.jump(pending_.fadeIn ? 0.f : 1.f);
    if (pending_.fadeIn)
        slot->gain.set(1.f, pending_.fadeIn);
    for (std::size_t s = 0; s < maxMusicStems; ++s)
        slot->stems[s].jump(stemTargets_[s]);
    pending_.active = false;
    Notification n;
    n.type = NotificationType::extension;
    n.kind = musicStarted;
    n.c = slot->seg->slot;
    n.frame = at;
    (void)out.push(n);
}

void MusicPlayer::mixAsset(const SoundAsset& a, double position, std::size_t offset, std::size_t count,
                           const float* gains, MixerGraph& mixer, std::uint16_t bus) noexcept {
    auto sb = scratch_.block(count);
    cydsp::AudioBlock<float> dst(sb.channelData(), a.channels, count);
    std::size_t inside = 0;
    const double ratio = a.rateRatio;
    const auto interp = ratio == 1.0 ? cydsp::SampleInterpolation::linear : cydsp::SampleInterpolation::bandLimited;
    if (a.data.render(position, ratio, interp, dst, inside) != cydsp::Status::ok)
        return;
    auto in = mixer.input(bus);
    auto L = in.channel(0).subspan(offset, count), R = in.channel(1).subspan(offset, count);
    if (a.channels == 2) {
        const auto l = sb.channel(0), r = sb.channel(1);
        for (std::size_t i = 0; i < count; ++i) {
            L[i] += l[i] * gains[i];
            R[i] += r[i] * gains[i];
        }
    } else {
        const auto m = sb.channel(0);
        for (std::size_t i = 0; i < count; ++i) {
            const float x = m[i] * gains[i] * .70710678f;
            L[i] += x;
            R[i] += x;
        }
    }
}

void MusicPlayer::renderDeck(Deck& d, std::uint64_t clock, std::size_t offset, std::size_t count,
                             MixerGraph& mixer, CommandQueue<Notification>& out) noexcept {
    const auto& s = *d.seg;
    const std::uint64_t len = std::max<std::uint64_t>(1, s.lengthFrames);
    std::size_t done = 0;
    while (done < count && d.active) {
        const std::uint64_t abs = clock + offset + done;
        if (abs < d.start) { // not started yet (cannot happen: decks start at their boundary)
            ++done;
            continue;
        }
        const std::uint64_t local = abs - d.start;
        if (!s.loop && local >= len) {
            d.active = false;
            if (d.current) {
                Notification n;
                n.type = NotificationType::extension;
                n.kind = musicStopped;
                n.c = s.slot;
                n.frame = abs;
                (void)out.push(n);
            }
            break;
        }
        const std::uint64_t inLoop = s.loop ? local % len : local;
        const std::size_t chunk = std::size_t(std::min<std::uint64_t>(count - done, len - inLoop));
        // Beat/bar callbacks (current deck only; tails stay silent on the clock).
        if (d.current && !d.stopping) {
            std::uint64_t f = s.tempo.nextBeatFrame(inLoop);
            while (f < inLoop + chunk) {
                const auto bb = s.tempo.barBeatAt(f);
                Notification n;
                n.type = NotificationType::extension;
                n.kind = bb.beat == 0 ? musicBar : musicBeat;
                n.a = bb.beat;
                n.c = s.slot;
                n.value = double(bb.bar);
                n.frame = abs + (f - inLoop);
                (void)out.push(n);
                f = s.tempo.nextBeatFrame(f + 1);
            }
        }
        for (std::size_t i = 0; i < chunk; ++i)
            deckGain_[i] = d.gain.next();
        for (std::uint32_t st = 0; st < s.stemCount; ++st) {
            auto& ramp = d.stems[st];
            for (std::size_t i = 0; i < chunk; ++i)
                stemGain_[i] = deckGain_[i] * ramp.next() * s.stemGain[st];
            const auto* asset = s.stems[st];
            if (asset)
                mixAsset(*asset, double(inLoop) * asset->rateRatio, offset + done, chunk, stemGain_.data(), mixer, s.bus);
        }
        done += chunk;
        if (d.stopping && d.gain.remaining == 0 && d.gain.value <= 0) {
            d.active = false;
            if (d.current) {
                Notification n;
                n.type = NotificationType::extension;
                n.kind = musicStopped;
                n.c = s.slot;
                n.frame = clock + offset + done;
                (void)out.push(n);
            }
        }
    }
}

void MusicPlayer::renderStingers(std::uint64_t clock, std::size_t n, MixerGraph& mixer) noexcept {
    for (auto& s : stingers_) {
        if (!s.active || s.start >= clock + n)
            continue;
        const std::size_t offset = s.start > clock ? std::size_t(s.start - clock) : 0;
        const std::size_t count = n - offset;
        const double remaining = double(s.asset->frames) - s.position;
        // ceilToI64 is defined for every input; the clamp keeps an overrun stem (remaining < 0) at 0 frames.
        const std::size_t frames = std::size_t(
            cyskalyr::clamp(cyskalyr::ceilToI64(remaining / s.asset->rateRatio), std::int64_t{0}, std::int64_t(count)));
        for (std::size_t i = 0; i < frames; ++i)
            stemGain_[i] = s.gain;
        if (frames)
            mixAsset(*s.asset, s.position, offset, frames, stemGain_.data(), mixer, defaultBus_);
        s.position += double(frames) * s.asset->rateRatio;
        if (s.position >= double(s.asset->frames))
            s.active = false;
    }
}

void MusicPlayer::render(std::uint64_t clock, std::size_t n, MixerGraph& mixer,
                         CommandQueue<Notification>& out) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.music");
    std::size_t split = n;
    if (pending_.active) {
        if (pending_.at < clock)
            pending_.at = clock;
        if (pending_.at < clock + n)
            split = std::size_t(pending_.at - clock);
    }
    if (split > 0)
        for (auto& d : decks_)
            if (d.active)
                renderDeck(d, clock, 0, split, mixer, out);
    if (split < n) {
        startPending(clock + split, out);
        for (auto& d : decks_)
            if (d.active)
                renderDeck(d, clock, split, n - split, mixer, out);
    }
    renderStingers(clock, n, mixer);
    reportReleased(out);
}
} // namespace cyphonyr::detail
