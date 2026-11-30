#pragma once

#include <cstdint>

// Numerical regression baselines are specific to the captured solver and ABI.
// In a universal macOS binary select the oracle for the executing slice.
namespace native_replay {
#if defined(KALOS_TEST_APPLE_QR) && defined(__aarch64__)
inline constexpr bool macos_arm64_qr = true;
#else
inline constexpr bool macos_arm64_qr = false;
#endif

// The clean calendar battery differences to roundoff. Its final model
// varies across the qualified QR builds, while the detector decisions are
// independently checked against the same frozen reference stream.
struct CleanCalendarReplay {
    const char* orders;
    int mean;
    int outliers;
    std::uint64_t likelihood;
    std::uint64_t aicc;
};

inline constexpr CleanCalendarReplay clean_calendar = macos_arm64_qr
    ? CleanCalendarReplay{"0 1 1 0 1 1", 0, 4, 0x40a3e752afd80d46ULL, 0xc0b3d7d464c02895ULL}
    : CleanCalendarReplay{"0 0 0 0 1 1", 1, 0, 0x40a3dc88dfd112a9ULL, 0xc0b3d63c130445dcULL};
}
