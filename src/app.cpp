#include "itchl3/app.hpp"

#include <algorithm>
#include <bit>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

#include "itchl3/bench.hpp"
#include "itchl3/check.hpp"
#include "itchl3/dump.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/json.hpp"

namespace itchl3 {

namespace {

constexpr const char* kUsage =
    "usage: itchl3 check FILE [--out PATH] [--market Q|B] [--levels map|sorted|array]\n"
    "                     [--index open|paged] [--index-pages N]\n"
    "       itchl3 dump FILE --symbols S1,S2,... --out DIR [--depth N] [--market Q|B]\n"
    "                     [--levels map|sorted|array] [--index open|paged] [--index-pages N]\n"
    "                     (--index-pages, the pages the paged index may hold, needs --index "
    "paged)\n"
    "       itchl3 inflate FILE --out PATH [--drop O]\n"
    "                     (--drop O leaves the frames of type O out of the copy and prints their\n"
    "                     count)\n"
    "       itchl3 bench FILE --mode inflate|decode|handler|latency|handler-memory|book\n"
    "                      --out PATH [--peak N] [--levels map|sorted|array] [--arena-touch MIB]\n"
    "                      [--index open|paged] [--peak-pages N] [--market Q|B]\n"
    "                      (--peak, the correctness run's peak of live orders, is required in\n"
    "                      the modes with a book, and --peak-pages, the peak of index pages that\n"
    "                      check reports, with --index paged; --levels, --index and "
    "--arena-touch,\n"
    "                      the mebibytes of the level arena touched before the first message,\n"
    "                      apply only to them)\n";

struct Args {
  std::string command;
  std::string file;
  std::optional<std::string> out;
  std::optional<char> market;  // the file's market code in Operational Halt messages
  LevelKind levels = LevelKind::kSorted;
  bool levels_given = false;
  IndexKind index = IndexKind::kOpen;
  bool index_given = false;
  std::optional<std::uint32_t> peak_pages;
  std::optional<std::uint32_t> index_pages;  // check and dump: the paged index's capacity
  bool drop_o = false;                       // inflate: leave out the frames of type O
  std::vector<std::string> symbols;
  std::size_t depth = 5;
  std::optional<BenchMode> mode;
  std::optional<std::uint32_t> peak;
  std::optional<std::size_t> arena_touch_mib;
  bool off_record = false;  // a guarded day read by a build that may not read it of record (D045)
};

// The report of a run off the record, which says so first.
std::string marked(const Args& a, const std::string& report) {
  return a.off_record ? "{\"of_record\":false," + report.substr(1) : report;
}

// Whether path may be read off the record: a regular file that is a guarded day, and every
// guarded day it matches has been read of record (D045). A pipe never is (D041).
bool off_record_allowed(const std::string& path, const AppContext& ctx) {
  if (!std::filesystem::is_regular_file(path)) return false;
  std::vector<std::string> days;
  if (matches_fingerprint(path, ctx.final_file) ||
      is_decompressed_copy(path, "12302019.NASDAQ_ITCH50.gz")) {
    days.emplace_back("12302019.NASDAQ_ITCH50.gz");
  }
  for (const auto* files : {&ctx.held_out_v3, &ctx.held_out}) {
    for (const HeldOutFile& f : *files) {
      if (is_held_out(path, {f})) days.push_back(f.name);
    }
  }
  return !days.empty() && std::all_of(days.begin(), days.end(), [&](const std::string& d) {
    return std::find(ctx.read_of_record.begin(), ctx.read_of_record.end(), d) !=
           ctx.read_of_record.end();
  });
}

// Peaks up to 2^30, so that the pool and the index, twice its size, fit 32 bits.
constexpr std::uint32_t kMaxPeak = std::uint32_t{1} << 30;
// At most the whole level arena.
constexpr std::size_t kMaxArenaTouchMib = StudyConfig{}.arena_bytes >> 20;

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  for (std::size_t comma = 0; (comma = s.find(',', start)) != std::string::npos;
       start = comma + 1) {
    parts.push_back(s.substr(start, comma - start));
  }
  parts.push_back(s.substr(start));
  return parts;
}

// A count of index pages, from 1 to the paged index's limit.
std::optional<std::uint32_t> parse_pages(const std::string& v) {
  if (v.empty() || v.size() > 10 || v.find_first_not_of("0123456789") != std::string::npos) {
    return std::nullopt;
  }
  const std::uint64_t pages = std::stoull(v);
  if (pages < 1 || pages > PagedOrderIndex::kMaxPages) return std::nullopt;
  return static_cast<std::uint32_t>(pages);
}

std::optional<Args> parse(const std::vector<std::string>& args) {
  if (args.size() < 2) return std::nullopt;
  Args a;
  a.command = args[0];
  a.file = args[1];
  for (std::size_t i = 2; i < args.size(); ++i) {
    const bool has_value = i + 1 < args.size();
    if (args[i] == "--out" && has_value) {
      a.out = args[++i];
    } else if (args[i] == "--market" && has_value && (args[i + 1] == "Q" || args[i + 1] == "B")) {
      a.market = args[++i][0];
    } else if (args[i] == "--levels" && has_value) {
      const std::string& v = args[++i];
      if (v == "map") {
        a.levels = LevelKind::kMap;
      } else if (v == "sorted") {
        a.levels = LevelKind::kSorted;
      } else if (v == "array") {
        a.levels = LevelKind::kArray;
      } else {
        return std::nullopt;
      }
      a.levels_given = true;
    } else if (args[i] == "--index" && has_value) {
      const std::string& v = args[++i];
      if (v == "open") {
        a.index = IndexKind::kOpen;
      } else if (v == "paged") {
        a.index = IndexKind::kPaged;
      } else {
        return std::nullopt;
      }
      a.index_given = true;
    } else if (args[i] == "--peak-pages" && has_value) {
      a.peak_pages = parse_pages(args[++i]);
      if (!a.peak_pages) return std::nullopt;
    } else if (args[i] == "--index-pages" && has_value) {
      a.index_pages = parse_pages(args[++i]);
      if (!a.index_pages) return std::nullopt;
    } else if (args[i] == "--drop" && has_value && args[i + 1] == "O") {
      ++i;
      a.drop_o = true;
    } else if (args[i] == "--mode" && has_value) {
      const std::string& v = args[++i];
      for (const BenchMode m : {BenchMode::kInflate, BenchMode::kDecode, BenchMode::kHandler,
                                BenchMode::kLatency, BenchMode::kHandlerMemory, BenchMode::kBook}) {
        if (v == to_string(m)) a.mode = m;
      }
      if (!a.mode) return std::nullopt;
    } else if (args[i] == "--peak" && has_value) {
      const std::string& v = args[++i];
      if (v.empty() || v.size() > 10 || v.find_first_not_of("0123456789") != std::string::npos) {
        return std::nullopt;
      }
      const std::uint64_t peak = std::stoull(v);
      if (peak < 1 || peak > kMaxPeak) return std::nullopt;
      a.peak = static_cast<std::uint32_t>(peak);
    } else if (args[i] == "--arena-touch" && has_value) {
      const std::string& v = args[++i];
      if (v.empty() || v.size() > 4 || v.find_first_not_of("0123456789") != std::string::npos) {
        return std::nullopt;
      }
      a.arena_touch_mib = std::stoul(v);
      if (*a.arena_touch_mib > kMaxArenaTouchMib) return std::nullopt;
    } else if (args[i] == "--symbols" && has_value) {
      a.symbols = split(args[++i]);
    } else if (args[i] == "--depth" && has_value) {
      const std::string& v = args[++i];
      if (v.empty() || v.size() > 2 || v.find_first_not_of("0123456789") != std::string::npos) {
        return std::nullopt;
      }
      a.depth = std::stoul(v);
      if (a.depth < 1 || a.depth > kMaxDepth) return std::nullopt;
    } else {
      return std::nullopt;
    }
  }
  if ((a.command == "inflate" || a.command == "dump" || a.command == "bench") && !a.out) {
    return std::nullopt;
  }
  if (a.command == "dump" && a.symbols.empty()) return std::nullopt;
  if (a.command != "dump" && (!a.symbols.empty() || a.depth != 5)) return std::nullopt;
  if (a.command == "bench") {
    if (!a.mode) return std::nullopt;
    if (has_book(*a.mode) != a.peak.has_value()) return std::nullopt;
    if (!has_book(*a.mode) && (a.levels_given || a.index_given || a.arena_touch_mib)) {
      return std::nullopt;
    }
    if ((a.index == IndexKind::kPaged) != a.peak_pages.has_value()) return std::nullopt;
  } else if (a.mode || a.peak || a.arena_touch_mib || a.peak_pages) {
    return std::nullopt;
  }
  if (a.command == "inflate" && a.index_given) return std::nullopt;
  if (a.command != "inflate" && a.drop_o) return std::nullopt;
  if (a.index_pages &&
      !((a.command == "check" || a.command == "dump") && a.index == IndexKind::kPaged)) {
    return std::nullopt;
  }
  if (a.command != "check" && a.command != "inflate" && a.command != "dump" &&
      a.command != "bench") {
    return std::nullopt;
  }
  return a;
}

// Whether the command applies Operational Halt messages, which need the file's market code; the
// book alone (book mode) leaves them to a listener and has none.
bool needs_market(const Args& a) {
  return a.command == "check" || a.command == "dump" ||
         (a.mode && has_book(*a.mode) && *a.mode != BenchMode::kBook);
}

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, FileCloser>;

File open_out(const std::string& path) {
  File f(std::fopen(path.c_str(), "wb"));
  if (!f) throw std::runtime_error("cannot open " + path + ": " + std::strerror(errno));
  return f;
}

void write_all(std::FILE* f, const void* data, std::size_t size, const std::string& what) {
  if (std::fwrite(data, 1, size, f) != size) throw std::runtime_error("cannot write " + what);
}

// Whether name has the form SMMDDYY-v50.txt.gz, under which Nasdaq publishes the files of its
// own market: S, six digits, then -v50.txt.gz.
bool has_nasdaq_date_name(const std::string& name) {
  constexpr std::string_view tail = "-v50.txt.gz";
  if (name.size() != 7 + tail.size() || name[0] != 'S' || !name.ends_with(tail)) return false;
  return name.find_first_not_of("0123456789", 1) == 7;
}

// The market code of Operational Halt messages that concern this file: Q for Nasdaq, B for BX.
std::optional<char> market_of(const Args& a) {
  if (a.market) return a.market;
  const std::string name = std::filesystem::path(a.file).filename().string();
  if (name.find("BX_ITCH") != std::string::npos) return 'B';
  if (name.find("NASDAQ_ITCH") != std::string::npos) return 'Q';
  if (has_nasdaq_date_name(name)) return 'Q';
  return std::nullopt;
}

// The status of a run that read the whole file: 4, with a sentence on standard error, if the book
// refused messages, as on no complete day so far (D055), or else 0.
int refusal_status(const CheckResult& r, const std::string& file) {
  if (r.refused() == 0) return 0;
  std::fprintf(stderr,
               "itchl3: the book refused %llu of the %llu messages: %s lacks messages or repeats "
               "some, and the book after them may be wrong\n",
               static_cast<unsigned long long>(r.refused()),
               static_cast<unsigned long long>(r.completeness.messages), file.c_str());
  return 4;
}

int check(const Args& a, const AppContext& ctx) {
  CheckOptions options{ctx.study, a.levels, a.index};
  options.study.market = *market_of(a);  // run_app checked that there is one
  options.study.prefault = false;        // memory as the file needs it (D047)
  if (a.index_pages) options.study.index_pages = *a.index_pages;
  const CheckResult r = run_check(a.file, options);
  const std::string report = marked(a, check_report(r, a.file)) + "\n";
  if (a.out) {
    File f = open_out(*a.out);
    write_all(f.get(), report.data(), report.size(), *a.out);
    if (std::fclose(f.release()) != 0) throw std::runtime_error("cannot write " + *a.out);
  } else {
    write_all(stdout, report.data(), report.size(), "standard output");
  }
  if (!r.completed()) {
    std::fprintf(stderr, "itchl3: %s\n", r.stop_reason.c_str());
    return r.stop_status;
  }
  const int refused = refusal_status(r, a.file);
  if (r.overall() != Status::kMet) {
    std::fprintf(stderr, "itchl3: completeness %s\n", to_string(r.overall()));
    return 4;
  }
  return refused;
}

int dump(const Args& a, const AppContext& ctx, std::vector<std::string>& outputs) {
  DumpOptions options{CheckOptions{ctx.study, a.levels, a.index}, a.symbols, a.depth, *a.out};
  options.check.study.market = *market_of(a);
  if (a.index_pages) options.check.study.index_pages = *a.index_pages;
  for (const std::string& s : a.symbols) {
    outputs.push_back((std::filesystem::path(*a.out) / (s + ".csv")).string());
  }
  // The report goes to a file as well, so the run log can hash it.
  const std::string report_path = (std::filesystem::path(*a.out) / "dump.json").string();
  outputs.push_back(report_path);
  const DumpResult r = run_dump(a.file, options);
  const std::string report = marked(a, dump_report(r, a.file)) + "\n";
  File f = open_out(report_path);
  write_all(f.get(), report.data(), report.size(), report_path);
  if (std::fclose(f.release()) != 0) throw std::runtime_error("cannot write " + report_path);
  write_all(stdout, report.data(), report.size(), "standard output");
  if (!r.check.completed()) std::fprintf(stderr, "itchl3: %s\n", r.check.stop_reason.c_str());
  for (const DumpedSymbol& s : r.symbols) {
    if (s.locate == 0) std::fprintf(stderr, "itchl3: %s was never announced\n", s.symbol.c_str());
  }
  if (!r.check.completed()) return r.check.stop_status;
  const Completeness& c = r.check.completeness;
  if (c.last_type != 'S' || c.last_event != 'C') {
    std::fprintf(stderr,
                 "itchl3: %s does not end with System Event C, a day's last message: it holds only "
                 "part of a day, and so do the rows\n",
                 a.file.c_str());
  }
  const int refused = refusal_status(r.check, a.file);
  return r.completed() ? refused : 1;
}

// The decompressed stream without its frames of type O. Prints the count of frames read and of
// those left out, and the bytes read and written.
void inflate_without_o(GzipReader& gz, std::FILE* f, const std::string& out) {
  FrameReader<GzipReader> frames(gz);
  std::uint64_t read = 0, dropped = 0, written = 0;
  while (frames.next_block([&](std::uint64_t, Payload payload) {
    ++read;
    if (!payload.empty() && payload[0] == 'O') {
      ++dropped;
      return;
    }
    const std::uint8_t length[2] = {static_cast<std::uint8_t>(payload.size() >> 8),
                                    static_cast<std::uint8_t>(payload.size())};
    write_all(f, length, 2, out);
    write_all(f, payload.data(), payload.size(), out);
    written += 2 + payload.size();
  })) {
  }
  Json j;
  j.begin_object().value("frames", read).value("dropped_o", dropped);
  j.value("stream_bytes", frames.stream_bytes()).value("written_bytes", written).end_object();
  const std::string report = j.str() + "\n";
  write_all(stdout, report.data(), report.size(), "standard output");
}

int inflate(const Args& a) {
  GzipReader gz(a.file);
  try {
    gz.expect_gzip();  // its job is to decompress (D040)
  } catch (const GzipError& e) {
    std::fprintf(stderr, "itchl3: %s\n", e.what());
    return 1;
  }
  File f = open_out(*a.out);
  std::vector<std::uint8_t> buf(std::size_t{1} << 20);
  try {
    if (a.drop_o) {
      inflate_without_o(gz, f.get(), *a.out);
    } else {
      for (std::size_t n = 0; (n = gz.read(buf.data(), buf.size())) > 0;) {
        write_all(f.get(), buf.data(), n, *a.out);
      }
    }
  } catch (...) {
    const Stop s = current_stop();
    std::fprintf(stderr, "itchl3: %s\n", s.reason.c_str());
    return s.status;
  }
  if (std::fclose(f.release()) != 0) throw std::runtime_error("cannot write " + *a.out);
  return 0;
}

int bench(const Args& a, const AppContext& ctx) {
  BenchOptions options{*a.mode, a.levels, ctx.study, ctx.bench, a.index};
  if (has_book(*a.mode)) {
    // Pool and index sized from the correctness run's peak (D007), the index at most half full.
    if (const std::optional<char> market = market_of(a)) options.study.market = *market;
    options.study.orders = std::bit_ceil(*a.peak);
    options.study.index_slots = std::max<std::uint32_t>(8, 2 * options.study.orders);
    if (a.peak_pages) options.study.index_pages = *a.peak_pages;  // the paged index's own peak
    options.study.check_invariants_at_events = false;
    options.study.arena_touch_bytes = a.arena_touch_mib.value_or(0) << 20;
  }
  BenchResult r;
  try {
    r = run_bench(a.file, options);
  } catch (...) {
    const Stop s = current_stop();
    std::fprintf(stderr, "itchl3: %s\n", s.reason.c_str());
    return s.status;
  }
  const std::string report = marked(a, bench_report(r, a.file)) + "\n";
  File f = open_out(*a.out);
  write_all(f.get(), report.data(), report.size(), *a.out);
  if (std::fclose(f.release()) != 0) throw std::runtime_error("cannot write " + *a.out);
  return 0;
}

}  // namespace

AppContext default_context() {
  return {kBuildInfo,
          kFinalFile,
          ITCHL3_RUN_LOG,
          StudyConfig{},
          BenchSettings{},
          kHeldOutFiles,
          ITCHL3_HELD_OUT_RUN_LOG,
          kHeldOutV3Files,
          ITCHL3_HELD_OUT_V3_RUN_LOG};
}

int run_app(const std::vector<std::string>& args, const AppContext& ctx) {
  auto a = parse(args);
  if (!a) {
    std::fputs(kUsage, stderr);
    return 2;
  }
  if (needs_market(*a) && !market_of(*a)) {
    std::fputs("itchl3: cannot tell the market from the file name; give --market Q or B\n", stderr);
    return 2;
  }
  try {
    bool final_file = false;
    try {
      final_file = enforce_guard(a->file, ctx.final_file, ctx.build, ctx.held_out, ctx.held_out_v3);
    } catch (const GuardRefusal&) {
      if (!off_record_allowed(a->file, ctx)) throw;
      a->off_record = true;
    }
    // A held-out file is logged only from a clean build that contains its tag, protocol-v2 or
    // protocol-v3.
    const bool held_out_v3 = !a->off_record && is_held_out(a->file, ctx.held_out_v3);
    const bool held_out = held_out_v3 || (!a->off_record && is_held_out(a->file, ctx.held_out));
    if ((final_file || held_out) && !a->out) {
      // The run log records the SHA-256 of every output, so the report must go to a file.
      std::fputs("itchl3: on the final file or a held-out file, check needs --out PATH\n", stderr);
      return 2;
    }
    if ((final_file || held_out || a->off_record) && a->mode == BenchMode::kHandlerMemory) {
      std::fputs("itchl3: handler-memory runs only on the development files (PROTOCOL.md 6.3)\n",
                 stderr);
      return 2;
    }
    std::optional<RunLog> log;
    if (final_file || held_out) {
      std::vector<std::string> command{"itchl3"};
      command.insert(command.end(), args.begin(), args.end());
      log.emplace(final_file    ? ctx.run_log
                  : held_out_v3 ? ctx.held_out_v3_run_log
                                : ctx.held_out_run_log,
                  ctx.build, command);
    }
    int status = 3;
    std::vector<std::string> outputs;
    if (a->command != "dump" && a->out) outputs.push_back(*a->out);
    try {
      if (a->command == "check") {
        status = check(*a, ctx);
      } else if (a->command == "dump") {
        status = dump(*a, ctx, outputs);
      } else if (a->command == "bench") {
        status = bench(*a, ctx);
      } else {
        status = inflate(*a);
      }
    } catch (...) {
      if (log) log->finish(status, outputs);
      throw;
    }
    if (log) log->finish(status, outputs);
    return status;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "itchl3: %s\n", e.what());
    return 3;
  }
}

}  // namespace itchl3
