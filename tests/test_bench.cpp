// `itchl3 bench` on a synthetic session of about 2.5 MB, so that frames cross block boundaries:
// each mode reads every message and reports what `itchl3 check` reports for it (PROTOCOL.md 6.7).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

#include "itchl3/app.hpp"
#include "itchl3/bench.hpp"
#include "itchl3/gzip_reader.hpp"
#include "synth.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

// The paged index gets 1,024 pages (2 MiB) in place of the default's 1 GiB.
const StudyConfig kSmall = [] {
  StudyConfig c{1 << 16, 1 << 17, 16 << 20, 256, 'Q', false};
  c.index_pages = 1024;
  return c;
}();

Bytes text(const std::string& s) { return Bytes(s.begin(), s.end()); }

// Adds on three symbols, with deletes, replaces and executions of earlier orders.
Bytes session() {
  Stream b;
  std::uint64_t x = 88172645463325252u;
  const auto locate = [](std::uint64_t ref) { return static_cast<std::uint16_t>(1 + ref % 3); };
  for (std::uint64_t i = 1; i <= 40'000; ++i) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    const char side = (x >> 20) & 1 ? 'B' : 'S';
    const auto price = static_cast<std::uint32_t>(side == 'B' ? 990'000 - 100 * (x % 300)
                                                              : 1'010'000 + 100 * (x % 300));
    b.add(locate(i), i, side, static_cast<std::uint32_t>(100 + x % 900), price, i);
    if (i % 4 == 0) b.del(locate(i - 1), i - 1, i);
    if (i % 4 == 2) b.replace(locate(i - 1), i - 1, 50'000'000 + i, 300, price, i);
    if (i % 4 == 3) b.executed(locate(i - 2), 50'000'000 + i - 1, 10, i);  // the replaced order
    if (i % 16 == 5) b.trade(locate(i), i);
  }
  return gzip(Stream::session(b, 3).bytes, 2);
}

class Bench : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    file_ = new TempFile(session(), "itchl3-bench");
    cpuinfo_ = new TempFile(text("processor : 0\nflags : fpu tsc constant_tsc nonstop_tsc\n"));
    check_ = new CheckResult(run_check(file_->path(), CheckOptions{kSmall, LevelKind::kSorted}));
  }
  static void TearDownTestSuite() {
    delete check_;
    delete cpuinfo_;
    delete file_;
  }
  static BenchSettings settings() {
    BenchSettings s;
    s.calibration_ns = 1'000'000;
    s.empty_regions = 1000;
    s.cpuinfo = cpuinfo_->path();
    return s;
  }
  static BenchResult bench(BenchMode mode, LevelKind levels = LevelKind::kSorted,
                           IndexKind index = IndexKind::kOpen) {
    return run_bench(file_->path(), BenchOptions{mode, levels, kSmall, settings(), index});
  }

  static TempFile* file_;
  static TempFile* cpuinfo_;
  static CheckResult* check_;
};
TempFile* Bench::file_ = nullptr;
TempFile* Bench::cpuinfo_ = nullptr;
CheckResult* Bench::check_ = nullptr;

TEST_F(Bench, TheSessionCrossesBlocksAndMeetsTheChecks) {
  ASSERT_TRUE(check_->completed());
  EXPECT_EQ(check_->overall(), Status::kMet);
  EXPECT_GT(check_->stream_bytes, 2u << 20);
  const auto& a1 = check_->book.a1;
  for (const auto& kinds : a1) {
    for (const std::uint64_t n : kinds) EXPECT_EQ(n, 0u);
  }
  EXPECT_EQ(check_->book.digests.size(), 6u);
}

TEST_F(Bench, InflateReadsEveryByte) {
  const BenchResult r = bench(BenchMode::kInflate);
  EXPECT_EQ(r.stream_bytes, check_->stream_bytes);
  EXPECT_EQ(r.input_bytes, check_->input_bytes);
  EXPECT_GT(r.cycles, 0u);
  EXPECT_GT(r.hz_before, 0u);
  EXPECT_GT(r.hz_after, 0u);
  EXPECT_EQ(r.empty.count(), 1000u);
}

// inflate times decompression, so a file that is not gzip is refused; decode reads it as plain.
TEST_F(Bench, InflateRefusesAFileThatIsNotGzip) {
  const Bytes plain = Stream::session(Stream{}).bytes;
  TempFile f(plain);
  const auto options = [](BenchMode mode) {
    return BenchOptions{mode, LevelKind::kSorted, kSmall, settings()};
  };
  try {
    run_bench(f.path(), options(BenchMode::kInflate));
    ADD_FAILURE() << "bench --mode inflate read a plain file";
  } catch (const GzipError& e) {
    EXPECT_NE(std::string(e.what()).find("is not gzip"), std::string::npos) << e.what();
  }
  EXPECT_EQ(run_bench(f.path(), options(BenchMode::kDecode)).stream_bytes, plain.size());
}

TEST_F(Bench, DecodeCountsEveryTypeAsCheckDoes) {
  const BenchResult r = bench(BenchMode::kDecode);
  EXPECT_EQ(r.messages, check_->completeness.messages);
  EXPECT_EQ(r.by_type, check_->completeness.by_type);
  EXPECT_EQ(r.stream_bytes, check_->stream_bytes);
  EXPECT_GT(r.cycles, 0u);
}

// A frame of a type outside SPEC.md section 4 is skipped and counted in every mode that reads
// frames, and is no message (D048).
TEST_F(Bench, SkipsAndCountsAFrameOfAnUnknownType) {
  Stream body;
  body.add(1, 1, 'B', 100, 1'000'000).frame(message('Z', 48, 1, 0)).del(1, 1);
  TempFile f(gzip(Stream::session(body).bytes));
  for (const BenchMode mode : {BenchMode::kDecode, BenchMode::kHandler, BenchMode::kLatency,
                               BenchMode::kHandlerMemory, BenchMode::kBook}) {
    SCOPED_TRACE(to_string(mode));
    const BenchResult r =
        run_bench(f.path(), BenchOptions{mode, LevelKind::kSorted, kSmall, settings()});
    EXPECT_EQ(r.messages, 9u);
    EXPECT_EQ(r.unknown_types.frames, 1u);
    EXPECT_NE(bench_report(r, "x.gz").find("\"unknown_type_frames\":1,"), std::string::npos);
  }
}

TEST_F(Bench, TheModesWithABookGiveCheckDigestsOnEveryStructureAndIndex) {
  for (const auto& [levels, index] : {std::pair{LevelKind::kMap, IndexKind::kOpen},
                                      std::pair{LevelKind::kSorted, IndexKind::kOpen},
                                      std::pair{LevelKind::kArray, IndexKind::kOpen},
                                      std::pair{LevelKind::kMap, IndexKind::kPaged},
                                      std::pair{LevelKind::kSorted, IndexKind::kPaged},
                                      std::pair{LevelKind::kArray, IndexKind::kPaged}}) {
    for (const BenchMode mode :
         {BenchMode::kHandler, BenchMode::kLatency, BenchMode::kHandlerMemory, BenchMode::kBook}) {
      SCOPED_TRACE(std::string(to_string(mode)) + " " + to_string(levels) + " " + to_string(index));
      const BenchResult r = bench(mode, levels, index);
      EXPECT_EQ(r.index, index);
      EXPECT_EQ(r.messages, check_->completeness.messages);
      EXPECT_EQ(r.stream_bytes, check_->stream_bytes);
      ASSERT_EQ(r.digests.size(), check_->book.digests.size());
      for (std::size_t i = 0; i < r.digests.size(); ++i) {
        EXPECT_EQ(r.digests[i].event, check_->book.digests[i].event);
        EXPECT_EQ(r.digests[i].digest, check_->book.digests[i].digest);
      }
      // Each digest was timed apart, outside the timed part.
      ASSERT_EQ(r.digest_cycles.size(), r.digests.size());
      for (const std::uint64_t c : r.digest_cycles) EXPECT_GT(c, 0u);
      EXPECT_GT(r.cycles, 0u);
      EXPECT_GE(r.wall_ns, cycles_to_ns(r.cycles, r.hz()) / 2);
    }
  }
}

TEST_F(Bench, LatencyTimesEveryMessageByType) {
  const BenchResult r = bench(BenchMode::kLatency);
  ASSERT_EQ(r.latency.size(), kMessageTypes.size() + 1);
  EXPECT_EQ(r.latency.back().count(), check_->completeness.messages);
  for (std::size_t t = 0; t < kMessageTypes.size(); ++t) {
    EXPECT_EQ(r.latency[t].count(), check_->completeness.by_type[t]) << kMessageTypes[t];
  }
  const std::string json = bench_report(r, "x.gz");
  EXPECT_NE(json.find("\"latency\":{\"all\":{\"count\":"), std::string::npos);
  EXPECT_NE(json.find("\"p99_99_ns\":"), std::string::npos);
}

TEST_F(Bench, RefusesAMachineWithoutAnInvariantCounter) {
  TempFile lacking(text("flags : fpu tsc constant_tsc\n"));
  BenchSettings s = settings();
  s.cpuinfo = lacking.path();
  EXPECT_THROW(
      run_bench(file_->path(), BenchOptions{BenchMode::kDecode, LevelKind::kSorted, kSmall, s}),
      std::runtime_error);
}

TEST(BenchArithmetic, RoundsDown) {
  EXPECT_EQ(cycles_to_ns(2'999, 3'000'000'000), 999u);
  EXPECT_EQ(cycles_to_ns(3'000, 3'000'000'000), 1'000u);
  EXPECT_EQ(per_second(10, 3'000'000'001, 3'000'000'000), 9u);
  EXPECT_EQ(per_second(10, 0, 3'000'000'000), 0u);
  BenchResult r;
  r.hz_before = 3'000'000'001;
  r.hz_after = 3'000'000'002;
  EXPECT_EQ(r.hz(), 3'000'000'001u);
}

std::string read(const std::string& path) {
  std::ifstream f(path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

TEST_F(Bench, TheCommandWritesItsReport) {
  const std::string out = file_->path() + ".json";
  const AppContext ctx{
      {"abc123", true, false}, {1, std::nullopt}, out + ".log", kSmall, settings()};
  ASSERT_EQ(run_app({"bench", file_->path(), "--mode", "handler", "--peak", "40000", "--levels",
                     "array", "--arena-touch", "2", "--market", "Q", "--out", out},
                    ctx),
            0);
  const std::string json = read(out);
  std::filesystem::remove(out);
  EXPECT_NE(json.find("\"mode\":\"handler\",\"levels\":\"array\""), std::string::npos);
  EXPECT_NE(json.find("\"messages\":" + std::to_string(check_->completeness.messages) + ","),
            std::string::npos);
  EXPECT_NE(json.find("\"digests\":[{\"event\":\"O\""), std::string::npos);
  EXPECT_NE(json.find("\"digest_times\":[{\"event\":\"O\",\"cycles\":"), std::string::npos);
  // A peak of 40,000 gives 65,536 orders of 32 bytes and 131,072 index slots of 16 bytes.
  EXPECT_NE(json.find("\"memory\":{\"pool_bytes\":2097152,\"index_bytes\":2097152,"
                      "\"huge_page_bytes\":"),
            std::string::npos);
  EXPECT_NE(json.find(",\"loop_minor_faults\":"), std::string::npos);
  EXPECT_NE(json.find(",\"arena_touch_bytes\":2097152}"), std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(out + ".log"));  // not the final file: no run log
}

// The book alone applies no Operational Halt, so it needs no market code, which the name of this
// file does not give.
TEST_F(Bench, TheBookModeNeedsNoMarket) {
  const std::string out = file_->path() + ".json";
  const AppContext ctx{
      {"abc123", true, false}, {1, std::nullopt}, out + ".log", kSmall, settings()};
  ASSERT_EQ(
      run_app({"bench", file_->path(), "--mode", "book", "--peak", "40000", "--out", out}, ctx), 0);
  const std::string json = read(out);
  std::filesystem::remove(out);
  EXPECT_NE(json.find("\"mode\":\"book\",\"levels\":\"sorted\""), std::string::npos);
  EXPECT_NE(json.find("\"messages\":" + std::to_string(check_->completeness.messages) + ","),
            std::string::npos);
  EXPECT_NE(json.find("\"digests\":[{\"event\":\"O\""), std::string::npos);
}

TEST_F(Bench, ThePeakSizesThePool) {
  const std::string out = file_->path() + ".json";
  const AppContext ctx{
      {"abc123", true, false}, {1, std::nullopt}, out + ".log", kSmall, settings()};
  // The session's peak is far above 100 live orders, so a pool sized from 100 runs out.
  EXPECT_EQ(run_app({"bench", file_->path(), "--mode", "handler", "--peak", "100", "--market", "Q",
                     "--out", out},
                    ctx),
            3);
  EXPECT_FALSE(std::filesystem::exists(out));
}

// A full pool stops check and dump with the status bench gives (3), and their reports say why.
TEST_F(Bench, EveryCommandGivesAFullPoolOneStatus) {
  const std::string out = file_->path() + ".stop";
  StudyConfig full = kSmall;
  full.orders = 128;
  full.index_slots = 256;
  const AppContext ctx{{"abc123", true, false}, {1, std::nullopt}, out + ".log", full, settings()};
  EXPECT_EQ(run_app({"check", file_->path(), "--market", "Q", "--out", out + ".json"}, ctx), 3);
  std::ifstream report(out + ".json");
  std::stringstream text;
  text << report.rdbuf();
  EXPECT_NE(text.str().find("\"stop_reason\""), std::string::npos) << text.str();
  std::filesystem::create_directories(out + ".rows");
  EXPECT_EQ(
      run_app({"dump", file_->path(), "--symbols", "S1", "--market", "Q", "--out", out + ".rows"},
              ctx),
      3);
  std::filesystem::remove(out + ".json");
  std::filesystem::remove_all(out + ".rows");
}

// check reports the paged index's peak of pages, and bench sizes the index from it: one page fewer
// runs out.
TEST_F(Bench, ThePeakOfPagesSizesThePagedIndex) {
  const std::string out = file_->path() + ".paged";
  const AppContext ctx{
      {"abc123", true, false}, {1, std::nullopt}, out + ".log", kSmall, settings()};
  ASSERT_EQ(
      run_app({"check", file_->path(), "--market", "Q", "--index", "paged", "--out", out + ".json"},
              ctx),
      0);
  const std::string report = read(out + ".json");
  const std::string key = "\"peak_index_pages\":";
  const std::size_t at = report.find(key);
  ASSERT_NE(at, std::string::npos) << report;
  const std::uint64_t pages = std::stoull(report.substr(at + key.size()));
  EXPECT_GT(pages, 1u);
  EXPECT_NE(report.find("\"levels\":\"sorted\",\"index\":\"paged\""), std::string::npos);
  const auto run = [&](std::uint64_t n) {
    return run_app(
        {"bench", file_->path(), "--mode", "handler", "--peak", "40000", "--index", "paged",
         "--peak-pages", std::to_string(n), "--market", "Q", "--out", out + ".bench"},
        ctx);
  };
  ASSERT_EQ(run(pages), 0);
  const std::string json = read(out + ".bench");
  EXPECT_NE(json.find("\"mode\":\"handler\",\"levels\":\"sorted\",\"index\":\"paged\""),
            std::string::npos);
  EXPECT_EQ(run(pages - 1), 3);
  std::filesystem::remove(out + ".json");
  std::filesystem::remove(out + ".bench");
  // The open index's report names it and has no peak of pages.
  ASSERT_EQ(run_app({"check", file_->path(), "--market", "Q", "--out", out + ".json"}, ctx), 0);
  const std::string open = read(out + ".json");
  std::filesystem::remove(out + ".json");
  EXPECT_NE(open.find("\"levels\":\"sorted\",\"index\":\"open\""), std::string::npos);
  EXPECT_EQ(open.find(key), std::string::npos);
}

// check and dump take the paged index's capacity from --index-pages: the file's peak of pages is
// enough, one page fewer stops both with the status of a full capacity, and the report is the same
// at any capacity that is enough.
TEST_F(Bench, IndexPagesSizesThePagedIndexOfCheckAndDump) {
  const std::string out = file_->path() + ".pages";
  const AppContext ctx{
      {"abc123", true, false}, {1, std::nullopt}, out + ".log", kSmall, settings()};
  const auto check = [&](const std::vector<std::string>& more) {
    std::vector<std::string> args{"check",   file_->path(), "--market", "Q",
                                  "--index", "paged",       "--out",    out + ".json"};
    args.insert(args.end(), more.begin(), more.end());
    return run_app(args, ctx);
  };
  ASSERT_EQ(check({}), 0);
  const std::string report = read(out + ".json");
  const std::string key = "\"peak_index_pages\":";
  const std::uint64_t pages = std::stoull(report.substr(report.find(key) + key.size()));
  ASSERT_GT(pages, 1u);
  ASSERT_EQ(check({"--index-pages", std::to_string(pages)}), 0);
  EXPECT_EQ(read(out + ".json"), report);
  ASSERT_EQ(check({"--index-pages", std::to_string(4 * pages)}), 0);
  EXPECT_EQ(read(out + ".json"), report);
  EXPECT_EQ(check({"--index-pages", std::to_string(pages - 1)}), 3);
  EXPECT_NE(read(out + ".json").find("\"stop_reason\""), std::string::npos);
  std::filesystem::remove(out + ".json");

  const auto dump = [&](std::uint64_t n) {
    std::filesystem::create_directories(out + ".rows");
    return run_app({"dump", file_->path(), "--symbols", "S1", "--market", "Q", "--index", "paged",
                    "--index-pages", std::to_string(n), "--out", out + ".rows"},
                   ctx);
  };
  EXPECT_EQ(dump(pages), 0);
  EXPECT_EQ(dump(pages - 1), 3);
  std::filesystem::remove_all(out + ".rows");
}

TEST(BenchUsage, RejectsBadArguments) {
  const AppContext ctx{{"abc123", true, false}, {1, std::nullopt}, "unused", kSmall, {}};
  const std::string f = "x.gz";
  EXPECT_EQ(run_app({"bench", f, "--out", "o"}, ctx), 2);                       // no mode
  EXPECT_EQ(run_app({"bench", f, "--mode", "decode"}, ctx), 2);                 // no --out
  EXPECT_EQ(run_app({"bench", f, "--mode", "fast", "--out", "o"}, ctx), 2);     // unknown mode
  EXPECT_EQ(run_app({"bench", f, "--mode", "handler", "--out", "o"}, ctx), 2);  // no --peak
  EXPECT_EQ(run_app({"bench", f, "--mode", "book", "--out", "o"}, ctx), 2);     // no --peak
  EXPECT_EQ(run_app({"bench", f, "--mode", "decode", "--peak", "5", "--out", "o"}, ctx), 2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "inflate", "--levels", "map", "--out", "o"}, ctx), 2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "latency", "--peak", "0", "--out", "o"}, ctx), 2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "latency", "--peak", "1073741825", "--out", "o"}, ctx),
            2);
  EXPECT_EQ(run_app({"check", f, "--mode", "decode", "--market", "Q"}, ctx), 2);
  EXPECT_EQ(run_app({"check", f, "--peak", "5", "--market", "Q"}, ctx), 2);
  EXPECT_EQ(run_app({"check", f, "--arena-touch", "2", "--market", "Q"}, ctx), 2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "decode", "--arena-touch", "2", "--out", "o"}, ctx), 2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "handler", "--peak", "5", "--arena-touch", "513",
                     "--market", "Q", "--out", "o"},
                    ctx),
            2);
  // --index with a book only, --peak-pages exactly with the paged index in bench.
  EXPECT_EQ(run_app({"bench", f, "--mode", "handler", "--peak", "5", "--index", "paged", "--market",
                     "Q", "--out", "o"},
                    ctx),
            2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "handler", "--peak", "5", "--peak-pages", "5",
                     "--market", "Q", "--out", "o"},
                    ctx),
            2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "handler", "--peak", "5", "--index", "hash", "--market",
                     "Q", "--out", "o"},
                    ctx),
            2);
  EXPECT_EQ(run_app({"bench", f, "--mode", "decode", "--index", "open", "--out", "o"}, ctx), 2);
  EXPECT_EQ(run_app({"check", f, "--index", "paged", "--peak-pages", "5", "--market", "Q"}, ctx),
            2);
  EXPECT_EQ(run_app({"inflate", f, "--index", "open", "--out", "o"}, ctx), 2);
  // A mode with a book needs the market; the file name does not give it.
  EXPECT_EQ(run_app({"bench", f, "--mode", "handler", "--peak", "5", "--out", "o"}, ctx), 2);
}

TEST_F(Bench, TheGuardRefusesTheFinalFile) {
  const std::string out = file_->path() + ".json";
  const FileFingerprint fp{std::filesystem::file_size(file_->path()), std::nullopt};
  AppContext untagged{{"abc123", true, false}, fp, out + ".log", kSmall, settings()};
  untagged.read_of_record = {};  // as for a day not yet read of record
  EXPECT_EQ(run_app({"bench", file_->path(), "--mode", "decode", "--out", out}, untagged), 3);
  EXPECT_FALSE(std::filesystem::exists(out));
  // After the tag, handler-memory still refuses it: it runs on the development file only.
  const AppContext tagged{{"abc123", true, true}, fp, out + ".log", kSmall, settings()};
  EXPECT_EQ(run_app({"bench", file_->path(), "--mode", "handler-memory", "--peak", "40000",
                     "--market", "Q", "--out", out},
                    tagged),
            2);
  EXPECT_FALSE(std::filesystem::exists(out));
  EXPECT_FALSE(std::filesystem::exists(out + ".log"));
}

}  // namespace
