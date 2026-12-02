// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "spatial/SpatialRenderer.h"
#include "core/Trace.h"
#include "core/DspFrame.h"
#include <algorithm>
#include <chrono>
#include <new>
namespace cyphonyr {
namespace detail {
namespace {
// Loudspeaker on the horizontal plane; positive azimuths are on the LEFT (-Y in Cyngine's
// frame), as in ITU-R BS.775. sinCosDegrees is exact at the cardinal angles (90 degrees: x = 0).
Vec3 horizontal(float degrees) noexcept {
    const auto sc = cyskalyr::sinCosDegrees(degrees);
    return {sc.cos, -sc.sin, 0};
}
struct Layouts {
    std::array<Vec3, 2> stereo{horizontal(30), horizontal(-30)};
    std::array<Vec3, 4> quad{horizontal(45), horizontal(-45), horizontal(135), horizontal(-135)};
    std::array<Vec3, 6> s51{horizontal(30), horizontal(-30), horizontal(0), Vec3{}, horizontal(110), horizontal(-110)};
    std::array<Vec3, 8> s71{horizontal(30), horizontal(-30), horizontal(0), Vec3{}, horizontal(90), horizontal(-90),
                            horizontal(150), horizontal(-150)};
};
const Layouts& layouts() {
    static const Layouts l;
    return l;
}
bool sameDirection(const Vec3& a, const Vec3& b, float cosine = 0.99999f) noexcept {
    return cyskalyr::dot(a, b) > cosine && cyskalyr::length(a) > .5f; // default ~0.26 degree
}
} // namespace
} // namespace detail

std::span<const cyskalyr::Vec3> speakerLayout(OutputMode m) noexcept {
    const auto& l = detail::layouts();
    switch (m) {
    case OutputMode::binaural:
    case OutputMode::stereo:
        return l.stereo;
    case OutputMode::quad:
        return l.quad;
    case OutputMode::surround51:
        return l.s51;
    case OutputMode::surround71:
        return l.s71;
    }
    return l.stereo;
}

namespace detail {

SpatialRenderer::~SpatialRenderer() {
    if (neuralRunning_.exchange(false) && neuralThread_.joinable())
        neuralThread_.join();
}

// Worker: NeuralHrtfModel::predict (const, thread-safe) + designNeuralHrtf, published back
// through a lock-free queue. Never touches audio-thread state.
void SpatialRenderer::neuralWorker() {
    CYPHONYR_TRACE_THREAD("NeuralHRTF");
    NeuralRequest rq;
    NeuralResult result;
    while (neuralRunning_.load(std::memory_order_acquire)) {
        if (!neuralRequests_.pop(rq)) {
            std::this_thread::sleep_for(std::chrono::microseconds(250));
            continue;
        }
        CYPHONYR_TRACE_SCOPE("NeuralHRTF.request");
        cydsp::NeuralHrtfParameters params;
        if (neuralModel_.predict(directionToDsp(rq.direction), params) != cydsp::Status::ok)
            continue;
        result.slot = rq.slot;
        result.token = rq.token;
        result.direction = rq.direction;
        if (cydsp::designNeuralHrtf(params, result.design) != cydsp::Status::ok)
            continue;
        while (!neuralResults_.push(result) && neuralRunning_.load(std::memory_order_acquire))
            std::this_thread::sleep_for(std::chrono::microseconds(250));
        neuralDesigns_.fetch_add(1, std::memory_order_relaxed);
    }
}

Status SpatialRenderer::prepare(const SpatializerConfig& cfg, OutputMode mode, double rate, std::size_t block,
                                std::size_t slotCount, const MixerDesc& mixer, const AcousticConfig& acoustics) {
    mode_ = mode;
    channels_ = outputChannelCount(mode);
    rate_ = rate;
    block_ = block;
    transitionFrames_ = std::uint32_t(cyskalyr::clamp(cyskalyr::roundToI64(cfg.directionTransitionMs * 1e-3 * rate),
                                                      std::int64_t{1}, std::int64_t{1} << 30));
    maxPaths_ = std::min<std::size_t>(acoustics.reflectionsPerVoice, maxReflectionsPerVoice);
    neuralCos_ = cyskalyr::sinCosDegrees(cyskalyr::clamp(cfg.neuralUpdateDegrees, 0.f, 45.f)).cos;
    const cydsp::ProcessSpec mono{rate, block, 1};
    try {
        if (mode == OutputMode::binaural) {
            std::vector<cydsp::Vec3> dirs(std::max<std::size_t>(16, cfg.hrtfDirections));
            if (auto s = cydsp::sphericalFibonacci(dirs); s != cydsp::Status::ok)
                return fromDsp(s);
            cydsp::AnalyticHrirOptions opt;
            opt.sampleRate = rate;
            opt.taps = std::max<std::size_t>(16, cfg.hrirTaps);
            opt.soundSpeed = metresForDsp(cfg.speedOfSound); // cm/s -> m/s
            cydsp::HrirBank<float> bank;
            if (auto s = cydsp::analyticHrirs(opt, dirs, bank); s != cydsp::Status::ok)
                return fromDsp(s);
            cydsp::HrtfPreparation prep;
            prep.sourceSampleRate = prep.targetSampleRate = rate;
            prep.interpolationPoints = std::min<std::size_t>(64, cfg.hrtfInterpolationPoints);
            prep.maximumTaps = std::max<std::size_t>(prep.maximumTaps, opt.taps);
            if (auto s = hrtf_.prepare(bank.points(), prep); s != cydsp::Status::ok)
                return fromDsp(s);
            hasHrtf_ = true;
            if (!cfg.neuralModel.empty()) {
                if (auto s = neuralModel_.load(cfg.neuralModel); s != cydsp::Status::ok)
                    return fromDsp(s);
                if (cyskalyr::abs(neuralModel_.info().sampleRate - rate) > .5)
                    return Status::unsupported; // the model rate must match the engine rate
                hasNeural_ = true;
                neuralAsync_ = cfg.neuralDesignThread;
                if (neuralAsync_) {
                    const auto capacity = std::max<std::size_t>(64, slotCount * 4);
                    if (auto s = neuralRequests_.prepare(capacity); s != Status::ok)
                        return s;
                    if (auto s = neuralResults_.prepare(capacity); s != Status::ok)
                        return s;
                }
            }
            hoaOrder_ = std::min(7u, cfg.hoaOrder);
            busToHoa_.assign(mixer.buses.size(), -1);
            if (hoaOrder_ > 0) {
                hoaChannels_ = (hoaOrder_ + 1) * (hoaOrder_ + 1);
                const cydsp::ProcessSpec ambi{rate, block, hoaChannels_};
                for (std::size_t b = 0; b < mixer.buses.size(); ++b) {
                    if (!mixer.buses[b].spatialHoa)
                        continue;
                    auto f = std::make_unique<HoaField>();
                    f->bus = int(b);
                    if (auto s = fromDsp(f->field.resize(hoaChannels_, block)); s != Status::ok)
                        return s;
                    if (auto s = fromDsp(f->out.resize(2, block)); s != Status::ok)
                        return s;
                    if (auto s = fromDsp(f->decoder.prepare(ambi, hoaOrder_, hrtf_, 1e-4)); s != Status::ok)
                        return s;
                    busToHoa_[b] = int(hoa_.size());
                    hoa_.push_back(std::move(f));
                }
            }
        } else {
            const auto layout = speakerLayout(mode);
            std::vector<cydsp::Vec3> speakers;
            speakerChannel_.clear();
            for (std::size_t ch = 0; ch < layout.size(); ++ch)
                if (cyskalyr::length(layout[ch]) > .5f) {
                    speakers.push_back(directionToDsp(layout[ch]));
                    speakerChannel_.push_back(int(ch));
                }
            if (auto s = vbap_.prepare(speakers, false, true); s != cydsp::Status::ok)
                return fromDsp(s);
            hasVbap_ = true;
            busToHoa_.assign(mixer.buses.size(), -1);
        }
        slots_.clear();
        slots_.reserve(slotCount);
        for (std::size_t i = 0; i < slotCount; ++i) {
            auto s = std::make_unique<SpatialSlot>();
            if (auto r = fromDsp(s->stereo.resize(2, block)); r != Status::ok)
                return r;
            if (auto r = fromDsp(s->work.resize(1, block)); r != Status::ok)
                return r;
            if (hasHrtf_)
                if (auto r = fromDsp(s->hrir.prepare(mono, hrtf_)); r != Status::ok)
                    return r;
            if (hasNeural_)
                if (auto r = fromDsp(s->neural.prepare(mono, neuralModel_, cydsp::NeuralBinauralOptions{.005, cfg.neuralTransitionHistoryFrames})); r != Status::ok)
                    return r;
            if (auto r = fromDsp(s->diffraction.prepare(mono)); r != Status::ok)
                return r;
            if (maxPaths_) {
                if (auto r = fromDsp(s->pathOut.resize(maxPaths_, block)); r != Status::ok)
                    return r;
                if (auto r = fromDsp(s->paths.prepare(mono, maxPaths_, cyskalyr::max(.01f, acoustics.maxReflectionDelaySeconds)));
                    r != Status::ok)
                    return r;
            }
            slots_.push_back(std::move(s));
        }
        if (neuralAsync_) {
            neuralRunning_ = true;
            neuralThread_ = std::thread([this] { neuralWorker(); });
        }
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    } catch (const std::system_error&) {
        neuralRunning_ = false;
        neuralAsync_ = false; // no thread available: fall back to synchronous designs
    }
    return Status::ok;
}

void SpatialRenderer::serviceNeural(std::uint32_t slot, SpatialSlot& s, const Vec3& dir) noexcept {
    if (s.hasPendingDesign) {
        const auto st = s.neural.setDesign(s.pendingDesign, s.neuralReady ? transitionFrames_ : 0);
        if (st == cydsp::Status::ok) {
            s.neuralReady = true;
            s.hasPendingDesign = false;
        } // transition_in_progress: retry next block
    }
    const bool moved = !sameDirection(dir, s.neuralPending ? s.neuralRequested : s.neuralDir, neuralCos_);
    if (!s.neuralPending && (moved || (!s.neuralReady && !s.hasPendingDesign))) {
        if (neuralRequests_.push({slot, s.neuralToken, dir})) {
            s.neuralPending = true;
            s.neuralRequested = dir;
        }
    }
}

std::size_t SpatialRenderer::hoaLatency() const noexcept {
    return hoa_.empty() ? 0 : hoa_.front()->decoder.latencyFrames();
}

void SpatialRenderer::resetSlot(std::uint32_t slot) noexcept {
    if (slot >= slots_.size())
        return;
    auto& s = *slots_[slot];
    if (hasHrtf_)
        s.hrir.reset();
    if (hasNeural_)
        s.neural.reset();
    s.diffraction.reset();
    if (maxPaths_) {
        (void)s.paths.setPaths({}, 0);
        s.paths.reset();
    }
    s.mode = SpatialMode::none;
    s.lastDir = {};
    s.fresh = true;
    s.gains.fill(0);
    s.hoa.fill(0);
    s.diffractionMix = 0;
    s.diffractionWanted = false;
    s.reflectionCount = 0;
    ++s.neuralToken; // results still in flight for the previous owner are discarded
    s.neuralReady = s.neuralPending = s.hasPendingDesign = false;
    s.neuralDir = s.neuralRequested = {};
}

void SpatialRenderer::beginBlock(std::size_t n) noexcept {
    frames_ = n;
    if (neuralAsync_) {
        const NeuralResult* r;
        while ((r = neuralResults_.peek()) != nullptr) {
            if (r->slot < slots_.size()) {
                auto& s = *slots_[r->slot];
                if (r->token == s.neuralToken) {
                    s.pendingDesign = r->design;
                    s.hasPendingDesign = true;
                    s.neuralPending = false;
                    s.neuralDir = r->direction;
                }
            }
            neuralResults_.discard();
        }
    }
    for (auto& f : hoa_) {
        auto b = f->field.block(n);
        for (std::size_t ch = 0; ch < hoaChannels_; ++ch)
            std::fill(b.channel(ch).begin(), b.channel(ch).end(), 0.f);
    }
}

void SpatialRenderer::finishBlock(MixerGraph& mixer) noexcept {
    CYPHONYR_TRACE_SCOPE("Audio.spatialDecode");
    const std::size_t n = frames_;
    for (auto& f : hoa_) {
        auto out = f->out.block(n);
        if (f->decoder.process(f->field.block(n), out) != cydsp::Status::ok)
            continue;
        auto bus = mixer.input(f->bus);
        for (std::size_t ch = 0; ch < 2; ++ch) {
            const auto src = out.channel(ch);
            auto dst = bus.channel(ch);
            for (std::size_t i = 0; i < n; ++i)
                dst[i] += src[i];
        }
    }
}

void SpatialRenderer::panGains(const Vec3& dir, std::array<float, maxOutputChannels>& out) const noexcept {
    out.fill(0);
    if (hasVbap_) {
        std::array<double, maxOutputChannels> g{};
        if (vbap_.gains(directionToDsp(dir), std::span<double>(g.data(), speakerChannel_.size())) == cydsp::Status::ok) {
            for (std::size_t k = 0; k < speakerChannel_.size(); ++k)
                out[std::size_t(speakerChannel_[k])] = float(g[k]);
            return;
        }
    }
    const float p = cyskalyr::clamp(-dir.y, -1.f, 1.f); // +1 = fully left (-Y)
    out[0] = cyskalyr::sqrt(.5f * (1 + p));
    out[1] = cyskalyr::sqrt(.5f * (1 - p));
}

void SpatialRenderer::accumulate(SpatialSlot& s, SpatialMode mode, const float* mono, std::size_t n, float g0,
                                 float g1, int bus, MixerGraph& mixer, const Vec3& dir) noexcept {
    auto in = mixer.input(bus);
    const float dg = (g1 - g0) / float(n);
    switch (mode) {
    case SpatialMode::hrtf:
    case SpatialMode::neuralHrtf: {
        const bool neural = mode == SpatialMode::neuralHrtf && hasNeural_;
        if (!hasHrtf_ && !neural)
            break;
        if (neural && neuralAsync_) {
            // designs arrive from the worker (serviceNeural)
        } else if (s.fresh || !sameDirection(dir, s.lastDir, neural ? neuralCos_ : 0.99999f) || s.mode != mode) {
            const auto frames = s.fresh ? 0u : transitionFrames_;
            const auto st = neural ? s.neural.setDirection(directionToDsp(dir), frames)
                                   : s.hrir.setDirection(directionToDsp(dir), frames);
            if (st == cydsp::Status::ok)
                s.lastDir = dir;
        }
        const cydsp::AudioBlock<const float> src(&mono, 1, n);
        auto out = s.stereo.block(n);
        const auto st = neural ? s.neural.process(src, out) : s.hrir.process(src, out);
        if (st != cydsp::Status::ok)
            break;
        const auto l = out.channel(0), r = out.channel(1);
        auto L = in.channel(0), R = in.channel(1);
        for (std::size_t i = 0; i < n; ++i) {
            const float g = g0 + dg * float(i + 1);
            L[i] += l[i] * g;
            R[i] += r[i] * g;
        }
        break;
    }
    case SpatialMode::hoa: {
        const int index = hoaOnBus(bus) ? busToHoa_[std::size_t(bus)] : -1;
        if (index < 0)
            break;
        std::array<double, maxHoaChannels> c{};
        if (cydsp::ambisonicCoefficients(hoaOrder_, directionToDsp(dir), std::span<double>(c.data(), hoaChannels_)) !=
            cydsp::Status::ok)
            break;
        if (s.fresh || s.mode != SpatialMode::hoa)
            s.hoa = c;
        auto field = hoa_[std::size_t(index)]->field.block(n);
        for (std::size_t k = 0; k < hoaChannels_; ++k) {
            auto z = field.channel(k);
            const float c0 = float(s.hoa[k]), dc = float(c[k] - s.hoa[k]) / float(n);
            for (std::size_t i = 0; i < n; ++i) {
                const float t = float(i + 1);
                z[i] += mono[i] * (c0 + dc * t) * (g0 + dg * t);
            }
        }
        s.hoa = c;
        break;
    }
    case SpatialMode::vbap:
    case SpatialMode::none: {
        std::array<float, maxOutputChannels> g{};
        panGains(dir, g);
        if (s.fresh || s.mode != mode)
            s.gains = g;
        for (std::size_t ch = 0; ch < channels_; ++ch) {
            if (g[ch] == 0 && s.gains[ch] == 0)
                continue;
            auto z = in.channel(ch);
            const float a = s.gains[ch], da = (g[ch] - a) / float(n);
            for (std::size_t i = 0; i < n; ++i) {
                const float t = float(i + 1);
                z[i] += mono[i] * (a + da * t) * (g0 + dg * t);
            }
        }
        s.gains = g;
        break;
    }
    }
}

void SpatialRenderer::render(std::uint32_t slot, const SpatialTarget& t, const float* mono, std::size_t n, int bus,
                             MixerGraph& mixer) noexcept {
    if (slot >= slots_.size())
        return;
    auto& s = *slots_[slot];
    const Vec3 dir = directionOf(t.local);
    // ---- early reflections (from the undiffracted source, image-source directions) ----
    if (maxPaths_) {
        const auto count = std::min<std::uint32_t>(t.reflections, std::uint32_t(maxPaths_));
        if (t.reflectionsDirty || count != s.reflectionCount) {
            std::array<cydsp::AcousticPath, maxReflectionsPerVoice> paths{};
            for (std::uint32_t k = 0; k < count; ++k) {
                paths[k].id = k + 1;
                paths[k].arrivalDirection = directionToDsp(directionOf(t.reflectionDir[k]));
                paths[k].delaySeconds = t.reflectionDelay[k];
                paths[k].bandGains = {t.reflectionGains[k][0], t.reflectionGains[k][1], t.reflectionGains[k][2]};
            }
            (void)s.paths.setPaths(std::span<const cydsp::AcousticPath>(paths.data(), count), 128);
            s.reflectionCount = count;
        }
        if (s.paths.activePaths() > 0 || count > 0) {
            const cydsp::AudioBlock<const float> src(&mono, 1, n);
            auto out = s.pathOut.block(n);
            if (s.paths.process(src, out) == cydsp::Status::ok) {
                auto in = mixer.input(bus);
                for (std::size_t k = 0; k < maxPaths_; ++k) {
                    const auto p = s.paths.path(k);
                    std::array<float, maxOutputChannels> g{};
                    panGains(directionOf(directionFromDsp(p.arrivalDirection)), g);
                    const auto x = out.channel(k);
                    for (std::size_t ch = 0; ch < channels_; ++ch) {
                        if (g[ch] == 0)
                            continue;
                        auto z = in.channel(ch);
                        for (std::size_t i = 0; i < n; ++i)
                            z[i] += x[i] * g[ch];
                    }
                }
            }
        }
    }
    // ---- thin-screen diffraction (crossfaded in/out) ----
    const float* direct = mono;
    s.diffractionWanted = t.diffraction;
    if (t.diffraction || s.diffractionMix > 0) {
        if (t.diffraction) {
            cydsp::DiffractionPath p;
            p.sourceToEdgeMetres = metresForDsp(cyskalyr::max(.1f, t.edge.sourceToEdge)); // >= 1 mm
            p.edgeToListenerMetres = metresForDsp(cyskalyr::max(.1f, t.edge.edgeToListener));
            p.edgeOffsetMetres = metresForDsp(t.edge.edgeOffset);
            p.openingWidthMetres = metresForDsp(cyskalyr::max(0.f, t.edge.openingWidth));
            (void)s.diffraction.setPath(p, s.diffractionMix > 0 ? n : 0);
        }
        auto w = s.work.block(n);
        const cydsp::AudioBlock<const float> src(&mono, 1, n);
        if (s.diffraction.process(src, w) == cydsp::Status::ok) {
            const float target = t.diffraction ? 1.f : 0.f, m0 = s.diffractionMix, dm = (target - m0) / float(n);
            auto z = w.channel(0);
            for (std::size_t i = 0; i < n; ++i) {
                const float m = m0 + dm * float(i + 1);
                z[i] = mono[i] * (1 - m) + z[i] * m;
            }
            s.diffractionMix = target;
            direct = z.data();
        }
    }
    // ---- direct path, crossfading renderers when the mode changes ----
    SpatialMode wanted = t.mode == SpatialMode::none ? (hasVbap_ ? SpatialMode::vbap : SpatialMode::hrtf) : t.mode;
    if (wanted == SpatialMode::neuralHrtf && neuralAsync_) {
        serviceNeural(slot, s, dir);
        if (!s.neuralReady)
            wanted = SpatialMode::hrtf; // analytic HRTF until the first neural design lands
    }
    if (s.fresh || s.mode == wanted) {
        accumulate(s, wanted, direct, n, 1, 1, bus, mixer, dir);
    } else {
        accumulate(s, s.mode, direct, n, 1, 0, bus, mixer, dir);
        const auto previous = s.mode;
        s.mode = SpatialMode::none; // forces fresh state in the new renderer path
        accumulate(s, wanted, direct, n, 0, 1, bus, mixer, dir);
        (void)previous;
    }
    s.mode = wanted;
    s.fresh = false;
}
} // namespace detail
} // namespace cyphonyr
