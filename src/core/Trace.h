// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once

// Private instrumentation only. OFF needs neither dependency headers nor runtime.
#if defined(CYPHONYR_TRACE) && CYPHONYR_TRACE
#include <CyInsightLib/Macros.hpp>
#define CYPHONYR_TRACE_SCOPE(name) CYI_SCOPE("CyPhonyr." name)
#define CYPHONYR_TRACE_EVENT(name) CYI_EVENT("CyPhonyr." name)
#define CYPHONYR_TRACE_LOG(level, category, message) CYI_LOG(level, "CyPhonyr." category, message)
#define CYPHONYR_TRACE_THREAD(name) CYI_THREAD_NAME("CyPhonyr." name)
#define CYPHONYR_TRACE_VALUE_DEFINE(id, name, unit, type)                                          \
    CYI_VALUE_DEFINE(id, "CyPhonyr." name, unit, type)
#define CYPHONYR_TRACE_VALUE(id, value) CYI_VALUE_SET(id, value)
#else
#define CYPHONYR_TRACE_SCOPE(...) ((void)0)
#define CYPHONYR_TRACE_EVENT(...) ((void)0)
#define CYPHONYR_TRACE_LOG(...) ((void)0)
#define CYPHONYR_TRACE_THREAD(...) ((void)0)
#define CYPHONYR_TRACE_VALUE_DEFINE(...) static_assert(true, "")
#define CYPHONYR_TRACE_VALUE(...) ((void)0)
#endif

namespace cyphonyr::trace {
CYPHONYR_TRACE_VALUE_DEFINE(physicalVoices, "Voices.physical", "voices", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(virtualVoices, "Voices.virtual", "voices", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(blockTime, "Audio.block", "ns", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(masterPeak, "Master.truePeak", "dBTP", Double);
CYPHONYR_TRACE_VALUE_DEFINE(masterRms, "Master.rms", "dB", Double);
CYPHONYR_TRACE_VALUE_DEFINE(limiterReduction, "Master.limiterReduction", "dB", Double);
CYPHONYR_TRACE_VALUE_DEFINE(promotions, "Voices.promotions", "voices", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(demotions, "Voices.demotions", "voices", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(commandDrops, "Queues.commandsDropped", "commands", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(notificationDrops, "Queues.notificationsDropped", "notifications",
                            UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(streamUnderruns, "Streaming.underruns", "events", UInt64);
CYPHONYR_TRACE_VALUE_DEFINE(streams, "Streaming.active", "streams", UInt64);
} // namespace cyphonyr::trace
