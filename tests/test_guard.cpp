// The guard and the run log (PROTOCOL.md 1.4, 1.5), with the final file's fingerprint replaced by
// that of a synthetic file (SPEC.md section 11).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "itchl3/app.hpp"
#include "itchl3/guard.hpp"
#include "synth.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

constexpr BuildInfo kTagged{"abc123", true, true};
constexpr BuildInfo kUntagged{"abc123", true, false};
constexpr BuildInfo kDirty{"abc123", false, true};
constexpr BuildInfo kV2{"abc123", true, true, true};
constexpr BuildInfo kV2Dirty{"abc123", false, true, true};
const StudyConfig kSmall{1 << 18, 1 << 19, 16 << 20, 256, 'Q', true};

// A gzip file larger than 1 MiB, so the first-MiB hash covers part of it.
Bytes big_session() {
  Stream b;
  std::uint64_t x = 88172645463325252u;  // xorshift, so that the file does not compress away
  for (std::uint32_t i = 1; i <= 120'000; ++i) {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    b.add(1, x, 'B', static_cast<std::uint32_t>(x >> 40),
          10'000 + 100 * static_cast<std::uint32_t>(x % 1000));  // 1,000 price levels
  }
  Bytes gz = gzip(Stream::session(b).bytes, 1);
  EXPECT_GT(gz.size(), std::size_t{1} << 20);
  return gz;
}

FileFingerprint fingerprint_of(const std::string& path) {
  return {std::filesystem::file_size(path), sha256_file(path, std::uint64_t{1} << 20)};
}

std::vector<std::string> lines(const std::string& path) {
  std::ifstream f(path);
  std::vector<std::string> out;
  for (std::string l; std::getline(f, l);) out.push_back(l);
  return out;
}

TEST(Guard, RecognisesTheFileBySizeOrFirstMib) {
  const Bytes gz = big_session();
  TempFile f(gz);
  const FileFingerprint fp = fingerprint_of(f.path());
  EXPECT_TRUE(matches_fingerprint(f.path(), fp));
  EXPECT_TRUE(matches_fingerprint(f.path(), {fp.size, std::nullopt}));  // size, no hash set
  EXPECT_TRUE(matches_fingerprint(f.path(), {fp.size + 1, fp.first_mib_sha256}));  // hash only
  EXPECT_FALSE(matches_fingerprint(f.path(), {fp.size + 1, std::nullopt}));
  Bytes other = gz;
  other[100] ^= 1;  // same size, different first MiB
  TempFile g(other);
  EXPECT_TRUE(matches_fingerprint(g.path(), fp));
  other.push_back(0);  // neither matches
  TempFile h(other);
  EXPECT_FALSE(matches_fingerprint(h.path(), fp));
}

// With the first-MiB hash set, a truncated or extended copy of the final file is still refused.
TEST(Guard, RefusesACopyOfAnotherSizeWithTheSameFirstMib) {
  const Bytes gz = big_session();
  TempFile f(gz);
  const FileFingerprint fp = fingerprint_of(f.path());
  Bytes truncated(gz.begin(), gz.end() - 1);
  Bytes extended = gz;
  extended.push_back(0);
  TempFile t(truncated), e(extended);
  EXPECT_THROW(enforce_guard(t.path(), fp, kUntagged), GuardRefusal);
  EXPECT_THROW(enforce_guard(e.path(), fp, kUntagged), GuardRefusal);
  EXPECT_THROW(enforce_guard(f.path(), fp, kUntagged), GuardRefusal);  // the final size
  TempFile bx(gzip(Stream::session(Stream{}).bytes));                  // another file, as BX is
  EXPECT_FALSE(enforce_guard(bx.path(), fp, kUntagged));
}

TEST(Guard, RefusesTheFinalFileWithoutTheTagOrFromADirtyTree) {
  TempFile f(big_session());
  const FileFingerprint fp = fingerprint_of(f.path());
  EXPECT_THROW(enforce_guard(f.path(), fp, kUntagged), GuardRefusal);
  EXPECT_THROW(enforce_guard(f.path(), fp, kDirty), GuardRefusal);
  EXPECT_TRUE(enforce_guard(f.path(), fp, kTagged));
  TempFile other(gzip(Stream::session(Stream{}).bytes));
  EXPECT_FALSE(enforce_guard(other.path(), fp, kUntagged));
}

TEST(Guard, CommandsRefuseBeforeWritingAnything) {
  TempFile f(big_session());
  const std::string dir = f.path() + ".d";
  std::filesystem::create_directories(dir);
  const AppContext ctx{kUntagged, fingerprint_of(f.path()), dir + "/runs.jsonl", kSmall};
  EXPECT_EQ(run_app({"inflate", f.path(), "--out", dir + "/raw"}, ctx), 3);
  EXPECT_EQ(run_app({"check", f.path(), "--out", dir + "/check.json", "--market", "Q"}, ctx), 3);
  EXPECT_EQ(
      run_app({"dump", f.path(), "--symbols", "S1", "--out", dir + "/rows", "--market", "Q"}, ctx),
      3);
  EXPECT_FALSE(std::filesystem::exists(dir + "/raw"));
  EXPECT_FALSE(std::filesystem::exists(dir + "/check.json"));
  EXPECT_FALSE(std::filesystem::exists(dir + "/rows"));
  EXPECT_FALSE(std::filesystem::exists(dir + "/runs.jsonl"));
  std::filesystem::remove_all(dir);
}

// The two files of 2020-01-30 are named and sized as emi.nasdaq.com lists them.
TEST(HeldOut, NamesTheTwoFilesOf20200130) {
  ASSERT_EQ(kHeldOutFiles.size(), 2u);
  EXPECT_EQ(kHeldOutFiles[0].name, "01302020.NASDAQ_ITCH50.gz");
  EXPECT_EQ(kHeldOutFiles[0].fingerprint.size, 5'597'158'940u);
  EXPECT_EQ(kHeldOutFiles[1].name, "20200130.BX_ITCH_50.gz");
  EXPECT_EQ(kHeldOutFiles[1].fingerprint.size, 721'906'618u);
}

// A held-out file, known by its fingerprint or by its name, is refused before the tag protocol-v2
// and from a dirty tree, whatever the tag protocol-freeze; every command refuses it before writing.
TEST(HeldOut, RefusedBeforeTheTagProtocolV2) {
  TempFile f(gzip(Stream::session(Stream{}).bytes));
  const std::vector<HeldOutFile> by_size{
      {"other-name.gz", {std::filesystem::file_size(f.path()), std::nullopt}}};
  const FileFingerprint no_final{1, std::nullopt};
  EXPECT_THROW(enforce_guard(f.path(), no_final, kTagged, by_size), GuardRefusal);
  EXPECT_THROW(enforce_guard(f.path(), no_final, kV2Dirty, by_size), GuardRefusal);
  EXPECT_FALSE(enforce_guard(f.path(), no_final, kV2, by_size));
  EXPECT_FALSE(enforce_guard(f.path(), no_final, kUntagged, {}));

  const std::string dir = f.path() + ".d";
  std::filesystem::create_directories(dir);
  const std::string named = dir + "/20200130.BX_ITCH_50.gz";
  std::filesystem::copy_file(f.path(), named);
  EXPECT_THROW(enforce_guard(named, no_final, kTagged), GuardRefusal);
  EXPECT_FALSE(enforce_guard(named, no_final, kV2));

  const AppContext ctx{kTagged, no_final, dir + "/runs.jsonl", kSmall, {}, by_size};
  EXPECT_EQ(run_app({"inflate", f.path(), "--out", dir + "/raw"}, ctx), 3);
  EXPECT_EQ(run_app({"check", f.path(), "--out", dir + "/check.json", "--market", "Q"}, ctx), 3);
  EXPECT_EQ(run_app({"bench", f.path(), "--mode", "decode", "--out", dir + "/bench.json"}, ctx), 3);
  EXPECT_FALSE(std::filesystem::exists(dir + "/raw"));
  EXPECT_FALSE(std::filesystem::exists(dir + "/check.json"));
  EXPECT_FALSE(std::filesystem::exists(dir + "/bench.json"));
  std::filesystem::remove_all(dir);
}

// After the tag protocol-v2, a run on a held-out file needs an output file and writes start and
// end lines to the held-out run log, not to the final file's.
TEST(RunLog, ARunOnAHeldOutFileWritesTheHeldOutLog) {
  TempFile f(gzip(Stream::session(Stream{}).bytes));
  const std::string dir = f.path() + ".d";
  const std::vector<HeldOutFile> by_size{
      {"other-name.gz", {std::filesystem::file_size(f.path()), std::nullopt}}};
  AppContext ctx{kV2, {1, std::nullopt}, dir + "/final/runs.jsonl", kSmall, {}, by_size};
  ctx.held_out_run_log = dir + "/held-out/runs.jsonl";
  EXPECT_EQ(run_app({"check", f.path(), "--market", "Q"}, ctx), 2);
  // handler-memory is for development files only.
  EXPECT_EQ(run_app({"bench", f.path(), "--mode", "handler-memory", "--peak", "100", "--market",
                     "Q", "--out", dir + "/bench.json"},
                    ctx),
            2);
  EXPECT_FALSE(std::filesystem::exists(ctx.held_out_run_log));
  ASSERT_EQ(run_app({"check", f.path(), "--out", dir + "/check.json", "--market", "Q"}, ctx), 0);
  const auto log = lines(ctx.held_out_run_log);
  ASSERT_EQ(log.size(), 2u);
  EXPECT_NE(log[0].find("\"command\":[\"itchl3\",\"check\""), std::string::npos);
  EXPECT_NE(log[1].find("\"sha256\":\"" + sha256_file(dir + "/check.json") + "\""),
            std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(ctx.run_log));
  std::filesystem::remove_all(dir);
}

TEST(Guard, CheckOnTheFinalFileNeedsAnOutputFile) {
  TempFile f(big_session());
  const std::string dir = f.path() + ".d";
  const AppContext ctx{kTagged, fingerprint_of(f.path()), dir + "/runs.jsonl", kSmall};
  EXPECT_EQ(run_app({"check", f.path(), "--market", "Q"}, ctx), 2);
  EXPECT_FALSE(std::filesystem::exists(ctx.run_log));
}

TEST(RunLog, ARunOnTheFinalFileWritesStartAndEndLines) {
  TempFile f(big_session());
  const std::string dir = f.path() + ".d";
  const AppContext ctx{kTagged, fingerprint_of(f.path()), dir + "/final/runs.jsonl", kSmall};
  ASSERT_EQ(run_app({"check", f.path(), "--out", dir + "/check.json", "--market", "Q"}, ctx), 0);
  ASSERT_EQ(run_app({"inflate", f.path(), "--out", dir + "/raw"}, ctx), 0);
  ASSERT_EQ(
      run_app({"dump", f.path(), "--symbols", "S1", "--out", dir + "/rows", "--market", "Q"}, ctx),
      0);
  const auto log = lines(ctx.run_log);
  ASSERT_EQ(log.size(), 6u);
  EXPECT_NE(log[5].find("\"sha256\":\"" + sha256_file(dir + "/rows/S1.csv") + "\""),
            std::string::npos);
  EXPECT_NE(log[5].find("\"sha256\":\"" + sha256_file(dir + "/rows/dump.json") + "\""),
            std::string::npos);
  EXPECT_NE(log[0].find("\"event\":\"start\""), std::string::npos);
  EXPECT_NE(log[0].find("\"commit\":\"abc123\""), std::string::npos);
  EXPECT_NE(log[0].find("\"command\":[\"itchl3\",\"check\""), std::string::npos);
  EXPECT_NE(log[1].find("\"event\":\"end\""), std::string::npos);
  EXPECT_NE(log[1].find("\"exit_status\":0"), std::string::npos);
  EXPECT_NE(log[1].find("\"sha256\":\"" + sha256_file(dir + "/check.json") + "\""),
            std::string::npos);
  EXPECT_NE(log[3].find("\"sha256\":\"" + sha256_file(dir + "/raw") + "\""), std::string::npos);
  std::filesystem::remove_all(dir);
}

TEST(RunLog, AnOutputThatCannotBeHashedStillGetsAnEndLine) {
  TempFile f(big_session());
  const std::string dir = f.path() + ".d";
  std::filesystem::create_directories(dir + "/out");
  const AppContext ctx{kTagged, fingerprint_of(f.path()), dir + "/runs.jsonl", kSmall};
  EXPECT_EQ(run_app({"inflate", f.path(), "--out", dir + "/out"}, ctx), 3);  // out is a directory
  const auto log = lines(ctx.run_log);
  ASSERT_EQ(log.size(), 2u);
  EXPECT_NE(log[1].find("\"exit_status\":3"), std::string::npos) << log[1];
  EXPECT_NE(log[1].find("\"sha256_error\":"), std::string::npos) << log[1];
  std::filesystem::remove_all(dir);
}

TEST(RunLog, OtherFilesAreNotLogged) {
  TempFile final_file(big_session());
  TempFile other(gzip(Stream::session(Stream{}).bytes));
  const std::string dir = other.path() + ".d";
  const AppContext ctx{kUntagged, fingerprint_of(final_file.path()), dir + "/runs.jsonl", kSmall};
  ASSERT_EQ(run_app({"check", other.path(), "--out", dir + ".json", "--market", "Q"}, ctx), 0);
  EXPECT_FALSE(std::filesystem::exists(ctx.run_log));
  std::filesystem::remove(dir + ".json");
}

TEST(Inflate, WritesTheDecompressedStream) {
  const Bytes plain = Stream::session(Stream{}).bytes;
  TempFile f(gzip(plain, 2));
  const std::string out = f.path() + ".raw";
  const AppContext ctx{kUntagged, {1, std::nullopt}, out + ".log", kSmall};
  ASSERT_EQ(run_app({"inflate", f.path(), "--out", out}, ctx), 0);
  std::ifstream in(out, std::ios::binary);
  const Bytes got((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT_EQ(got, plain);
  std::filesystem::remove(out);
}

TEST(App, RejectsBadUsage) {
  const AppContext ctx{kUntagged, {1, std::nullopt}, "unused", kSmall};
  EXPECT_EQ(run_app({}, ctx), 2);
  EXPECT_EQ(run_app({"check"}, ctx), 2);
  EXPECT_EQ(run_app({"inflate", "x.gz"}, ctx), 2);
  EXPECT_EQ(run_app({"frobnicate", "x.gz"}, ctx), 2);
  EXPECT_EQ(run_app({"check", "x.gz", "--bogus", "--market", "Q"}, ctx), 2);
}

}  // namespace
