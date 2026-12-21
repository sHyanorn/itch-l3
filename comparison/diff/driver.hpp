#pragma once

// The loop every driver of the all-symbol comparison shares (PROTOCOL.md version 4, section 2): it
// streams the gzip file through itchl3::GzipReader, with no decompressed copy, hands each frame to
// the implementation, and after each order message writes one record with the hash of the book of
// the message's stock locate code. A frame of a type outside SPEC.md section 4 reaches no
// implementation: it is skipped and counted in the report, as itchl3's readers do (D048). Usage:
//
//   DRIVER FILE --records PATH --report PATH [--no-depth] [--export WINDOWS --export-out PATH]
//          [--market Q|B] [--k3 PATH]
//
// --no-depth applies every message and writes no records, to time the implementation alone.
// --export writes, for each order message inside a window of WINDOWS (lines "locate first last",
// frames inclusive), a text line with the message's payload and up to kExportDepth levels a side.
// --market and --k3 are this book's driver's only: the market code of Operational Halt messages,
// and the list of E messages that wait on K3 (section 3).
// A planted build (DIFF_PLANT_EXTRA_SHARE or DIFF_PLANT_DROP) also takes --plant-locate L and, for
// a drop, --plant-every N; section 2.4 of version 4 says what each plants.
// An evaluation day of version 4 is refused, before any of it is read, unless the build is from a
// clean tree that contains the tag protocol-v4 (section 1.2), and so are the files that the guards
// of `itchl3` refuse, as they refuse them. A run on the final file, a held-out file of 2020-01-30
// or the file of 2025-11-28 appends to that file's run log, the one `itchl3` writes, under
// DIFF_BENCH_RESULTS; a run on an evaluation day also appends to v4/runs.jsonl there. Exit status:
// 0 done, 1 an error, 3 refused by a guard.

#include <sys/resource.h>

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "itchl3/build_info.hpp"
#include "itchl3/guard.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/messages.hpp"
#include "record.hpp"

#ifndef DIFF_BENCH_RESULTS
#error \
    "DIFF_BENCH_RESULTS names the repository's bench-results directory (comparison/diff/build.sh)"
#endif

namespace diff {

constexpr int kExportDepth = 10;

struct Window {
  std::uint16_t locate;
  std::uint64_t first, last;
};

struct Options {
  std::string file, records, report, windows, export_out, k3;
  char market = 'Q';
  bool depth = true;
  long long plant_locate = -1;
  std::uint64_t plant_every = 0;
};

inline Options parse_options(int argc, char** argv) {
  Options o;
  if (argc < 2) throw std::invalid_argument("no input file");
  o.file = argv[1];
  for (int i = 2; i < argc; ++i) {
    const std::string key = argv[i];
    if (key == "--no-depth") {
      o.depth = false;
      continue;
    }
    if (i + 1 >= argc) throw std::invalid_argument(key + " has no value");
    const std::string value = argv[++i];
    if (key == "--records") {
      o.records = value;
    } else if (key == "--report") {
      o.report = value;
    } else if (key == "--export") {
      o.windows = value;
    } else if (key == "--export-out") {
      o.export_out = value;
    } else if (key == "--market") {
      if (value != "Q" && value != "B") throw std::invalid_argument("--market Q or B");
      o.market = value[0];
    } else if (key == "--k3") {
      o.k3 = value;
    } else if (key == "--plant-locate") {
      o.plant_locate = std::stoll(value);
    } else if (key == "--plant-every") {
      o.plant_every = std::stoull(value);
    } else {
      throw std::invalid_argument("unknown option " + key);
    }
  }
  if (o.report.empty()) throw std::invalid_argument("--report is required");
  if (o.depth && o.records.empty()) throw std::invalid_argument("--records is required");
  if (o.windows.empty() != o.export_out.empty())
    throw std::invalid_argument("--export and --export-out go together");
#if defined(DIFF_PLANT_EXTRA_SHARE) || defined(DIFF_PLANT_DROP)
  if (o.plant_locate < 0) throw std::invalid_argument("a planted build needs --plant-locate");
#else
  if (o.plant_locate >= 0 || o.plant_every > 0)
    throw std::invalid_argument("--plant-* needs a planted build");
#endif
#ifdef DIFF_PLANT_DROP
  if (o.plant_every == 0) throw std::invalid_argument("a drop build needs --plant-every");
#endif
  return o;
}

inline std::vector<Window> read_windows(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot read " + path);
  std::vector<Window> w;
  unsigned locate = 0;
  std::uint64_t first = 0, last = 0;
  while (f >> locate >> first >> last)
    w.push_back({static_cast<std::uint16_t>(locate), first, last});
  return w;
}

inline std::uint64_t monotonic_ns() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<std::uint64_t>(t.tv_sec) * 1000000000u + static_cast<std::uint64_t>(t.tv_nsec);
}

inline std::uint64_t peak_resident_bytes() {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return static_cast<std::uint64_t>(u.ru_maxrss) * 1024;  // Linux reports KiB
}

// Frames of the decompressed stream, read in blocks; a frame cut by a block is carried over.
class FrameSource {
 public:
  explicit FrameSource(const std::string& path) : gz_(path), buf_(kBlock + 2 + 65535) {}

  // The next frame, with its two length bytes; nullptr at the end of the stream. A stream that
  // ends inside a frame throws.
  const unsigned char* next(std::size_t& len) {
    if (!ensure(2)) return nullptr;
    len = static_cast<std::size_t>(buf_[at_]) << 8 | buf_[at_ + 1];
    if (!ensure(2 + len)) throw std::runtime_error("the stream ends inside a frame");
    const unsigned char* f = buf_.data() + at_;
    at_ += 2 + len;
    return f;
  }

 private:
  static constexpr std::size_t kBlock = std::size_t{1} << 20;
  bool ensure(std::size_t n) {
    if (end_ - at_ >= n) return true;
    std::copy(buf_.begin() + static_cast<std::ptrdiff_t>(at_),
              buf_.begin() + static_cast<std::ptrdiff_t>(end_), buf_.begin());
    end_ -= at_;
    at_ = 0;
    while (end_ < n) {
      const std::size_t got = gz_.read(buf_.data() + end_, buf_.size() - end_);
      if (got == 0) break;
      end_ += got;
    }
    if (end_ == 0) return false;
    if (end_ < n) {
      if (n == 2 && end_ == 1) throw std::runtime_error("the stream ends inside a length");
      return false;
    }
    return true;
  }
  itchl3::GzipReader gz_;
  std::vector<unsigned char> buf_;
  std::size_t at_ = 0, end_ = 0;
};

inline void put_levels(std::ostream& out, char side, const Level* l, int n) {
  out << ' ' << side << ' ' << n;
  for (int i = 0; i < n; ++i) out << ' ' << l[i].price << ':' << l[i].shares << ':' << l[i].orders;
}

// Impl provides: static const char* name; a constructor from Options; void apply(std::uint64_t
// frame, const unsigned char* bytes, std::size_t len), the frame's length bytes first; int
// levels(std::uint16_t locate, char side, Level* out, int max), best first; std::string note() for
// the export line (empty if none); void finish(); and void counters(std::ostream&) with its own
// counts as JSON members, each preceded by ", ".
template <class Impl>
int run(int argc, char** argv) {
  std::optional<itchl3::RunLog> log, log_v4;
  try {
    const Options o = parse_options(argc, argv);
    const bool evaluation_day = itchl3::enforce_v4_guard(o.file, itchl3::kBuildInfo);
    const bool final_file = itchl3::enforce_guard(o.file, itchl3::kFinalFile, itchl3::kBuildInfo);
    const bool held_out_v3 = itchl3::is_held_out(o.file, itchl3::kHeldOutV3Files);
#if defined(DIFF_PLANT_EXTRA_SHARE) || defined(DIFF_PLANT_DROP)
    // A planted build exists for the tests only and never reads an evaluation day.
    if (evaluation_day)
      throw itchl3::GuardRefusal(o.file + " is an evaluation day; this build is planted");
#endif
    if (final_file || held_out_v3 || itchl3::is_held_out(o.file, itchl3::kHeldOutFiles)) {
      const std::string dir = DIFF_BENCH_RESULTS;
      log.emplace(dir + (final_file    ? "/final/runs.jsonl"
                         : held_out_v3 ? "/held-out-v3/runs.jsonl"
                                       : "/held-out/runs.jsonl"),
                  itchl3::kBuildInfo, std::vector<std::string>(argv, argv + argc));
    }
    if (evaluation_day) {
      log_v4.emplace(std::string(DIFF_BENCH_RESULTS) + "/v4/runs.jsonl", itchl3::kBuildInfo,
                     std::vector<std::string>(argv, argv + argc));
    }
    std::vector<Window> windows;
    std::unique_ptr<std::ofstream> exp;
    if (!o.windows.empty()) {
      windows = read_windows(o.windows);
      exp = std::make_unique<std::ofstream>(o.export_out);
      if (!*exp) throw std::runtime_error("cannot write " + o.export_out);
    }
    std::unique_ptr<RecordWriter> records;
    if (o.depth) records = std::make_unique<RecordWriter>(o.records);

    Impl impl(o);
    FrameSource src(o.file);
    const std::uint64_t t0 = monotonic_ns();
    std::uint64_t frame = 0, end_frames = 0, order_messages = 0, planted = 0, unknown_types = 0;
    std::uint64_t plant_seen = 0;
    std::vector<unsigned char> copy(2 + 65535);
    Depth d;
    Level ex_bid[kExportDepth], ex_ask[kExportDepth];
    std::size_t len = 0;
    for (const unsigned char* f = src.next(len); f != nullptr; f = src.next(len), ++frame) {
      if (len == 0) {
        ++end_frames;
        break;  // the end frame (BinaryFILE 1.00)
      }
      const unsigned char type = f[2];
      if (itchl3::kMessageLength[type] == 0) {  // outside SPEC.md section 4: skipped (D048)
        ++unknown_types;
        continue;
      }
      const bool order = is_order_message(type);
      const std::uint16_t locate =
          len >= 3 ? static_cast<std::uint16_t>(f[3] << 8 | f[4]) : std::uint16_t{0};
      bool apply = true;
#ifdef DIFF_PLANT_EXTRA_SHARE
      // The first E of the planted locate takes one more share than it carries.
      if (order && type == 'E' && len >= 23 && locate == o.plant_locate && planted == 0) {
        std::copy(f, f + 2 + len, copy.begin());
        std::uint32_t shares = 0;
        for (int i = 0; i < 4; ++i) shares = shares << 8 | copy[2 + 19 + i];
        ++shares;
        for (int i = 0; i < 4; ++i)
          copy[2 + 19 + i] = static_cast<unsigned char>(shares >> (24 - 8 * i));
        f = copy.data();
        ++planted;
      }
#endif
#ifdef DIFF_PLANT_DROP
      // Every N-th order message of the planted locate never reaches the implementation.
      if (order && locate == o.plant_locate && ++plant_seen % o.plant_every == 0) {
        apply = false;
        ++planted;
      }
#endif
      if (apply) impl.apply(frame, f, len);
      if (!order) continue;
      ++order_messages;
      if (records) {
        d.bids = impl.levels(locate, 'B', d.bid, kDepth);
        d.asks = impl.levels(locate, 'S', d.ask, kDepth);
        records->put(Record{frame, depth_hash(d), locate, type});
      }
      if (exp) {
        for (const Window& w : windows) {
          if (w.locate != locate || frame < w.first || frame > w.last) continue;
          std::ostream& out = *exp;
          out << frame << ' ' << locate << ' ' << static_cast<char>(type) << ' ';
          static const char* hex = "0123456789abcdef";
          for (std::size_t i = 0; i < len; ++i) out << hex[f[2 + i] >> 4] << hex[f[2 + i] & 15];
          put_levels(out, 'B', ex_bid, impl.levels(locate, 'B', ex_bid, kExportDepth));
          put_levels(out, 'S', ex_ask, impl.levels(locate, 'S', ex_ask, kExportDepth));
          const std::string note = impl.note();
          if (!note.empty()) out << " note " << note;
          out << (apply ? "" : " dropped") << '\n';
          break;
        }
      }
    }
    if (records) records->close();
    impl.finish();
    const std::uint64_t ns = monotonic_ns() - t0;
    std::ostringstream j;
    j << "{\"driver\": \"" << Impl::name << "\", \"frames\": " << frame
      << ", \"end_frames\": " << end_frames << ", \"order_messages\": " << order_messages
      << ", \"records\": " << (records ? records->count() : 0)
      << ", \"depth\": " << (o.depth ? "true" : "false") << ", \"planted\": " << planted
      << ", \"ns\": " << ns << ", \"peak_resident_bytes\": " << peak_resident_bytes();
    if (unknown_types > 0) j << ", \"unknown_type_frames\": " << unknown_types;
    impl.counters(j);
    j << "}\n";
    std::ofstream rep(o.report);
    rep << j.str();
    rep.close();  // closed before the run log hashes it, as the export is
    if (!rep) throw std::runtime_error("cannot write " + o.report);
    if (exp) {
      exp->close();
      if (!*exp) throw std::runtime_error("cannot write " + o.export_out);
    }
    (void)plant_seen;
    (void)copy;
    std::vector<std::string> outputs{o.report};
    if (!o.export_out.empty()) outputs.push_back(o.export_out);
    if (!o.k3.empty()) outputs.push_back(o.k3);
    if (log) log->finish(0, outputs);
    if (log_v4) log_v4->finish(0, outputs);
    return 0;
  } catch (const itchl3::GuardRefusal& e) {
    std::fprintf(stderr, "%s: %s\n", Impl::name, e.what());
    return 3;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s: %s\n", Impl::name, e.what());
    if (log) log->finish(1, {});
    if (log_v4) log_v4->finish(1, {});
    return 1;
  }
}

}  // namespace diff
