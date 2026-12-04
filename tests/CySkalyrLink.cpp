// Copyright (c) 2026 MrMybal CyberAlien. SPDX-License-Identifier: MIT
// CySkalyr / CySokl wiring: the headers CyPhonyr compiles against match the libraries linked
// into the process (one copy of each, static or shared).
#include "TestHarness.h"
#include <cyskalyr/core/Version.h>
#include <cysokl/types/Version.h>

CY_TEST(cyskalyrHeadersMatchLinkedLibrary) {
    static_assert(cyskalyr::kCySkalyrVersion.major == 0 && cyskalyr::kCySkalyrVersion.minor >= 11);
    CY_CHECK(cyskalyr::linkedVersion() == cyskalyr::kCySkalyrVersion);
}

CY_TEST(cysoklHeadersMatchLinkedLibrary) {
    CY_CHECK(cysokl::linkedVersion() == cysokl::kCySoklVersion);
    // CySkalyr was built against the CySokl that is actually linked (one copy per process).
    CY_CHECK(cyskalyr::builtAgainstCySoklVersion() == cysokl::linkedVersion());
}

CY_TEST_MAIN("CySkalyrLink")
