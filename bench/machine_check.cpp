// Measures what PROTOCOL.md section 6.4 and D013 need to know about the timer on this machine:
// the counter's rate, the cost of one counter read and of one clock_gettime(CLOCK_MONOTONIC), and
// whether perf_event_open gives this process any hardware counter. Integer arithmetic only (D004).
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>

#include "itchl3/timer.hpp"

namespace {

constexpr std::uint64_t kReads = 10'000'000;

// Prints value/divisor with three decimals.
void print_ratio(const char* label, std::uint64_t value, std::uint64_t divisor, const char* unit) {
  const std::uint64_t milli = value * 1000 / divisor;
  std::printf("%s: %" PRIu64 ".%03" PRIu64 " %s\n", label, milli / 1000, milli % 1000, unit);
}

void try_counter(const char* name, std::uint64_t config) {
  perf_event_attr attr{};
  attr.size = sizeof attr;
  attr.type = PERF_TYPE_HARDWARE;
  attr.config = config;
  attr.disabled = 1;
  attr.exclude_kernel = 1;
  attr.exclude_hv = 1;
  const long fd = syscall(SYS_perf_event_open, &attr, 0, -1, -1, 0);
  if (fd < 0) {
    std::printf("perf_event_open %s: unavailable, errno %d (%s)\n", name, errno,
                std::strerror(errno));
    return;
  }
  const int f = static_cast<int>(fd);
  ioctl(f, PERF_EVENT_IOC_RESET, 0);
  ioctl(f, PERF_EVENT_IOC_ENABLE, 0);
  volatile std::uint64_t sink = 0;
  for (std::uint64_t i = 0; i < 1'000'000; ++i) sink = sink + i;
  ioctl(f, PERF_EVENT_IOC_DISABLE, 0);
  std::uint64_t count = 0;
  const ssize_t n = read(f, &count, sizeof count);
  close(f);
  std::printf("perf_event_open %s: opened, read %zd bytes, count %" PRIu64
              " over a 1,000,000-step loop\n",
              name, n, count);
}

}  // namespace

int main() {
  const std::uint64_t hz_before = itchl3::calibrate_tsc_hz(1'000'000'000);

  std::uint64_t acc = 0;
  std::uint64_t ns0 = itchl3::monotonic_ns();
  for (std::uint64_t i = 0; i < kReads; ++i) acc += itchl3::read_tsc();
  const std::uint64_t tsc_total_ns = itchl3::monotonic_ns() - ns0;

  ns0 = itchl3::monotonic_ns();
  for (std::uint64_t i = 0; i < kReads; ++i) acc += itchl3::monotonic_ns();
  const std::uint64_t clock_total_ns = itchl3::monotonic_ns() - ns0;

  const std::uint64_t hz_after = itchl3::calibrate_tsc_hz(1'000'000'000);

  std::printf("tsc rate before: %" PRIu64 " Hz\n", hz_before);
  std::printf("tsc rate after: %" PRIu64 " Hz\n", hz_after);
  print_ratio("tsc read with lfence, mean", tsc_total_ns, kReads, "ns");
  print_ratio("clock_gettime(CLOCK_MONOTONIC), mean", clock_total_ns, kReads, "ns");
  try_counter("cycles", PERF_COUNT_HW_CPU_CYCLES);
  try_counter("instructions", PERF_COUNT_HW_INSTRUCTIONS);
  std::printf("checksum %" PRIu64 "\n", acc & 1);
  return 0;
}
