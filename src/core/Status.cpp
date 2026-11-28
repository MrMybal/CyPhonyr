// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#include "cyphonyr/core/Status.h"
namespace cyphonyr {
const char* toString(Status s) noexcept {
    switch (s) {
    case Status::ok:
        return "ok";
    case Status::invalid_argument:
        return "invalid_argument";
    case Status::not_initialized:
        return "not_initialized";
    case Status::already_initialized:
        return "already_initialized";
    case Status::capacity_exceeded:
        return "capacity_exceeded";
    case Status::not_found:
        return "not_found";
    case Status::queue_full:
        return "queue_full";
    case Status::out_of_memory:
        return "out_of_memory";
    case Status::io_error:
        return "io_error";
    case Status::format_error:
        return "format_error";
    case Status::version_mismatch:
        return "version_mismatch";
    case Status::checksum_mismatch:
        return "checksum_mismatch";
    case Status::unsupported:
        return "unsupported";
    case Status::dsp_error:
        return "dsp_error";
    case Status::device_error:
        return "device_error";
    case Status::end_of_stream:
        return "end_of_stream";
    case Status::rejected:
        return "rejected";
    case Status::busy:
        return "busy";
    }
    return "unknown";
}
} // namespace cyphonyr
