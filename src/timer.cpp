#include "itchl3/timer.hpp"

#include <ctime>

namespace itchl3 {

std::uint64_t monotonic_ns() noexcept {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000u +
         static_cast<std::uint64_t>(ts.tv_nsec);
}

namespace {

struct Pair {
  std::uint64_t tsc;  // midpoint of two counter reads around the clock read
  std::uint64_t ns;
  std::uint64_t width;
};

// Reads the clock between two counter reads; of 16 tries, keeps the one with the closest counter
// reads, so that a preemption between the two timers does not skew the calibration.
Pair read_pair() noexcept {
  Pair best{0, 0, UINT64_MAX};
  for (int i = 0; i < 16; ++i) {
    const std::uint64_t a = read_tsc();
    const std::uint64_t ns = monotonic_ns();
    const std::uint64_t b = read_tsc();
    if (b - a < best.width) best = {a + (b - a) / 2, ns, b - a};
  }
  return best;
}

}  // namespace

std::uint64_t calibrate_tsc_hz(std::uint64_t interval_ns) noexcept {
  const Pair start = read_pair();
  while (monotonic_ns() - start.ns < interval_ns) {
  }
  const Pair end = read_pair();
  __extension__ using u128 = unsigned __int128;  // ticks * 1e9 overflows 64 bits past ~6 s
  const u128 ticks = end.tsc - start.tsc;
  return static_cast<std::uint64_t>(ticks * 1'000'000'000u / (end.ns - start.ns));
}

}  // namespace itchl3
