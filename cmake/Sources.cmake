# CyPhonyr::Core translation units (grown milestone by milestone).
list(APPEND CYPHONYR_CORE_SOURCES
    src/engine/GameThread.cpp
    src/engine/AudioThread.cpp
    src/engine/Events.cpp
    src/engine/GameAcoustics.cpp
    src/mixer/MixerGraph.cpp
    src/voices/Voices.cpp
    src/events/ParameterSystem.cpp
    src/events/CueNodes.cpp
    src/music/TempoMap.cpp
    src/music/MusicPlayer.cpp
    src/spatial/SpatialRenderer.cpp
    src/spatial/Exciters.cpp
    src/engine/Banks.cpp
    src/banks/SoundBank.cpp
    src/banks/NativeBankCodec.cpp
    src/banks/StreamManager.cpp
)
set(CYPHONYR_DEVICE_SOURCES src/device/AudioFiles.cpp)
