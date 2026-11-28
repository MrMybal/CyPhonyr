// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
#pragma once
#include <cydsp/core/Types.h>
#include <cstdint>
namespace cyphonyr {
// Every public CyPhonyr operation reports a Status; no exception crosses the API, and the
// audio thread never throws.
enum class Status : std::uint8_t {
    ok = 0,
    invalid_argument,
    not_initialized,
    already_initialized,
    capacity_exceeded,
    not_found,
    queue_full,
    out_of_memory,
    io_error,
    format_error,
    version_mismatch,
    checksum_mismatch,
    unsupported,
    dsp_error,
    device_error,
    end_of_stream,
    rejected,
    busy
};
[[nodiscard]] const char* toString(Status) noexcept;
[[nodiscard]] constexpr bool succeeded(Status s) noexcept {
    return s == Status::ok;
}
// Maps a CyDSP status onto the CyPhonyr vocabulary (CyDSP diagnostics stay available to the
// caller through the original value when needed).
[[nodiscard]] constexpr Status fromDsp(cydsp::Status s) noexcept {
    switch (s) {
    case cydsp::Status::ok:
        return Status::ok;
    case cydsp::Status::invalid_spec:
    case cydsp::Status::invalid_argument:
    case cydsp::Status::channel_mismatch:
    case cydsp::Status::block_too_large:
    case cydsp::Status::partial_overlap:
        return Status::invalid_argument;
    case cydsp::Status::not_prepared:
        return Status::not_initialized;
    case cydsp::Status::allocation_failed:
        return Status::out_of_memory;
    case cydsp::Status::end_of_stream:
        return Status::end_of_stream;
    case cydsp::Status::update_queue_full:
        return Status::queue_full;
    case cydsp::Status::io_error:
        return Status::io_error;
    case cydsp::Status::unsupported_format:
    case cydsp::Status::unsupported_backend:
        return Status::unsupported;
    case cydsp::Status::device_unavailable:
    case cydsp::Status::disconnected:
        return Status::device_error;
    case cydsp::Status::incompatible_version:
        return Status::version_mismatch;
    case cydsp::Status::transition_in_progress:
    case cydsp::Status::would_block:
        return Status::busy;
    default:
        return Status::dsp_error;
    }
}
} // namespace cyphonyr
