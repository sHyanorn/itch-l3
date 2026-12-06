#include "itchl3/bench.hpp"

#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>
#include <zlib.h>

#include <fstream>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "itchl3/build_info.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/guard.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/json.hpp"
#include "itchl3/timer.hpp"

namespace itchl3 {

const char* to_string(BenchMode m) noexcept {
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

std::uint64_t cycles_to_ns(std::uint64_t cycles, std::uint64_t hz) noexcept {
  __extension__ using u128 = unsigned __int128;
  return hz == 0 ? 0 : static_cast<std::uint64_t>(u128{cycles} * 1'000'000'000u / hz);
}

std::uint64_t per_second(std::uint64_t messages, std::uint64_t cycles, std::uint64_t hz) noexcept {
  __extension__ using u128 = unsigned __int128;
  return cycles == 0 ? 0 : static_cast<std::uint64_t>(u128{messages} * hz / cycles);
}

namespace {

// Makes the compiler keep every field of m, as if the bytes at &m were read here.
template <class T>
void keep(const T& m) noexcept {
  asm volatile("" : : "r"(&m) : "memory");
}

void require_invariant_tsc(const std::string& cpuinfo) {
  std::ifstream f(cpuinfo);
  if (!f) throw std::runtime_error("cannot read " + cpuinfo);
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("flags", 0) != 0) continue;
    std::istringstream words(line.substr(line.find(':') + 1));
    bool constant = false, nonstop = false;
    for (std::string w; words >> w;) {
      constant = constant || w == "constant_tsc";
      nonstop = nonstop || w == "nonstop_tsc";
    }
    if (constant && nonstop) return;
    break;
  }
  throw std::runtime_error(cpuinfo +
                           " lacks constant_tsc or nonstop_tsc; the counter cannot time runs "
                           "(PROTOCOL.md 6.4)");
}

// Busy ticks by vCPU from /proc/stat: user, nice, system, irq and softirq.
std::vector<std::uint64_t> busy_ticks(const std::string& proc_stat) {
  std::ifstream f(proc_stat);
  if (!f) throw std::runtime_error("cannot read " + proc_stat);
  std::vector<std::uint64_t> busy;
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("cpu", 0) != 0 || line.size() < 4 || line[3] < '0' || line[3] > '9') continue;
    std::istringstream in(line.substr(3));
    std::size_t cpu = 0;
    std::uint64_t t[7] = {};
    in >> cpu;
    for (std::uint64_t& v : t) in >> v;
    if (!in)
      throw std::runtime_error(
          std::string("cannot parse ").append(proc_stat).append(": ").append(line));
    if (busy.size() <= cpu) busy.resize(cpu + 1);
    busy[cpu] = t[0] + t[1] + t[2] + t[5] + t[6];
  }
  return busy;
}

// AnonHugePages of smaps_rollup, in bytes.
std::uint64_t anon_huge_bytes(const std::string& smaps_rollup) {
  std::ifstream f(smaps_rollup);
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("AnonHugePages:", 0) != 0) continue;
    std::istringstream in(line.substr(line.find(':') + 1));
    std::uint64_t kib = 0;
    if (in >> kib) return kib * 1024;
    break;
  }
  throw std::runtime_error("cannot read AnonHugePages from " + smaps_rollup);
}

std::uint64_t minor_faults() noexcept {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access): glibc declares ru_minflt in a union
  return static_cast<std::uint64_t>(u.ru_minflt);
}

std::vector<std::uint32_t> pinned_vcpus() {
  cpu_set_t set;
  CPU_ZERO(&set);
  if (sched_getaffinity(0, sizeof set, &set) != 0) throw std::runtime_error("sched_getaffinity");
  std::vector<std::uint32_t> cpus;
  for (std::uint32_t i = 0; i < CPU_SETSIZE; ++i) {
    if (CPU_ISSET(i, &set)) cpus.push_back(i);
  }
  return cpus;
}

void time_inflate(BenchResult& r, const std::string& path) {
  GzipReader gz(path);
  std::vector<std::uint8_t> buf(std::size_t{1} << 20);
  const std::uint64_t t0 = read_tsc();
  for (std::size_t n = 0; (n = gz.read(buf.data(), buf.size())) > 0;) r.stream_bytes += n;
  r.cycles = read_tsc() - t0;
  if (gz.members() == 0) throw GzipError("no gzip member in the input");
  r.input_bytes = gz.compressed_bytes();
}

void time_decode(BenchResult& r, const std::string& path) {
  GzipReader gz(path);
  FrameReader<GzipReader> frames(gz);
  const auto visit = [&r](const auto& m) {
    keep(m);
    ++r.by_type[kTypeIndex[static_cast<unsigned char>(m.h.type)]];
  };
  while (frames.fill() > 0) {
    const std::uint64_t t0 = read_tsc();
    frames.parse([&](std::uint64_t off, Payload p) {
      if (!p.empty()) dispatch(p, off, visit);
    });
    r.cycles += read_tsc() - t0;
  }
  if (gz.members() == 0) throw GzipError("no gzip member in the input");
  r.messages = std::accumulate(r.by_type.begin(), r.by_type.end(), std::uint64_t{0});
  r.stream_bytes = frames.stream_bytes();
  r.input_bytes = gz.compressed_bytes();
}

// The book alone, with no listener: no check and no counter of R-a. The state digest after each
// System Event is the same as the study's, since the books are the same.
template <template <class> class L, class Index>
struct BareBook {
  explicit BareBook(const BookConfig& config) : book(config) {}
  void on_payload(std::uint64_t offset, Payload p) { book.on_payload(offset, p); }
  void record_digest(char event) {
    if (digest_count < digests.size()) digests[digest_count++] = {event, digest(book)};
  }

  Book<L, NoListener, Index> book;
  std::array<EventDigest, 32> digests{};
  std::size_t digest_count = 0;
};

// The digest after the System Event in p, which the reader has just applied.
template <template <class> class L, class Index>
void digest_after_event(Study<L, Index>& study, Payload) {
  study.record_digest();
}
template <template <class> class L, class Index>
void digest_after_event(BareBook<L, Index>& bare, Payload p) {
  bare.record_digest(SystemEvent::decode(p.first<SystemEvent::kLength>()).event_code);
}

// Framing, decoding and the book are timed block by block; in latency mode each message as well.
// The state digest after each System Event is timed apart and left out of both.
template <bool kPerMessage, class Reader, class Source>
void time_frames(BenchResult& r, Reader& reader, FrameReader<Source>& frames,
                 std::array<std::uint64_t, 32>& digest_cycles) {
  const std::uint64_t faults = minor_faults();
  std::size_t digests = 0;
  while (frames.fill() > 0) {
    std::uint64_t excluded = 0;
    const std::uint64_t t0 = read_tsc();
    frames.parse([&](std::uint64_t off, Payload p) {
      if (p.empty()) return;
      if constexpr (kPerMessage) {
        const std::uint64_t a = read_tsc();
        reader.on_payload(off, p);
        const std::uint64_t d = read_tsc() - a;
        r.latency[kTypeIndex[p[0]]].add(d);
        r.latency.back().add(d);
      } else {
        reader.on_payload(off, p);
      }
      ++r.messages;
      if (p[0] == SystemEvent::kType) [[unlikely]] {
        const std::uint64_t a = read_tsc();
        digest_after_event(reader, p);
        const std::uint64_t d = read_tsc() - a;
        excluded += d;
        if (digests < digest_cycles.size()) digest_cycles[digests++] = d;
      }
    });
    r.cycles += read_tsc() - t0 - excluded;
  }
  r.loop_minor_faults = minor_faults() - faults;
  r.stream_bytes = frames.stream_bytes();
}

// Reader is a Study or a BareBook, already built.
template <class Reader>
void time_reader(BenchResult& r, Reader& reader, const std::string& path, const BenchOptions& o) {
  r.huge_page_bytes = anon_huge_bytes(o.settings.smaps_rollup);
  std::array<std::uint64_t, 32> digest_cycles{};  // filled while timing, so no allocation then
  if (o.mode == BenchMode::kLatency) r.latency.resize(kMessageTypes.size() + 1);
  const std::uint64_t open_ns = monotonic_ns();
  GzipReader gz(path);
  if (o.mode == BenchMode::kHandlerMemory || o.mode == BenchMode::kBook) {
    std::vector<std::uint8_t> all;  // decompressed before timing
    constexpr std::size_t kStep = std::size_t{1} << 20;
    for (std::size_t n = kStep; n == kStep;) {
      const std::size_t at = all.size();
      all.resize(at + kStep);
      n = gz.read(all.data() + at, kStep);
      all.resize(at + n);
    }
    MemorySource source(all.data(), all.size());
    FrameReader<MemorySource> frames(source);
    time_frames<false>(r, reader, frames, digest_cycles);
  } else {
    FrameReader<GzipReader> frames(gz);
    if (o.mode == BenchMode::kLatency) {
      time_frames<true>(r, reader, frames, digest_cycles);
    } else {
      time_frames<false>(r, reader, frames, digest_cycles);
    }
  }
  r.wall_ns = monotonic_ns() - open_ns;
  if (gz.members() == 0) throw GzipError("no gzip member in the input");
  r.input_bytes = gz.compressed_bytes();
  r.digests.assign(reader.digests.begin(),
                   reader.digests.begin() + static_cast<std::ptrdiff_t>(reader.digest_count));
  r.digest_cycles.assign(digest_cycles.begin(),
                         digest_cycles.begin() + static_cast<std::ptrdiff_t>(r.digests.size()));
}

template <template <class> class L, class Index>
void time_book(BenchResult& r, const std::string& path, const BenchOptions& o) {
  StudyConfig config = o.study;
  config.digest_at_events = false;  // time_frames takes each digest outside the timed part
  r.pool_bytes = std::uint64_t{config.orders} * sizeof(Order);
  r.arena_touch_bytes = config.arena_touch_bytes;
  if (o.mode == BenchMode::kBook) {
    const auto bare = std::make_unique<BareBook<L, Index>>(config.book());
    r.index_bytes = bare->book.index().bytes();
    time_reader(r, *bare, path, o);
  } else {
    const auto study = std::make_unique<Study<L, Index>>(config);
    r.index_bytes = study->book().index().bytes();
    time_reader(r, *study, path, o);
  }
}

template <template <class> class L>
void time_book_with(BenchResult& r, const std::string& path, const BenchOptions& o) {
  if (o.index == IndexKind::kPaged) {
    time_book<L, PagedOrderIndex>(r, path, o);
  } else {
    time_book<L, OrderIndex>(r, path, o);
  }
}

}  // namespace

BenchResult run_bench(const std::string& path, const BenchOptions& o) {
  require_invariant_tsc(o.settings.cpuinfo);
  BenchResult r;
  r.mode = o.mode;
  r.levels = o.levels;
  r.index = o.index;
  r.start_utc = utc_now();
  r.pinned = pinned_vcpus();
  const std::vector<std::uint64_t> busy0 = busy_ticks(o.settings.proc_stat);
  const std::uint64_t run0 = monotonic_ns();

  r.hz_before = calibrate_tsc_hz(o.settings.calibration_ns);
  r.empty_regions = o.settings.empty_regions;
  for (std::uint64_t i = 0; i < r.empty_regions; ++i) {
    const std::uint64_t t0 = read_tsc();
    r.empty.add(read_tsc() - t0);
  }
  switch (o.mode) {
    case BenchMode::kInflate:
      time_inflate(r, path);
      break;
    case BenchMode::kDecode:
      time_decode(r, path);
      break;
    case BenchMode::kHandler:
    case BenchMode::kLatency:
    case BenchMode::kHandlerMemory:
    case BenchMode::kBook:
      switch (o.levels) {
        case LevelKind::kMap:
          time_book_with<MapLevels>(r, path, o);
          break;
        case LevelKind::kSorted:
          time_book_with<SortedLevels>(r, path, o);
          break;
        case LevelKind::kArray:
          time_book_with<ArrayLevels>(r, path, o);
          break;
      }
      break;
  }
  r.hz_after = calibrate_tsc_hz(o.settings.calibration_ns);

  r.run_ns = monotonic_ns() - run0;
  const std::vector<std::uint64_t> busy1 = busy_ticks(o.settings.proc_stat);
  for (std::size_t cpu = 0; cpu < busy1.size() && cpu < busy0.size(); ++cpu) {
    bool pinned = false;
    for (const std::uint32_t p : r.pinned) pinned = pinned || p == cpu;
    if (!pinned) r.other_busy_ticks += busy1[cpu] - busy0[cpu];
  }
  r.ticks_per_second = static_cast<std::uint64_t>(sysconf(_SC_CLK_TCK));
  r.end_utc = utc_now();
  return r;
}

namespace {

std::string inflate_library() {
#ifdef ZLIBNG_VERSION
  return std::string("zlib-ng ") + ZLIBNG_VERSION;
#else
  return std::string("zlib ") + ZLIB_VERSION;
#endif
}

void write_times(Json& j, const CycleHistogram& h, std::uint64_t hz) {
  static constexpr std::pair<const char*, std::uint32_t> kPercentiles[] = {{"p50_ns", 500'000},
                                                                           {"p90_ns", 900'000},
                                                                           {"p99_ns", 990'000},
                                                                           {"p99_9_ns", 999'000},
                                                                           {"p99_99_ns", 999'900}};
  j.value("count", h.count());
  for (const auto& [name, per_million] : kPercentiles) {
    j.value(name, cycles_to_ns(h.percentile(per_million), hz));
  }
  j.value("max_ns", cycles_to_ns(h.max(), hz));
}

}  // namespace

std::string bench_report(const BenchResult& r, const std::string& path) {
  const std::uint64_t hz = r.hz();
  Json j;
  j.begin_object().value("mode", to_string(r.mode));
  if (has_book(r.mode)) j.value("levels", to_string(r.levels)).value("index", to_string(r.index));
  j.value("file", path).value("input_bytes", r.input_bytes).value("stream_bytes", r.stream_bytes);
  j.value("start_utc", r.start_utc).value("end_utc", r.end_utc);

  j.begin_object("build").value("commit", kBuildInfo.commit);
  j.value("clean", kBuildInfo.clean).value("frozen", kBuildInfo.frozen);
  j.value("compiler", __VERSION__).value("build_type", ITCHL3_BUILD_TYPE);
  j.value("flags", ITCHL3_CXX_FLAGS);
#ifdef ITCHL3_DECODE_PACKED
  j.value("decode", "packed");
#else
  j.value("decode", "memcpy");
#endif
  j.value("inflate_library", inflate_library()).end_object();

  j.begin_object("timer").value("hz_before", r.hz_before).value("hz_after", r.hz_after);
  j.value("hz", hz).value("empty_regions", r.empty_regions);
  j.value("empty_region_p50_cycles", r.empty.percentile(500'000));
  j.value("empty_region_p99_cycles", r.empty.percentile(990'000));
  j.value("empty_region_p50_ns", cycles_to_ns(r.empty.percentile(500'000), hz));
  j.value("empty_region_p99_ns", cycles_to_ns(r.empty.percentile(990'000), hz));
  j.end_object();

  j.value("cycles", r.cycles).value("ns", cycles_to_ns(r.cycles, hz));
  if (r.mode != BenchMode::kInflate) {
    j.value("messages", r.messages);
    j.value("messages_per_second", per_second(r.messages, r.cycles, hz));
  }
  if (has_book(r.mode)) j.value("wall_ns", r.wall_ns);
  if (r.mode == BenchMode::kDecode) {
    j.begin_object("messages_by_type");
    for (std::size_t t = 0; t < kMessageTypes.size(); ++t)
      j.value(std::string(1, kMessageTypes[t]), r.by_type[t]);
    j.end_object();
  }
  if (r.mode == BenchMode::kLatency) {
    j.begin_object("latency").begin_object("all");
    write_times(j, r.latency.back(), hz);
    j.end_object().begin_object("by_type");
    for (std::size_t t = 0; t < kMessageTypes.size(); ++t) {
      if (r.latency[t].count() == 0) continue;
      j.begin_object(std::string(1, kMessageTypes[t]));
      write_times(j, r.latency[t], hz);
      j.end_object();
    }
    j.end_object().end_object();
  }
  if (has_book(r.mode)) {
    write_digests(j, r.digests);
    // Each digest's time, outside the timed part: added to cycles, it gives the work of a timed
    // part that holds the digests, as v1 timed them.
    j.begin_array("digest_times");
    for (std::size_t i = 0; i < r.digests.size() && i < r.digest_cycles.size(); ++i) {
      j.begin_object().value("event", std::string(1, r.digests[i].event));
      j.value("cycles", r.digest_cycles[i]).value("ns", cycles_to_ns(r.digest_cycles[i], hz));
      j.end_object();
    }
    j.end_array();
    j.begin_object("memory").value("pool_bytes", r.pool_bytes).value("index_bytes", r.index_bytes);
    j.value("huge_page_bytes", r.huge_page_bytes).value("loop_minor_faults", r.loop_minor_faults);
    j.value("arena_touch_bytes", r.arena_touch_bytes);
    j.end_object();
  }

  j.begin_object("vcpus").begin_array("pinned");
  for (const std::uint32_t c : r.pinned) j.value("", std::uint64_t{c});
  j.end_array().value("other_busy_ticks", r.other_busy_ticks);
  j.value("ticks_per_second", r.ticks_per_second).value("run_ns", r.run_ns).end_object();
  return j.end_object().str();
}

}  // namespace itchl3
