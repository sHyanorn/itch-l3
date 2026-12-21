#pragma once

// `itchl3 bench`: the modes of PROTOCOL.md section 6.3, timed as section 6.4 says, reporting what
// section 6.7 checks a run against.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "itchl3/check.hpp"
#include "itchl3/histogram.hpp"

namespace itchl3 {

// kBook is the book alone, with no listener, over the file decompressed into memory before timing:
// the mode of the same-machine comparison (PROTOCOL.md version 2, section 9).
enum class BenchMode { kInflate, kDecode, kHandler, kLatency, kHandlerMemory, kBook };
inline const char* to_string(BenchMode m) noexcept {
  switch (m) {
    case BenchMode::kInflate:
      return "inflate";
    case BenchMode::kDecode:
      return "decode";
    case BenchMode::kHandler:
      return "handler";
    case BenchMode::kLatency:
      return "latency";
    case BenchMode::kHandlerMemory:
      return "handler-memory";
    case BenchMode::kBook:
      return "book";
  }
  return "handler";
}
inline bool has_book(BenchMode m) noexcept {
  return m == BenchMode::kHandler || m == BenchMode::kLatency || m == BenchMode::kHandlerMemory ||
         m == BenchMode::kBook;
}

// What tests shorten or replace; a slot uses the defaults.
struct BenchSettings {
  std::uint64_t calibration_ns = 1'000'000'000;  // each of the two calibrations
  std::uint64_t empty_regions = 10'000'000;
  std::string cpuinfo = "/proc/cpuinfo";
  std::string proc_stat = "/proc/stat";
  std::string smaps_rollup = "/proc/self/smaps_rollup";
};

struct BenchOptions {
  BenchMode mode = BenchMode::kHandler;
  LevelKind levels = LevelKind::kSorted;
  StudyConfig study;  // the modes with a book
  BenchSettings settings;
  IndexKind index = IndexKind::kOpen;  // the modes with a book
};

struct BenchResult {
  BenchMode mode = BenchMode::kHandler;
  LevelKind levels = LevelKind::kSorted;
  IndexKind index = IndexKind::kOpen;
  std::string start_utc, end_utc;
  std::uint64_t input_bytes = 0;
  std::uint64_t stream_bytes = 0;
  std::uint64_t messages = 0;                                 // every mode but inflate
  std::array<std::uint64_t, kMessageTypes.size()> by_type{};  // decode
  std::uint64_t cycles = 0;                                   // the timed part
  std::uint64_t hz_before = 0, hz_after = 0;
  std::uint64_t empty_regions = 0;
  CycleHistogram empty;       // the cost of an empty timed region, in cycles
  std::uint64_t wall_ns = 0;  // modes with a book: from opening the file to the last message
  std::vector<CycleHistogram> latency;  // latency: one per type, then one over all messages
  std::vector<EventDigest> digests;     // modes with a book
  // The time of each digest, in cycles, taken right after its System Event outside the timed part.
  std::vector<std::uint64_t> digest_cycles;
  // Every mode but inflate: the frames skipped for a type outside the table, no messages (D048).
  UnknownTypes unknown_types;
  // Modes with a book: the bytes of the order pool and the index, the process's anonymous memory
  // in huge pages once the book is built (AnonHugePages of smaps_rollup), the minor page faults
  // taken while the messages are read, and the bytes of the level arena touched before them.
  std::uint64_t pool_bytes = 0, index_bytes = 0, huge_page_bytes = 0, loop_minor_faults = 0;
  std::uint64_t arena_touch_bytes = 0;
  // For the busy check of section 6.7: the vCPUs the process may run on, the busy ticks of
  // /proc/stat summed over every other vCPU between the start and the end of the run, and the
  // run's wall time over the same interval.
  std::vector<std::uint32_t> pinned;
  std::uint64_t other_busy_ticks = 0;
  std::uint64_t ticks_per_second = 0;
  std::uint64_t run_ns = 0;

  // The counter's rate for turning cycles into time: the mean of the two calibrations, rounded
  // down to whole hertz.
  std::uint64_t hz() const noexcept { return (hz_before + hz_after) / 2; }
};

// Whole nanoseconds, rounded down.
std::uint64_t cycles_to_ns(std::uint64_t cycles, std::uint64_t hz) noexcept;
// Whole messages per second, rounded down; 0 if no cycles were counted.
std::uint64_t per_second(std::uint64_t messages, std::uint64_t cycles, std::uint64_t hz) noexcept;

// Refuses (std::runtime_error) a machine whose cpuinfo lacks constant_tsc or nonstop_tsc. Throws
// what reading the input throws: FrameError, GzipError, TruncatedStream, and in the modes with a
// book DataError and CapacityError.
BenchResult run_bench(const std::string& path, const BenchOptions& options);
std::string bench_report(const BenchResult& r, const std::string& path);

}  // namespace itchl3
