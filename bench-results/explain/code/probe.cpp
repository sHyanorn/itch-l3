// Probe for experiments E2 and E5 of PLAN.md, linked against the frozen library of tag
// protocol-freeze. It runs the loop of `itchbook bench --mode latency` (src/bench.cpp, time_frames)
// with the handler sized as `itchbook bench` sizes it (src/app.cpp), and also reads the software
// page-fault counter after every message, outside the timed region, so that each fault is charged
// to the message during which it happened. For every System Event it times digest() again on its
// own. Prints one JSON object; integers only.
// Usage: probe FILE PEAK Q|B
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

// Every standard header that the project's headers use comes first, outside the define below.
#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#define private public  // to read the arena's use; nothing is changed through it
#include "itchbook/handler.hpp"
#undef private
#include "itchbook/frame_reader.hpp"
#include "itchbook/gzip_reader.hpp"
#include "itchbook/histogram.hpp"
#include "itchbook/timer.hpp"

using namespace itchbook;

namespace {

int open_fault_counter() {
  perf_event_attr a{};
  a.size = sizeof a;
  a.type = PERF_TYPE_SOFTWARE;
  a.config = PERF_COUNT_SW_PAGE_FAULTS;
  a.exclude_kernel = 1;
  a.exclude_hv = 1;
  const long fd = syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
  if (fd < 0) throw std::runtime_error("perf_event_open for page faults failed");
  return static_cast<int>(fd);
}

std::uint64_t read_counter(int fd) {
  std::uint64_t v = 0;
  if (read(fd, &v, sizeof v) != static_cast<ssize_t>(sizeof v)) {
    throw std::runtime_error("cannot read the page-fault counter");
  }
  return v;
}

std::uint64_t minor_faults() {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return static_cast<std::uint64_t>(u.ru_minflt);
}

std::uint64_t ns(std::uint64_t cycles, std::uint64_t hz) {
  __extension__ using u128 = unsigned __int128;
  return static_cast<std::uint64_t>(u128{cycles} * 1'000'000'000u / hz);
}

void print_times(const char* name, const CycleHistogram& h, std::uint64_t hz, bool comma) {
  std::printf(
      "  \"%s\": {\"count\": %llu, \"p50_ns\": %llu, \"p99_ns\": %llu, \"p99_9_ns\": %llu, ", name,
      static_cast<unsigned long long>(h.count()),
      static_cast<unsigned long long>(ns(h.percentile(500'000), hz)),
      static_cast<unsigned long long>(ns(h.percentile(990'000), hz)),
      static_cast<unsigned long long>(ns(h.percentile(999'000), hz)));
  std::printf("\"p99_99_ns\": %llu, \"max_ns\": %llu}%s\n",
              static_cast<unsigned long long>(ns(h.percentile(999'900), hz)),
              static_cast<unsigned long long>(ns(h.max(), hz)), comma ? "," : "");
}

struct Slow {
  std::uint64_t cycles;
  std::uint32_t faults;
  char type;
};

struct Event {
  char code;
  std::uint64_t cycles;         // on_payload, which includes the digest
  std::uint64_t digest_cycles;  // digest() again, alone, right after
  std::uint32_t live_orders;
  std::uint64_t digest;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: probe FILE PEAK Q|B\n");
    return 2;
  }
  HandlerConfig cfg;  // as src/app.cpp sizes it for `itchbook bench`
  cfg.market = argv[3][0];
  cfg.orders = std::bit_ceil(static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10)));
  cfg.index_slots = std::max<std::uint32_t>(8, 2 * cfg.orders);
  cfg.check_invariants_at_events = false;
  auto handler = std::make_unique<Handler<SortedLevels>>(cfg);

  // Messages whose time is at least 1/500,000 s (2 us) are kept one by one, so that the slowest
  // 0.01% can be ranked exactly; the vector is written once here so that it faults no more.
  constexpr std::size_t kSlowCap = std::size_t{1} << 22;
  std::vector<Slow> slow(kSlowCap);
  std::size_t n_slow = 0;
  std::vector<Event> events;
  events.reserve(32);
  CycleHistogram all, faulted, clean;
  std::array<std::uint64_t, 23> faults_by_type{}, faulted_by_type{};

  const int fd = open_fault_counter();
  const std::uint64_t hz = calibrate_tsc_hz(1'000'000'000);
  const std::uint64_t slow_cycles = hz / 500'000;
  GzipReader gz(argv[1]);
  FrameReader<GzipReader> frames(gz);
  std::uint64_t messages = 0, faults_in_messages = 0, faulting_messages = 0;
  std::uint64_t faults_outside_messages = 0, faulted_cycles = 0, clean_cycles = 0;
  const std::uint64_t rusage0 = minor_faults();
  std::uint64_t last = read_counter(fd);
  while (frames.fill() > 0) {
    std::uint64_t now = read_counter(fd);
    faults_outside_messages += now - last;  // decompression into the block buffer
    last = now;
    frames.parse([&](std::uint64_t off, const std::uint8_t* p, std::size_t len) {
      if (len == 0) return;
      const std::uint64_t a = read_tsc();
      handler->on_payload(off, p, len);
      const std::uint64_t d = read_tsc() - a;
      now = read_counter(fd);
      const std::uint64_t f = now - last;
      last = now;
      const std::size_t t = kTypeIndex[p[0]];
      all.add(d);
      (f > 0 ? faulted : clean).add(d);
      (f > 0 ? faulted_cycles : clean_cycles) += d;
      faults_in_messages += f;
      faulting_messages += f > 0;
      faults_by_type[t] += f;
      faulted_by_type[t] += f > 0;
      if (d >= slow_cycles) {
        if (n_slow == kSlowCap) throw std::runtime_error("more slow messages than kSlowCap");
        slow[n_slow++] = {d, static_cast<std::uint32_t>(f), static_cast<char>(p[0])};
      }
      if (p[0] == 'S') {
        const std::uint64_t b = read_tsc();
        const std::uint64_t g = handler->digest();
        const std::uint64_t dg = read_tsc() - b;
        events.push_back({static_cast<char>(p[11]), d, dg, handler->pool().live(), g});
        last = read_counter(fd);  // faults of the second digest are not charged to a message
      }
      ++messages;
    });
  }
  const std::uint64_t rusage_loop = minor_faults() - rusage0;

  // The slowest messages/10,000 (the share above p99.99), ranked exactly.
  const std::uint64_t top = messages / 10'000;
  std::sort(slow.begin(), slow.begin() + static_cast<std::ptrdiff_t>(n_slow),
            [](const Slow& x, const Slow& y) { return x.cycles > y.cycles; });
  const std::size_t ranked = std::min<std::size_t>(n_slow, top);
  std::uint64_t top_faulted = 0;
  for (std::size_t i = 0; i < ranked; ++i) top_faulted += slow[i].faults > 0;

  std::printf("{\n  \"file\": \"%s\", \"peak\": %s, \"market\": \"%c\", \"hz\": %llu,\n", argv[1],
              argv[2], cfg.market, static_cast<unsigned long long>(hz));
  std::printf(
      "  \"pool_slots\": %u, \"index_slots\": %u, \"pool_peak\": %u, \"arena_bytes_used\": %zu,\n",
      cfg.orders, cfg.index_slots, handler->pool().peak(), handler->arena_.used());
  std::printf("  \"messages\": %llu, \"faults_in_messages\": %llu, \"faulting_messages\": %llu,\n",
              static_cast<unsigned long long>(messages),
              static_cast<unsigned long long>(faults_in_messages),
              static_cast<unsigned long long>(faulting_messages));
  std::printf("  \"faults_outside_messages\": %llu, \"ru_minflt_loop\": %llu,\n",
              static_cast<unsigned long long>(faults_outside_messages),
              static_cast<unsigned long long>(rusage_loop));
  std::printf("  \"top\": %llu, \"slow_kept\": %zu, \"top_ranked\": %zu, \"top_faulted\": %llu,\n",
              static_cast<unsigned long long>(top), n_slow, ranked,
              static_cast<unsigned long long>(top_faulted));
  std::printf("  \"faulted_total_ns\": %llu, \"clean_total_ns\": %llu,\n",
              static_cast<unsigned long long>(ns(faulted_cycles, hz)),
              static_cast<unsigned long long>(ns(clean_cycles, hz)));
  print_times("all", all, hz, true);
  print_times("faulted", faulted, hz, true);
  print_times("clean", clean, hz, true);
  std::printf("  \"by_type\": {");
  bool first = true;
  for (std::size_t t = 0; t < kMessageTypes.size(); ++t) {
    if (faults_by_type[t] == 0) continue;
    std::printf("%s\"%c\": {\"faults\": %llu, \"faulting_messages\": %llu}", first ? "" : ", ",
                kMessageTypes[t], static_cast<unsigned long long>(faults_by_type[t]),
                static_cast<unsigned long long>(faulted_by_type[t]));
    first = false;
  }
  std::printf("},\n  \"system_events\": [");
  for (std::size_t i = 0; i < events.size(); ++i) {
    const Event& e = events[i];
    std::printf(
        "%s{\"event\": \"%c\", \"ns\": %llu, \"digest_alone_ns\": %llu, \"live_orders\": %u, "
        "\"digest\": \"%016llx\"}",
        i == 0 ? "\n    " : ",\n    ", e.code, static_cast<unsigned long long>(ns(e.cycles, hz)),
        static_cast<unsigned long long>(ns(e.digest_cycles, hz)), e.live_orders,
        static_cast<unsigned long long>(e.digest));
  }
  std::printf("\n  ]\n}\n");
  return 0;
}
