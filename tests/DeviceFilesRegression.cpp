// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// CyPhonyr::Device file path: a WAV written with CyAudioCore::Files is imported into a bank,
// loaded into RAM and streamed from disk through the read-ahead I/O thread. No sound card.
#include "EngineFixture.h"
#include "cyphonyr/device/AudioFiles.h"
#include <cyaudio/io/AudioFile.h>
#include <chrono>
#include <filesystem>
#include <thread>
using namespace cyphonyr;
using namespace cyphonyr::test;

namespace {
std::filesystem::path writeWav() {
#ifdef CYPHONYR_TEST_OUTPUT_DIR
    std::filesystem::path dir = CYPHONYR_TEST_OUTPUT_DIR;
#else
    std::filesystem::path dir = "test-output";
#endif
    std::filesystem::create_directories(dir);
    const auto path = dir / "tone.wav";
    cyaudio::AudioFileWriter w;
    cyaudio::AudioFileInfo info;
    info.sampleRate = 48000;
    info.channels = 2;
    info.frames = 96000;
    info.encoding = cyaudio::AudioEncoding::float32;
    if (w.open(path, cyaudio::AudioFileFormat::wav, info) != cyaudio::Status::ok)
        return {};
    cydsp::AudioBuffer<float> buf;
    (void)buf.resize(2, 96000);
    for (std::size_t i = 0; i < 96000; ++i) {
        buf.block().channel(0)[i] = float(cyskalyr::sin(double(i) * .03)) * .4f;
        buf.block().channel(1)[i] = float(i % 1000) / 4000.f;
    }
    for (std::size_t at = 0; at < 96000; at += 4000) { // writer blocks are bounded (4096)
        const float* ptrs[2] = {buf.block().channel(0).data() + at, buf.block().channel(1).data() + at};
        if (w.write(cydsp::AudioBlock<const float>(ptrs, 2, 4000)) != cyaudio::Status::ok)
            return {};
    }
    if (w.close() != cyaudio::Status::ok)
        return {};
    return path;
}
} // namespace

CY_TEST(importLoadAndStreamAudioFiles) {
    const auto path = writeWav();
    CY_CHECK(!path.empty() && std::filesystem::exists(path));
    BankSound imported;
    CY_CHECK_OK(importSoundFile(path, SoundId{"tone"}, imported));
    CY_CHECK(imported.channels == 2 && imported.frames == 96000);
    std::vector<float> pcm;
    CY_CHECK_OK(imported.decode(pcm));
    if (pcm.size() != 2 * 96000)
        return;
    CY_CHECK(pcm[96000 + 999] == 999.f / 4000.f); // float WAV round-trips exactly

    AudioEngine engine;
    CY_CHECK_OK(engine.initialize());
    CY_CHECK_OK(loadSoundFile(engine, SoundId{"ram"}, path));
    CY_CHECK_OK(registerStreamFile(engine, SoundId{"disk"}, path));
    VoiceDesc d;
    d.sound = SoundId{"disk"};
    (void)engine.playVoice(d);
    Session s(engine, 2.5, 960);
    s.runUntil(2.5, [](std::size_t) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); });
    CY_CHECK(engine.streamStats().underrunEvents == 0);
    bool exact = true;
    for (std::size_t i = 0; i < 96000; ++i)
        exact = exact && s.recording.block().channel(1)[i] == float(i % 1000) / 4000.f;
    CY_CHECK(exact); // streamed from disk, sample exact
    CY_CHECK(engine.streamStats().activeStreams == 0); // non-looping stream closed at its end
    VoiceDesc r;
    r.sound = SoundId{"ram"};
    (void)engine.playVoice(r);
    Session s2(engine, .5);
    s2.runUntil(.5);
    CY_CHECK_NEAR(s2.recording.block().channel(1)[500], 500.f / 4000.f, 1e-6);
}

CY_TEST_MAIN("DeviceFilesRegression")
