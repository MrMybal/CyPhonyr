// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "core/Trace.h"

int main() {
    int evaluations = 0;
    CYPHONYR_TRACE_VALUE_DEFINE(disabled, "Disabled", "items", UInt64);
    CYPHONYR_TRACE_SCOPE(++evaluations);
    CYPHONYR_TRACE_EVENT(++evaluations);
    CYPHONYR_TRACE_THREAD(++evaluations);
    CYPHONYR_TRACE_LOG(Error, ++evaluations, ++evaluations);
    CYPHONYR_TRACE_VALUE(disabled, ++evaluations);
    return evaluations;
}
