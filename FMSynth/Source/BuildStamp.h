#pragma once

// Pinned build stamp for reproducible Windows binaries.
//
// JUCE records __DATE__ / __TIME__ in juce_compilationDate (and the MSVC linker
// stamps the PE header unless /Brepro is used), which made every build of the
// same source differ by a few bytes and churned the CI dist commit.
//
// /Brepro undefines these macros on some toolchain versions and leaves them at
// the clock on others, so pin them at source level, where both cases behave the
// same. This header is force-included (/FI) into every translation unit.

#if defined(_MSC_VER)
    #pragma warning(disable: 4005)
#elif defined(__clang__)
    #pragma clang diagnostic ignored "-Wbuiltin-macro-redefined"
#endif

#undef __DATE__
#undef __TIME__

#define __DATE__ "Jan  1 2026"
#define __TIME__ "00:00:00"
