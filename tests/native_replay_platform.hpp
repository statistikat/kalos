#pragma once

// Numerical regression baselines are specific to the captured solver and ABI.
// In a universal macOS binary select the oracle for the executing slice.
namespace native_replay {
#if defined(KALOS_TEST_APPLE_QR) && defined(__aarch64__)
inline constexpr bool macos_arm64_qr = true;
#else
inline constexpr bool macos_arm64_qr = false;
#endif
}
