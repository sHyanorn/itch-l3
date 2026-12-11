// The probe of experiments X1 and X2 of ../PLAN.md, linked against the libraries of the commit
// whose p99 is explained (024fd7b, native preset). It runs the loop of `itchl3 bench --mode
// latency` (src/bench.cpp, time_frames) on a book sized as `itchl3 bench` sizes it (src/app.cpp),
// with one of three order indexes: `open` (OrderIndex), `paged` (PagedOrderIndex) or `paged-tc`
// (paged_tc.hpp).
//
//   probe latency FILE OPTIONS    X2: the time of every message, by type, as `itchl3 bench` reports
//   probe attribute FILE OPTIONS  X1: the same loop; after each message that names a resting order,
//                                 outside the timed part, its type, the age of its reference and
//                                 whether its page of the index was freed select the histogram
//   probe selftest                paged-tc against a hash map and a model of its pages
//   OPTIONS: --index open|paged|paged-tc --peak N [--peak-pages P] --arena-touch MIB
//            --market Q|B --out OUT.json     (--peak-pages with paged and paged-tc)
//
// The age of a reference is the largest reference added so far minus the reference, and its class
// is the bit width of that difference: 0 for the newest order, k for an age from 2^(k-1) to
// 2^k - 1. Prints nothing but errors; the report holds integers only. The file of 2025-11-28 is
// refused by name and by size: the probe reads development files only.
#include <sched.h>
#include <sys/resource.h>
#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "itchl3/build_info.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/histogram.hpp"
#include "itchl3/json.hpp"
#include "itchl3/study.hpp"
#include "itchl3/timer.hpp"
#include "paged_tc.hpp"

using namespace itchl3;

namespace {

constexpr std::uint64_t kHeldOutV3Bytes = 4'735'308'661;
constexpr std::size_t kAgeClasses = 34;  // bit widths 0 to 33: references are below 2^32
constexpr std::array<char, 5> kNaming = {'E', 'C', 'X', 'D', 'U'};  // name a resting order
// The three pooled classes of PLAN.md: below 2^12, from 2^12 to below 2^18, 2^18 and above.
constexpr std::array<const char*, 3> kPoolNames = {"below_2_12", "2_12_to_2_18", "2_18_and_above"};

struct Args {
  std::string mode, file, index, out;
  std::uint32_t peak = 0, peak_pages = 0;
  std::uint64_t arena_touch_mib = 0;
  char market = 0;
};

[[noreturn]] void usage() {
  std::fprintf(stderr,
               "usage: probe latency|attribute FILE --index open|paged|paged-tc --peak N\n"
               "             [--peak-pages P] --arena-touch MIB --market Q|B --out OUT.json\n"
               "       probe selftest\n");
  std::exit(2);
}

std::uint64_t number(const char* s) {
  char* end = nullptr;
  const unsigned long long v = std::strtoull(s, &end, 10);
  if (*s == '\0' || *end != '\0' || s[0] == '-') usage();
  return v;
}

Args parse(int argc, char** argv) {
  if (argc < 3 || (argc - 3) % 2 != 0) usage();
  Args a;
  a.mode = argv[1];
  a.file = argv[2];
  if (a.mode != "latency" && a.mode != "attribute") usage();
  bool touch = false;
  for (int i = 3; i + 1 < argc; i += 2) {
    const std::string k = argv[i];
    const char* v = argv[i + 1];
    if (k == "--index") {
      a.index = v;
    } else if (k == "--peak") {
      a.peak = static_cast<std::uint32_t>(number(v));
    } else if (k == "--peak-pages") {
      a.peak_pages = static_cast<std::uint32_t>(number(v));
    } else if (k == "--arena-touch") {
      a.arena_touch_mib = number(v);
      touch = true;
    } else if (k == "--market") {
      a.market = v[0];
    } else if (k == "--out") {
      a.out = v;
    } else {
      usage();
    }
  }
  const bool paged = a.index == "paged" || a.index == "paged-tc";
  if (!paged && a.index != "open") usage();
  if (a.peak == 0 || a.out.empty() || !touch || (a.market != 'Q' && a.market != 'B')) usage();
  if (paged != (a.peak_pages != 0)) usage();
  return a;
}

void refuse_held_out(const std::string& path) {
  const std::string name = path.substr(path.find_last_of('/') + 1);
  struct stat st{};
  const bool sized =
      ::stat(path.c_str(), &st) == 0 && static_cast<std::uint64_t>(st.st_size) == kHeldOutV3Bytes;
  if (sized || std::regex_match(name, std::regex(R"(S\d{6}-v50\.txt\.gz)"))) {
    throw std::runtime_error(path +
                             " has the name or the size of a held-out file; the probe reads "
                             "development files only");
  }
}

std::uint64_t anon_huge_bytes() {
  std::ifstream f("/proc/self/smaps_rollup");
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("AnonHugePages:", 0) != 0) continue;
    std::istringstream in(line.substr(line.find(':') + 1));
    std::uint64_t kib = 0;
    if (in >> kib) return kib * 1024;
    break;
  }
  throw std::runtime_error("cannot read AnonHugePages from /proc/self/smaps_rollup");
}

std::uint64_t minor_faults() noexcept {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return static_cast<std::uint64_t>(u.ru_minflt);
}

std::vector<std::uint32_t> pinned_vcpus() {
  cpu_set_t set;
  CPU_ZERO(&set);
  if (sched_getaffinity(0, sizeof set, &set) != 0) throw std::runtime_error("sched_getaffinity");
  std::vector<std::uint32_t> out;
  for (std::uint32_t i = 0; i < CPU_SETSIZE; ++i) {
    if (CPU_ISSET(i, &set)) out.push_back(i);
  }
  return out;
}

std::string utc_now() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
  gmtime_r(&t, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}

std::uint64_t ns(std::uint64_t cycles, std::uint64_t hz) {
  __extension__ using u128 = unsigned __int128;
  return static_cast<std::uint64_t>(u128{cycles} * 1'000'000'000u / hz);
}

void write_times(Json& j, const CycleHistogram& h, std::uint64_t hz) {
  j.value("count", h.count());
  j.value("p50_ns", ns(h.percentile(500'000), hz)).value("p90_ns", ns(h.percentile(900'000), hz));
  j.value("p99_ns", ns(h.percentile(990'000), hz));
  j.value("p99_9_ns", ns(h.percentile(999'000), hz));
  j.value("p99_99_ns", ns(h.percentile(999'900), hz)).value("max_ns", ns(h.max(), hz));
}

std::uint64_t be64(const std::uint8_t* p) noexcept {
  std::uint64_t v = 0;
  for (int i = 0; i < 8; ++i) v = v << 8 | p[i];
  return v;
}

// live_pages() of the two paged indexes; the open index has no pages.
template <class Index>
std::uint32_t live_pages(const Index& index) noexcept {
  if constexpr (requires { index.live_pages(); }) {
    return index.live_pages();
  } else {
    return 0;
  }
}

// What X1 keeps per message type that names a resting order.
struct Attribution {
  // [age class][0: the page stays in use or the index is open, 1: the erase freed the page]
  std::vector<std::array<CycleHistogram, 2>> by_age{kAgeClasses};
  std::array<CycleHistogram, 3> pooled;
  CycleHistogram all;
};

std::size_t pool_of(unsigned age_class) noexcept {
  return age_class <= 12   ? 0
         : age_class <= 18 ? 1
                           : 2;  // widths 13 to 18 are ages 2^12 to 2^18 - 1
}

template <class Index>
StudyConfig config_of(const Args& a) {
  StudyConfig c;  // as src/app.cpp sizes it for `itchl3 bench`
  c.market = a.market;
  c.orders = std::bit_ceil(a.peak);
  c.index_slots = std::max<std::uint32_t>(8, 2 * c.orders);
  if constexpr (std::is_same_v<Index, PagedOrderIndex>) c.index_pages = a.peak_pages;
  if constexpr (std::is_same_v<Index, PagedTcIndex>) c.index_slots = a.peak_pages;
  c.check_invariants_at_events = false;
  c.digest_at_events = false;  // each digest is taken outside the timed part
  c.arena_touch_bytes = a.arena_touch_mib << 20;
  return c;
}

template <class Index>
int run(const Args& a) {
  refuse_held_out(a.file);
  const bool attribute = a.mode == "attribute";
  const std::string start = utc_now();
  const std::uint64_t hz_before = calibrate_tsc_hz(1'000'000'000);
  const StudyConfig config = config_of<Index>(a);
  const auto study = std::make_unique<Study<SortedLevels, Index>>(config);
  const Index& index = study->book().index();

  std::vector<CycleHistogram> latency(kMessageTypes.size() + 1);
  std::vector<Attribution> attribution(attribute ? kNaming.size() : 0);
  std::array<std::uint64_t, kNaming.size()> beyond{};  // references above every one added so far
  std::array<std::size_t, 256> naming{};
  naming.fill(kNaming.size());
  for (std::size_t i = 0; i < kNaming.size(); ++i)
    naming[static_cast<unsigned char>(kNaming[i])] = i;

  const std::uint64_t huge = anon_huge_bytes();
  GzipReader gz(a.file);
  FrameReader<GzipReader> frames(gz);
  std::uint64_t messages = 0, cycles = 0, newest = 0, freed_pages = 0;
  std::uint32_t pages = live_pages(index);
  const std::uint64_t faults = minor_faults();
  while (frames.fill() > 0) {
    std::uint64_t excluded = 0;
    const std::uint64_t t0 = read_tsc();
    frames.parse([&](std::uint64_t off, Payload p) {
      if (p.empty()) return;
      const std::uint64_t t = read_tsc();
      study->on_payload(off, p);
      const std::uint64_t d = read_tsc() - t;
      latency[kTypeIndex[p[0]]].add(d);
      latency.back().add(d);
      ++messages;
      if (attribute) {
        const std::uint64_t b = read_tsc();
        const char type = static_cast<char>(p[0]);
        const std::uint32_t now = live_pages(index);
        const std::size_t n = naming[p[0]];
        if (n < kNaming.size() && p.size() >= 19) {
          const std::uint64_t ref = be64(p.data() + 11);
          if (ref > newest) ++beyond[n];
          const unsigned age =
              static_cast<unsigned>(std::bit_width(ref > newest ? 0 : newest - ref));
          const bool freed = now < pages;
          freed_pages += freed;
          Attribution& at = attribution[n];
          at.by_age[std::min<std::size_t>(age, kAgeClasses - 1)][freed].add(d);
          at.pooled[pool_of(age)].add(d);
          at.all.add(d);
        }
        if ((type == 'A' || type == 'F') && p.size() >= 19)
          newest = std::max(newest, be64(p.data() + 11));
        if (type == 'U' && p.size() >= 27) newest = std::max(newest, be64(p.data() + 19));
        pages = now;
        excluded += read_tsc() - b;
      }
      if (p[0] == SystemEvent::kType) [[unlikely]] {
        const std::uint64_t b = read_tsc();
        study->record_digest();
        excluded += read_tsc() - b;
      }
    });
    cycles += read_tsc() - t0 - excluded;
  }
  const std::uint64_t loop_faults = minor_faults() - faults;
  if (gz.members() == 0) throw GzipError("no gzip member in the input");
  const std::uint64_t hz_after = calibrate_tsc_hz(1'000'000'000);
  const std::uint64_t hz = (hz_before + hz_after) / 2;

  Json j;
  j.begin_object().value("probe", a.mode).value("index", a.index).value("file", a.file);
  j.value("start_utc", start).value("end_utc", utc_now());
  j.begin_object("library").value("commit", kBuildInfo.commit).value("clean", kBuildInfo.clean);
  j.end_object();
  j.begin_array("pinned");
  for (const std::uint32_t c : pinned_vcpus()) j.value({}, std::uint64_t{c});
  j.end_array();
  j.begin_object("timer").value("hz_before", hz_before).value("hz_after", hz_after).end_object();
  j.value("messages", messages)
      .value("stream_bytes", frames.stream_bytes())
      .value("cycles", cycles);
  j.begin_object("memory").value("pool_bytes", std::uint64_t{config.orders} * sizeof(Order));
  j.value("index_bytes", index.bytes())
      .value("arena_touch_bytes", std::uint64_t{config.arena_touch_bytes});
  j.value("huge_page_bytes", huge).value("loop_minor_faults", loop_faults);
  j.value("peak_index_pages", std::uint64_t{[&] {
            if constexpr (requires { index.peak_pages(); }) return index.peak_pages();
            return std::uint32_t{0};
          }()});
  j.end_object();
  j.begin_array("digests");
  for (std::size_t i = 0; i < study->digest_count; ++i) {
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx",
                  static_cast<unsigned long long>(study->digests[i].digest));
    j.begin_object()
        .value("event", std::string(1, study->digests[i].event))
        .value("digest", hex)
        .end_object();
  }
  j.end_array();
  j.begin_object("latency").begin_object("all");
  write_times(j, latency.back(), hz);
  j.end_object().begin_object("by_type");
  for (std::size_t t = 0; t < kMessageTypes.size(); ++t) {
    if (latency[t].count() == 0) continue;
    j.begin_object(std::string(1, kMessageTypes[t]));
    write_times(j, latency[t], hz);
    j.end_object();
  }
  j.end_object().end_object();
  if (attribute) {
    j.begin_object("attribution")
        .value("largest_reference_added", newest)
        .value("freed_pages", freed_pages);
    for (std::size_t n = 0; n < kNaming.size(); ++n) {
      const Attribution& at = attribution[n];
      j.begin_object(std::string(1, kNaming[n])).value("reference_above_every_added", beyond[n]);
      j.begin_object("all");
      write_times(j, at.all, hz);
      j.end_object().begin_object("pooled");
      for (std::size_t k = 0; k < kPoolNames.size(); ++k) {
        j.begin_object(kPoolNames[k]);
        write_times(j, at.pooled[k], hz);
        j.end_object();
      }
      j.end_object().begin_array("by_age");
      for (std::size_t age = 0; age < kAgeClasses; ++age) {
        for (std::size_t freed = 0; freed < 2; ++freed) {
          const CycleHistogram& h = at.by_age[age][freed];
          if (h.count() == 0) continue;
          j.begin_object().value("age_class", std::uint64_t{age}).value("page_freed", freed == 1);
          write_times(j, h, hz);
          j.end_object();
        }
      }
      j.end_array().end_object();
    }
    j.end_object();
  }
  j.end_object();
  std::ofstream out(a.out);
  out << j.str() << "\n";
  if (!out.flush()) throw std::runtime_error("cannot write " + a.out);
  return 0;
}

// tests/test_orders.cpp's check of PagedOrderIndex, for PagedTcIndex: against a hash map of
// references and a model of its pages, on references near a rising base and on scattered ones.
// Returns what differs, or nothing.
std::optional<std::string> against_models(bool scattered) {
  constexpr std::uint64_t kCap = std::uint64_t{1} << 20;
  constexpr std::uint64_t kPage = PagedTcIndex::kPageRefs;
  PagedTcIndex index(kCap, 2048);
  std::unordered_map<std::uint64_t, std::uint32_t> model;
  std::map<std::uint64_t, std::uint32_t> pages;  // page -> live entries
  std::uint32_t peak = 0;
  std::mt19937_64 rng(scattered ? 11 : 13);
  std::uint64_t base = 0;
  const auto at = [](int step, const char* what) {
    return "step " + std::to_string(step) + ": " + what;
  };
  for (int step = 0; step < 200'000; ++step) {
    if (!scattered && step % 8 == 0) base = std::min(base + 37, kCap - 4096);
    const std::uint64_t ref = scattered ? rng() % kCap : base + rng() % 4096;
    if (model.contains(ref)) {
      if (rng() % 2 == 0) {
        index.erase(ref);
        model.erase(ref);
        if (--pages[ref / kPage] == 0) pages.erase(ref / kPage);
      }
    } else if (model.size() < 3000) {
      const auto value = static_cast<std::uint32_t>(rng() % 1'000'000);
      index.insert(ref, value);
      model[ref] = value;
      ++pages[ref / kPage];
      peak = std::max(peak, static_cast<std::uint32_t>(pages.size()));
    }
    if (index.live_pages() != pages.size()) return at(step, "live pages differ from the model's");
    if (step % 1009 == 0) {
      // Every reference of every live page, so an entry left behind in a reused page shows.
      for (const auto& [page, live] : pages) {
        for (std::uint64_t r = page * kPage; r < (page + 1) * kPage; ++r) {
          const auto it = model.find(r);
          if (index.find(r) != (it == model.end() ? kNil : it->second)) {
            return at(step, "a reference maps to another slot than in the hash map");
          }
        }
      }
    }
  }
  if (index.size() != model.size()) return std::string("size differs from the hash map's");
  if (index.peak_pages() != peak) return std::string("peak pages differ from the model's");
  for (const auto& [ref, value] : model) index.erase(ref);
  if (index.live_pages() != 0 || index.size() != 0)
    return std::string("not empty after erasing all");
  // A full index refuses a new page and takes a freed one; clear() empties it.
  PagedTcIndex small(4096, 2);
  small.insert(0, 1);
  small.insert(512, 2);
  try {
    small.ensure_room(1024);
    return std::string("a third page was accepted by an index of two");
  } catch (const CapacityError&) {
  }
  small.erase(0);
  small.insert(1024, 3);
  if (small.find(1024) != 3 || small.find(0) != kNil || small.find(512) != 2) {
    return std::string("a freed page was not reused cleanly");
  }
  small.clear();
  if (small.size() != 0 || small.find(512) != kNil || small.find(1024) != kNil) {
    return std::string("clear() left an entry");
  }
  return std::nullopt;
}

int selftest() {
  for (const bool scattered : {false, true}) {
    if (const auto differs = against_models(scattered)) {
      std::fprintf(stderr, "probe selftest (%s references): %s\n",
                   scattered ? "scattered" : "rising", differs->c_str());
      return 1;
    }
  }
  std::puts("probe selftest: paged-tc matches the hash map and the page model");
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc == 2 && std::string(argv[1]) == "selftest") return selftest();
    const Args a = parse(argc, argv);
    if (a.index == "paged") return run<PagedOrderIndex>(a);
    if (a.index == "paged-tc") return run<PagedTcIndex>(a);
    return run<OrderIndex>(a);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "probe: %s\n", e.what());
    return 1;
  }
}
