// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// ".cybank" format 2 — self-contained little-endian sectioned binary format.
// Format 2 (CyPhonyr 0.2): distances in centimetres (CUES: Attenuation min/max distance).
// Format 1 (CyPhonyr 0.1, metres) is refused with a message; there is no compatibility reader.
//
//   Header (24 B): magic "CYBANK\x1A\n" | u32 formatVersion | u32 sectionCount
//                  | u32 tableCrc | u32 reserved
//   Table  (40 B per section): u32 type | u32 compressor | u64 offset | u64 storedSize
//                  | u64 rawSize | u32 crc32(stored bytes) | u32 reserved
//   Sections: each payload starts with a u16 section version. Unknown section types are
//   skipped (forward compatible); a newer section version is reported as version_mismatch.
#include "cyphonyr/banks/SoundBank.h"
#include <cstring>
#include <limits>
#include <new>
namespace cyphonyr {
namespace {
constexpr unsigned char magic[8] = {'C', 'Y', 'B', 'A', 'N', 'K', 0x1A, '\n'};
constexpr std::uint32_t secMeta = fourcc('M', 'E', 'T', 'A'), secSounds = fourcc('S', 'O', 'U', 'N'),
                        secPcm = fourcc('P', 'C', 'M', 'D'), secCues = fourcc('C', 'U', 'E', 'S'),
                        secEvents = fourcc('E', 'V', 'N', 'T'), secRtpc = fourcc('R', 'T', 'P', 'C'),
                        secSwitch = fourcc('S', 'W', 'I', 'T'), secSnap = fourcc('S', 'N', 'A', 'P'),
                        secMusic = fourcc('M', 'U', 'S', 'I'), secConc = fourcc('C', 'O', 'N', 'C');
constexpr std::uint16_t sectionVersion = 1;
constexpr std::size_t headerSize = 24, entrySize = 40;

struct Writer {
    std::vector<std::byte> b;
    void u8(std::uint8_t v) {
        b.push_back(std::byte(v));
    }
    void u16(std::uint16_t v) {
        for (int i = 0; i < 2; ++i)
            u8(std::uint8_t(v >> (8 * i)));
    }
    void u32(std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            u8(std::uint8_t(v >> (8 * i)));
    }
    void u64(std::uint64_t v) {
        for (int i = 0; i < 8; ++i)
            u8(std::uint8_t(v >> (8 * i)));
    }
    void f32(float v) {
        std::uint32_t u;
        std::memcpy(&u, &v, 4);
        u32(u);
    }
    void f64(double v) {
        std::uint64_t u;
        std::memcpy(&u, &v, 8);
        u64(u);
    }
    void str(const std::string& s) {
        u32(std::uint32_t(s.size()));
        for (char c : s)
            u8(std::uint8_t(c));
    }
    template <class T> void id(T v) {
        u64(v.value);
    }
};
struct Reader {
    std::span<const std::byte> b;
    std::size_t at = 0;
    bool ok = true;
    bool need(std::size_t n) {
        if (!ok || n > b.size() - at) {
            ok = false;
            return false;
        }
        return true;
    }
    std::uint8_t u8() {
        if (!need(1))
            return 0;
        return std::uint8_t(b[at++]);
    }
    std::uint16_t u16() {
        std::uint16_t v = 0;
        for (int i = 0; i < 2; ++i)
            v = std::uint16_t(v | std::uint16_t(u8()) << (8 * i));
        return v;
    }
    std::uint32_t u32() {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= std::uint32_t(u8()) << (8 * i);
        return v;
    }
    std::uint64_t u64() {
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
            v |= std::uint64_t(u8()) << (8 * i);
        return v;
    }
    float f32() {
        const auto u = u32();
        float v;
        std::memcpy(&v, &u, 4);
        return v;
    }
    double f64() {
        const auto u = u64();
        double v;
        std::memcpy(&v, &u, 8);
        return v;
    }
    std::string str() {
        const auto n = u32();
        if (!need(n))
            return {};
        std::string s(reinterpret_cast<const char*>(b.data() + at), n);
        at += n;
        return s;
    }
    // Bounded element count: every element needs at least `minBytes`.
    std::uint32_t count(std::size_t minBytes = 1) {
        const auto n = u32();
        if (ok && minBytes && n > (b.size() - at) / minBytes)
            ok = false;
        return ok ? n : 0;
    }
    template <class T> T id() {
        return T{u64()};
    }
};

void writeCurve(Writer& w, const RtpcCurve& c) {
    w.u8(std::uint8_t(c.shape));
    w.u32(std::uint32_t(c.points.size()));
    for (const auto& p : c.points) {
        w.f32(p.x);
        w.f32(p.y);
    }
}
RtpcCurve readCurve(Reader& r) {
    RtpcCurve c;
    c.shape = CurveShape(r.u8());
    const auto n = r.count(8);
    c.points.resize(n);
    for (auto& p : c.points) {
        p.x = r.f32();
        p.y = r.f32();
    }
    return c;
}
// Format 2: distances in cm.
void writeAttenuation(Writer& w, const Attenuation& a) {
    w.u8(std::uint8_t(a.curve));
    w.f32(a.minDistance);
    w.f32(a.maxDistance);
    w.f32(a.rolloff);
}
Attenuation readAttenuation(Reader& r) {
    Attenuation a;
    a.curve = DistanceCurve(r.u8());
    a.minDistance = r.f32();
    a.maxDistance = r.f32();
    a.rolloff = r.f32();
    return a;
}
void writeCue(Writer& w, const CueDesc& c) {
    w.id(c.id);
    w.u32(std::uint32_t(c.nodes.size()));
    for (const auto& n : c.nodes) {
        w.u8(std::uint8_t(n.type));
        w.f32(n.volumeDb);
        w.f32(n.pitchSemitones);
        w.f32(n.volumeRandomDb);
        w.f32(n.pitchRandomSemitones);
        w.u32(std::uint32_t(n.children.size()));
        for (auto ch : n.children)
            w.u32(ch);
        w.id(n.sound);
        w.u8(std::uint8_t(n.procedural.kind));
        w.f32(n.procedural.frequencyHz);
        w.f32(n.procedural.amplitude);
        w.u32(std::uint32_t(n.weights.size()));
        for (float x : n.weights)
            w.f32(x);
        w.u32(n.avoidRepeat);
        w.u8(n.sequenceLoop);
        w.id(n.switchGroup);
        w.u32(std::uint32_t(n.switchValues.size()));
        for (auto v : n.switchValues)
            w.id(v);
        w.u32(n.defaultChild);
        w.id(n.blendRtpc);
        w.u32(std::uint32_t(n.blendRanges.size()));
        for (const auto& r : n.blendRanges) {
            w.f32(r.start);
            w.f32(r.fullStart);
            w.f32(r.fullEnd);
            w.f32(r.end);
        }
        w.u32(std::uint32_t(n.bindings.size()));
        for (const auto& b : n.bindings) {
            w.id(b.rtpc);
            w.u8(std::uint8_t(b.target));
            writeCurve(w, b.curve);
        }
    }
    w.u32(c.root);
    w.id(c.bus);
    w.u8(c.priority);
    w.id(c.group);
    writeAttenuation(w, c.attenuation);
    w.f32(c.reverbSendDb);
    w.f32(c.fadeInMs);
    w.u8(c.spatial);
}
CueDesc readCue(Reader& r) {
    CueDesc c;
    c.id = r.id<CueId>();
    c.nodes.resize(r.count(40));
    for (auto& n : c.nodes) {
        n.type = CueNodeType(r.u8());
        n.volumeDb = r.f32();
        n.pitchSemitones = r.f32();
        n.volumeRandomDb = r.f32();
        n.pitchRandomSemitones = r.f32();
        n.children.resize(r.count(4));
        for (auto& ch : n.children)
            ch = r.u32();
        n.sound = r.id<SoundId>();
        n.procedural.kind = ProceduralKind(r.u8());
        n.procedural.frequencyHz = r.f32();
        n.procedural.amplitude = r.f32();
        n.weights.resize(r.count(4));
        for (auto& x : n.weights)
            x = r.f32();
        n.avoidRepeat = r.u32();
        n.sequenceLoop = r.u8() != 0;
        n.switchGroup = r.id<SwitchGroupId>();
        n.switchValues.resize(r.count(8));
        for (auto& v : n.switchValues)
            v = r.id<SwitchValueId>();
        n.defaultChild = r.u32();
        n.blendRtpc = r.id<RtpcId>();
        n.blendRanges.resize(r.count(16));
        for (auto& b : n.blendRanges) {
            b.start = r.f32();
            b.fullStart = r.f32();
            b.fullEnd = r.f32();
            b.end = r.f32();
        }
        n.bindings.resize(r.count(14));
        for (auto& b : n.bindings) {
            b.rtpc = r.id<RtpcId>();
            b.target = CueTarget(r.u8());
            b.curve = readCurve(r);
        }
    }
    c.root = r.u32();
    c.bus = r.id<BusId>();
    c.priority = r.u8();
    c.group = r.id<ConcurrencyGroupId>();
    c.attenuation = readAttenuation(r);
    c.reverbSendDb = r.f32();
    c.fadeInMs = r.f32();
    c.spatial = r.u8() != 0;
    return c;
}
void writeEvent(Writer& w, const EventDesc& e) {
    w.id(e.id);
    w.u32(std::uint32_t(e.actions.size()));
    for (const auto& a : e.actions) {
        w.u8(std::uint8_t(a.type));
        w.id(a.cue);
        w.f32(a.fadeMs);
        w.id(a.group);
        w.id(a.value);
        w.id(a.rtpc);
        w.f32(a.number);
        w.id(a.snapshot);
        w.id(a.bus);
        w.id(a.segment);
        w.u8(std::uint8_t(a.sync));
        w.id(a.sound);
        w.u32(a.stem);
    }
}
EventDesc readEvent(Reader& r) {
    EventDesc e;
    e.id = r.id<EventId>();
    e.actions.resize(r.count(70));
    for (auto& a : e.actions) {
        a.type = ActionType(r.u8());
        a.cue = r.id<CueId>();
        a.fadeMs = r.f32();
        a.group = r.id<SwitchGroupId>();
        a.value = r.id<SwitchValueId>();
        a.rtpc = r.id<RtpcId>();
        a.number = r.f32();
        a.snapshot = r.id<SnapshotId>();
        a.bus = r.id<BusId>();
        a.segment = r.id<SegmentId>();
        a.sync = MusicSync(r.u8());
        a.sound = r.id<SoundId>();
        a.stem = r.u32();
    }
    return e;
}

struct Section {
    std::uint32_t type, compressor;
    std::vector<std::byte> raw;
};
} // namespace

Status NativeBankCodec::encode(const SoundBankData& bank, std::vector<std::byte>& out, IPayloadCompressor* compressor) {
    try {
        std::vector<Section> sections;
        {
            Writer w;
            w.u16(sectionVersion);
            w.id(bank.id);
            w.u32(bank.contentVersion);
            w.str(bank.name);
            sections.push_back({secMeta, 0, std::move(w.b)});
        }
        {
            Writer w;
            w.u16(sectionVersion);
            w.u32(std::uint32_t(bank.sounds.size()));
            for (std::size_t i = 0; i < bank.sounds.size(); ++i) {
                const auto& s = bank.sounds[i];
                const std::size_t sampleBytes = s.format == SampleFormat::int16 ? 2 : 4;
                if (s.payload.size() != std::size_t(s.frames) * s.channels * sampleBytes || !s.desc.id.valid())
                    return Status::invalid_argument;
                w.id(s.desc.id);
                w.f64(s.desc.sampleRate);
                w.u8(s.desc.loop);
                w.u64(s.desc.loopStart);
                w.u64(s.desc.loopEnd);
                w.u32(s.channels);
                w.u64(s.frames);
                w.u8(std::uint8_t(s.format));
                w.u8(std::uint8_t(s.storage));
                w.u32(std::uint32_t(i)); // PCMD ordinal
            }
            sections.push_back({secSounds, 0, std::move(w.b)});
        }
        for (const auto& s : bank.sounds) {
            Section pcm{secPcm, 0, {}};
            Writer w;
            w.u16(sectionVersion);
            w.b.insert(w.b.end(), s.payload.begin(), s.payload.end());
            pcm.raw = std::move(w.b);
            sections.push_back(std::move(pcm));
        }
        auto list = [&](std::uint32_t type, auto& items, auto&& fn) {
            Writer w;
            w.u16(sectionVersion);
            w.u32(std::uint32_t(items.size()));
            for (const auto& x : items)
                fn(w, x);
            sections.push_back({type, 0, std::move(w.b)});
        };
        list(secCues, bank.cues, writeCue);
        list(secEvents, bank.events, writeEvent);
        list(secRtpc, bank.rtpcs, [](Writer& w, const RtpcDesc& d) {
            w.id(d.id);
            w.f32(d.minimum);
            w.f32(d.maximum);
            w.f32(d.defaultValue);
            w.f32(d.smoothingMs);
        });
        list(secSwitch, bank.switchGroups, [](Writer& w, const SwitchGroupDesc& d) {
            w.id(d.id);
            w.id(d.defaultValue);
        });
        list(secSnap, bank.snapshots, [](Writer& w, const SnapshotDesc& d) {
            w.id(d.id);
            w.u32(std::uint32_t(d.buses.size()));
            for (const auto& b : d.buses) {
                w.id(b.bus);
                w.f32(b.volumeDb);
                w.f32(b.lowpassHz);
            }
            w.f32(d.fadeInMs);
            w.f32(d.fadeOutMs);
        });
        list(secMusic, bank.segments, [](Writer& w, const MusicSegmentDesc& d) {
            w.id(d.id);
            w.u32(std::uint32_t(d.stems.size()));
            for (const auto& s : d.stems) {
                w.id(s.sound);
                w.f32(s.volumeDb);
            }
            w.u32(std::uint32_t(d.tempo.size()));
            for (const auto& t : d.tempo) {
                w.f64(t.startBeat);
                w.f64(t.bpm);
                w.u32(t.beatsPerBar);
            }
            w.f64(d.lengthBeats);
            w.f64(d.exitCueBeat);
            w.u8(d.loop);
            w.id(d.bus);
        });
        list(secConc, bank.concurrency, [](Writer& w, const ConcurrencyGroupDesc& d) {
            w.id(d.id);
            w.u32(d.maxInstances);
            w.u8(std::uint8_t(d.policy));
            w.f32(d.cooldownMs);
            w.f32(d.stealFadeMs);
        });

        // ---- compress PCM sections, lay out the file ----
        struct Stored {
            std::uint32_t type, compressor;
            std::vector<std::byte> bytes;
            std::uint64_t raw;
        };
        std::vector<Stored> stored;
        for (auto& s : sections) {
            Stored st{s.type, 0, {}, s.raw.size()};
            if (s.type == secPcm && compressor && compressor->id() != 0) {
                if (auto r = compressor->compress(s.raw, st.bytes); r != Status::ok)
                    return r;
                st.compressor = compressor->id();
            } else {
                st.bytes = std::move(s.raw);
            }
            stored.push_back(std::move(st));
        }
        Writer table;
        std::uint64_t offset = headerSize + entrySize * stored.size();
        for (const auto& s : stored) {
            table.u32(s.type);
            table.u32(s.compressor);
            table.u64(offset);
            table.u64(s.bytes.size());
            table.u64(s.raw);
            table.u32(crc32(s.bytes));
            table.u32(0);
            offset += s.bytes.size();
        }
        Writer head;
        for (auto c : magic)
            head.u8(c);
        head.u32(formatVersion);
        head.u32(std::uint32_t(stored.size()));
        head.u32(crc32(table.b));
        head.u32(0);
        out = std::move(head.b);
        out.insert(out.end(), table.b.begin(), table.b.end());
        for (const auto& s : stored)
            out.insert(out.end(), s.bytes.begin(), s.bytes.end());
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    }
}

BankFormatCheck NativeBankCodec::checkHeader(std::span<const std::byte> in) noexcept {
    if (in.size() < headerSize || std::memcmp(in.data(), magic, sizeof(magic)) != 0)
        return {Status::format_error, 0, "not a .cybank file (bad magic or truncated header)"};
    Reader h{in, sizeof(magic)};
    const auto version = h.u32();
    if (version == formatVersion)
        return {Status::ok, version, ""};
    if (version == 1)
        return {Status::version_mismatch, version,
                ".cybank format 1 (CyPhonyr 0.1, distances in metres) is no longer read: rebuild the bank "
                "with CyPhonyr 0.2 or later (format 2, distances in centimetres)"};
    if (version > formatVersion)
        return {Status::version_mismatch, version,
                ".cybank written by a newer CyPhonyr (format above 2): update CyPhonyr to read it"};
    return {Status::format_error, version, ".cybank header with an invalid format version (0)"};
}

Status NativeBankCodec::decode(std::span<const std::byte> in, SoundBankData& out, const CompressorRegistry& compressors) {
    try {
        if (const auto check = checkHeader(in); check.status != Status::ok)
            return check.status;
        Reader h{in, sizeof(magic)};
        (void)h.u32(); // format version (checked above)
        const auto count = h.u32();
        const auto tableCrc = h.u32();
        if (count > (in.size() - headerSize) / entrySize)
            return Status::format_error;
        const auto tableBytes = in.subspan(headerSize, entrySize * count);
        if (crc32(tableBytes) != tableCrc)
            return Status::checksum_mismatch;
        SoundBankData bank;
        std::vector<std::vector<std::byte>> pcm;
        struct SoundRef {
            std::uint32_t ordinal;
        };
        std::vector<SoundRef> refs;
        Reader t{tableBytes};
        bool sawMeta = false;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto type = t.u32(), comp = t.u32();
            const auto offset = t.u64(), size = t.u64(), raw = t.u64();
            const auto crc = t.u32();
            (void)t.u32();
            if (offset > in.size() || size > in.size() - offset || raw > (std::uint64_t(1) << 40))
                return Status::format_error;
            const auto storedBytes = in.subspan(std::size_t(offset), std::size_t(size));
            if (crc32(storedBytes) != crc)
                return Status::checksum_mismatch;
            std::vector<std::byte> payload;
            if (comp == 0) {
                if (raw != size)
                    return Status::format_error;
                payload.assign(storedBytes.begin(), storedBytes.end());
            } else {
                auto* c = compressors.find(comp);
                if (!c)
                    return Status::unsupported; // bank compressed with an unavailable compressor
                payload.resize(std::size_t(raw));
                if (auto s = c->decompress(storedBytes, payload); s != Status::ok)
                    return s;
            }
            Reader r{payload};
            const auto sv = r.u16();
            if (!r.ok)
                return Status::format_error;
            const bool known = type == secMeta || type == secSounds || type == secPcm || type == secCues ||
                               type == secEvents || type == secRtpc || type == secSwitch || type == secSnap ||
                               type == secMusic || type == secConc;
            if (!known)
                continue; // forward compatibility
            if (sv > sectionVersion)
                return Status::version_mismatch;
            switch (type) {
            case secMeta:
                bank.id = r.id<BankId>();
                bank.contentVersion = r.u32();
                bank.name = r.str();
                sawMeta = true;
                break;
            case secSounds: {
                bank.sounds.resize(r.count(43));
                for (auto& s : bank.sounds) {
                    s.desc.id = r.id<SoundId>();
                    s.desc.sampleRate = r.f64();
                    s.desc.loop = r.u8() != 0;
                    s.desc.loopStart = r.u64();
                    s.desc.loopEnd = r.u64();
                    s.channels = r.u32();
                    s.frames = r.u64();
                    s.format = SampleFormat(r.u8());
                    s.storage = SoundStorage(r.u8());
                    refs.push_back({r.u32()});
                }
                break;
            }
            case secPcm:
                pcm.emplace_back(payload.begin() + 2, payload.end());
                break;
            case secCues:
                bank.cues.resize(r.count(8));
                for (auto& c : bank.cues)
                    c = readCue(r);
                break;
            case secEvents:
                bank.events.resize(r.count(8));
                for (auto& e : bank.events)
                    e = readEvent(r);
                break;
            case secRtpc:
                bank.rtpcs.resize(r.count(24));
                for (auto& d : bank.rtpcs) {
                    d.id = r.id<RtpcId>();
                    d.minimum = r.f32();
                    d.maximum = r.f32();
                    d.defaultValue = r.f32();
                    d.smoothingMs = r.f32();
                }
                break;
            case secSwitch:
                bank.switchGroups.resize(r.count(16));
                for (auto& d : bank.switchGroups) {
                    d.id = r.id<SwitchGroupId>();
                    d.defaultValue = r.id<SwitchValueId>();
                }
                break;
            case secSnap:
                bank.snapshots.resize(r.count(20));
                for (auto& d : bank.snapshots) {
                    d.id = r.id<SnapshotId>();
                    d.buses.resize(r.count(16));
                    for (auto& b : d.buses) {
                        b.bus = r.id<BusId>();
                        b.volumeDb = r.f32();
                        b.lowpassHz = r.f32();
                    }
                    d.fadeInMs = r.f32();
                    d.fadeOutMs = r.f32();
                }
                break;
            case secMusic:
                bank.segments.resize(r.count(40));
                for (auto& d : bank.segments) {
                    d.id = r.id<SegmentId>();
                    d.stems.resize(r.count(12));
                    for (auto& s : d.stems) {
                        s.sound = r.id<SoundId>();
                        s.volumeDb = r.f32();
                    }
                    d.tempo.resize(r.count(20));
                    for (auto& tp : d.tempo) {
                        tp.startBeat = r.f64();
                        tp.bpm = r.f64();
                        tp.beatsPerBar = r.u32();
                    }
                    d.lengthBeats = r.f64();
                    d.exitCueBeat = r.f64();
                    d.loop = r.u8() != 0;
                    d.bus = r.id<BusId>();
                }
                break;
            case secConc:
                bank.concurrency.resize(r.count(21));
                for (auto& d : bank.concurrency) {
                    d.id = r.id<ConcurrencyGroupId>();
                    d.maxInstances = r.u32();
                    d.policy = StealPolicy(r.u8());
                    d.cooldownMs = r.f32();
                    d.stealFadeMs = r.f32();
                }
                break;
            default:
                break;
            }
            if (!r.ok)
                return Status::format_error;
        }
        if (!sawMeta || !t.ok)
            return Status::format_error;
        for (std::size_t i = 0; i < bank.sounds.size(); ++i) {
            if (refs[i].ordinal >= pcm.size())
                return Status::format_error;
            bank.sounds[i].payload = std::move(pcm[refs[i].ordinal]);
            const std::size_t sampleBytes = bank.sounds[i].format == SampleFormat::int16 ? 2 : 4;
            if (bank.sounds[i].payload.size() != std::size_t(bank.sounds[i].frames) * bank.sounds[i].channels * sampleBytes)
                return Status::format_error;
        }
        out = std::move(bank);
        return Status::ok;
    } catch (const std::bad_alloc&) {
        return Status::out_of_memory;
    } catch (const std::length_error&) {
        return Status::format_error;
    }
}
} // namespace cyphonyr
