#pragma once

#include <x86intrin.h>

#include <cstdint>

namespace itchl3 {

// Reads the time stamp counter between two lfence instructions, so that neither earlier nor later
// instructions move across the read (PROTOCOL.md section 6.4).
inline std::uint64_t read_tsc() noexcept {
  _mm_lfence();
  const std::uint64_t t = __rdtsc();
  _mm_lfence();
  return t;
}

// CLOCK_MONOTONIC in nanoseconds.
std::uint64_t monotonic_ns() noexcept;

// Counter ticks per second, measured against CLOCK_MONOTONIC over the given interval.
std::uint64_t calibrate_tsc_hz(std::uint64_t interval_ns) noexcept;

}  // namespace itchl3
