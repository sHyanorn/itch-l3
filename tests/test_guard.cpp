// The guard and the run log (PROTOCOL.md 1.4, 1.5), with the final file's fingerprint replaced by
// that of a synthetic file (SPEC.md section 11).
#include <gtest/gtest.h>
#include <sys/stat.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <sstream>
#include <thread>

#include "itchl3/app.hpp"
#include "itchl3/guard.hpp"
#include "synth.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// windows.h first: winioctl.h needs its types.
#include <winioctl.h>
#endif

// A FIFO at path; Windows has none, and a test that needs one is skipped there.
#ifdef _WIN32
#define MAKE_FIFO(path) GTEST_SKIP() << "Windows has no FIFO"
#else
#define MAKE_FIFO(path) ASSERT_EQ(mkfifo((path).c_str(), 0600), 0)
#endif

namespace {

using namespace itchl3;
using namespace itchl3::test;

constexpr BuildInfo kTagged{"abc123", true, true};
constexpr BuildInfo kUntagged{"abc123", true, false};
constexpr BuildInfo kDirty{"abc123", false, true};
constexpr BuildInfo kV2{"abc123", true, true, true};
constexpr BuildInfo kV2Dirty{"abc123", false, true, true};
constexpr BuildInfo kV3{"abc123", true, true, true, true};
constexpr BuildInfo kV3Dirty{"abc123", false, true, true, true};
constexpr BuildInfo kV4{"abc123", true, true, true, true, true};
constexpr BuildInfo kV4Dirty{"abc123", false, true, true, true, true};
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

std::string read_text(const std::string& path) {
  std::ifstream f(path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

Bytes read_bytes(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Extends the file to size without taking disk space: the new bytes are a hole, which Windows
// leaves only in a file marked sparse.
void resize_sparse(const std::string& path, std::uintmax_t size) {
#ifdef _WIN32
  const HANDLE h = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
  DWORD bytes = 0;
  const bool sparse = h != INVALID_HANDLE_VALUE &&
                      DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &bytes, nullptr);
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  if (!sparse) throw std::runtime_error("cannot mark " + path + " sparse");
#endif
  std::filesystem::resize_file(path, size);
}

// A directory in the temporary directory, removed with everything in it when the object goes.
class TempDir {
 public:
  TempDir() : seed_(Bytes{}), path_(seed_.path() + ".d") {
    std::filesystem::create_directories(path_);
  }
  ~TempDir() { std::filesystem::remove_all(path_); }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  TempDir(TempDir&&) = delete;
  TempDir& operator=(TempDir&&) = delete;
  std::string file(const std::string& name, const Bytes& content) const {
    const std::string p = path_ + "/" + name;
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(content.data()),
            static_cast<std::streamsize>(content.size()));
    if (!f) throw std::runtime_error("cannot write " + p);
    return p;
  }
  const std::string& path() const { return path_; }

 private:
  TempFile seed_;  // reserves a unique name
  std::string path_;
};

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
  AppContext ctx{kUntagged, fingerprint_of(f.path()), dir + "/runs.jsonl", kSmall};
  ctx.read_of_record = {};  // as for a day not yet read of record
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

// The file of 2025-11-28 is named and sized as emi.nasdaq.com lists it, and has no first-MiB hash:
// the tag protocol-v3 comes before its download.
TEST(EvaluationV4, NamesTheTwoDays) {
  ASSERT_EQ(kEvaluationV4Files.size(), 2u);
  EXPECT_EQ(kEvaluationV4Files[0].name, "12302019.NASDAQ_ITCH50.gz");
  EXPECT_EQ(kEvaluationV4Files[0].fingerprint.size, kFinalFile.size);
  EXPECT_EQ(kEvaluationV4Files[0].fingerprint.first_mib_sha256, kFinalFile.first_mib_sha256);
  EXPECT_EQ(kEvaluationV4Files[1].name, kHeldOutV3Files[0].name);
  EXPECT_EQ(kEvaluationV4Files[1].fingerprint.size, kHeldOutV3Files[0].fingerprint.size);
}

// Either day, by its name or by its size, is refused by a build without the tag protocol-v4,
// whatever earlier tags it contains, and by a dirty tree; any other file passes. The files are
// empty or sparse: the guard reads names, sizes and at most a first MiB.
TEST(EvaluationV4, EitherDayIsRefusedBeforeTheTagProtocolV4) {
  const TempDir dir;
  const std::string final_sized = dir.file("a.gz", {});
  resize_sparse(final_sized, kFinalFile.size);
  const std::string v3_sized = dir.file("b.gz", {});
  resize_sparse(v3_sized, 4'735'308'661u);
  const std::string other = dir.file("20191230.BX_ITCH_50.gz", {1, 2, 3});
  for (const std::string& day : {final_sized, v3_sized, dir.file("12302019.NASDAQ_ITCH50.gz", {}),
                                 dir.file("S112825-v50.txt.gz", {})}) {
    EXPECT_THROW(enforce_v4_guard(day, kV3), GuardRefusal) << day;
    EXPECT_THROW(enforce_v4_guard(day, kV4Dirty), GuardRefusal) << day;
    EXPECT_TRUE(enforce_v4_guard(day, kV4)) << day;
  }
  EXPECT_FALSE(enforce_v4_guard(other, kV3));
  EXPECT_FALSE(enforce_v4_guard(other, kV4Dirty));
}

// A decompressed copy of a guarded day is refused as its gzip file is: by the stream's size, here
// on sparse files under other names, or by the gzip file's name without ".gz".
TEST(DecompressedDays, ACopyIsRefusedAsItsGzipFileIs) {
  const TempDir dir;
  const auto sized = [&](const std::string& name, std::uintmax_t size) {
    const std::string p = dir.file(name, {});
    resize_sparse(p, size);
    return p;
  };
  const FileFingerprint no_final{1, std::nullopt};

  const std::string final_copy = sized("a.itch", 8'251'407'909u);
  EXPECT_THROW(enforce_guard(final_copy, kFinalFile, kUntagged), GuardRefusal);
  EXPECT_THROW(enforce_guard(final_copy, kFinalFile, kDirty), GuardRefusal);
  EXPECT_TRUE(enforce_guard(final_copy, kFinalFile, kTagged));
  AppContext ctx{kUntagged, kFinalFile, dir.path() + "/runs.jsonl", kSmall};
  ctx.read_of_record = {};  // as for a day not yet read of record
  EXPECT_EQ(
      run_app({"check", final_copy, "--out", dir.path() + "/check.json", "--market", "Q"}, ctx), 3);
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/check.json"));

  for (const std::string& v2_copy :
       {sized("b.itch", 12'952'050'754u), sized("c.itch", 1'580'822'891u),
        dir.file("01302020.NASDAQ_ITCH50", {}), dir.file("20200130.BX_ITCH_50", {})}) {
    EXPECT_THROW(enforce_guard(v2_copy, no_final, kTagged), GuardRefusal) << v2_copy;
    EXPECT_FALSE(enforce_guard(v2_copy, no_final, kV2)) << v2_copy;
  }
  for (const std::string& v3_copy :
       {sized("d.itch", 11'269'366'583u), dir.file("S112825-v50.txt", {})}) {
    EXPECT_THROW(enforce_guard(v3_copy, no_final, kV2), GuardRefusal) << v3_copy;
    EXPECT_FALSE(enforce_guard(v3_copy, no_final, kV3)) << v3_copy;
  }
  for (const std::string& v4_copy :
       {final_copy, dir.path() + "/d.itch", dir.file("12302019.NASDAQ_ITCH50", {}),
        dir.path() + "/S112825-v50.txt"}) {
    EXPECT_THROW(enforce_v4_guard(v4_copy, kV3), GuardRefusal) << v4_copy;
    EXPECT_TRUE(enforce_v4_guard(v4_copy, kV4)) << v4_copy;
  }
}

// A pipe cannot be measured or hashed without consuming it, so only a build that may read every
// guarded day reads one; any other build refuses it, without opening it, and asks for the file.
TEST(Guard, APipeIsReadOnlyByABuildThatMayReadEveryGuardedDay) {
  const TempDir dir;
  const std::string pipe = dir.path() + "/day.itch";
  MAKE_FIFO(pipe);
  const FileFingerprint no_final{1, std::nullopt};
  for (const BuildInfo& build : {kUntagged, kTagged, kV2, kV3, kV4Dirty}) {
    try {
      enforce_guard(pipe, kFinalFile, build);
      ADD_FAILURE() << "a build without every tag or from a dirty tree read a pipe";
    } catch (const GuardRefusal& e) {
      const std::string what = e.what();
      EXPECT_NE(what.find("a pipe cannot be checked against the guarded days"), std::string::npos)
          << what;
      EXPECT_NE(what.find("pass the file itself"), std::string::npos) << what;
    }
  }
  EXPECT_FALSE(enforce_guard(pipe, kFinalFile, kV4));
  EXPECT_FALSE(enforce_v4_guard(pipe, kV4));

  const Bytes gz = gzip(Stream::session(Stream{}).bytes);
  AppContext ctx{kV3, no_final, dir.path() + "/runs.jsonl", kSmall};
  const std::string out = dir.path() + "/check.json";
  EXPECT_EQ(run_app({"check", pipe, "--out", out, "--market", "Q"}, ctx), 3);
  EXPECT_FALSE(std::filesystem::exists(out));
  ctx.build = kV4;
  std::thread writer([&] {
    std::ofstream f(pipe, std::ios::binary);
    f.write(reinterpret_cast<const char*>(gz.data()), static_cast<std::streamsize>(gz.size()));
  });
  EXPECT_EQ(run_app({"check", pipe, "--out", out, "--market", "Q"}, ctx), 0);
  writer.join();
  EXPECT_NE(read_bytes(out).size(), 0u);
  EXPECT_FALSE(std::filesystem::exists(ctx.run_log));
}

// Every refusal says how to get a build that may read the file.
TEST(Guard, ARefusalSaysHowToGetABuildThatMayReadTheFile) {
  const TempDir dir;
  const std::string final_copy = dir.file("a.itch", {});
  resize_sparse(final_copy, 8'251'407'909u);
  const std::string pipe = dir.path() + "/b.itch";
  MAKE_FIFO(pipe);
  const std::vector<std::function<void()>> refused{
      [&] { enforce_guard(final_copy, kFinalFile, kUntagged); },
      [&] { enforce_guard(dir.file("01302020.NASDAQ_ITCH50.gz", {}), kFinalFile, kTagged); },
      [&] { enforce_guard(dir.file("S112825-v50.txt.gz", {}), kFinalFile, kV2); },
      [&] { enforce_v4_guard(final_copy, kV3Dirty); },
      [&] { enforce_guard(pipe, kFinalFile, kV3); }};
  for (const auto& guard : refused) {
    try {
      guard();
      ADD_FAILURE() << "not refused";
    } catch (const GuardRefusal& e) {
      EXPECT_NE(std::string(e.what()).find(
                    "build from a clean tree of a full git clone, which has the protocol tags; a "
                    "clone made with --depth 1 or a source archive has none"),
                std::string::npos)
          << e.what();
    }
  }
}

TEST(HeldOutV3, NamesTheFileOf20251128) {
  ASSERT_EQ(kHeldOutV3Files.size(), 1u);
  EXPECT_EQ(kHeldOutV3Files[0].name, "S112825-v50.txt.gz");
  EXPECT_EQ(kHeldOutV3Files[0].fingerprint.size, 4'735'308'661u);
  EXPECT_FALSE(kHeldOutV3Files[0].fingerprint.first_mib_sha256);
}

// A file of the held-out size under another name is refused by a build without the tag
// protocol-v3, whatever earlier tags it contains, and by a dirty tree. The file is sparse: the
// guard reads its size and at most its first MiB.
TEST(HeldOutV3, AFileOfItsSizeIsRefusedBeforeTheTagProtocolV3) {
  const TempDir dir;
  const std::string sized = dir.file("other-name.gz", {});
  resize_sparse(sized, 4'735'308'661u);
  const FileFingerprint no_final{1, std::nullopt};
  EXPECT_THROW(enforce_guard(sized, no_final, kV2), GuardRefusal);
  EXPECT_THROW(enforce_guard(sized, no_final, kV3Dirty), GuardRefusal);
  EXPECT_FALSE(enforce_guard(sized, no_final, kV3));

  AppContext ctx{kV2, no_final, dir.path() + "/runs.jsonl", kSmall};
  ctx.read_of_record = {};  // as for a day not yet read of record
  EXPECT_EQ(run_app({"inflate", sized, "--out", dir.path() + "/raw"}, ctx), 3);
  EXPECT_EQ(run_app({"check", sized, "--out", dir.path() + "/check.json", "--market", "Q"}, ctx),
            3);
  EXPECT_EQ(run_app({"bench", sized, "--mode", "decode", "--out", dir.path() + "/bench.json"}, ctx),
            3);
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/raw"));
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/check.json"));
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/bench.json"));
}

// A file with the held-out name is refused before the tag protocol-v3. After it, a run needs an
// output file, takes market Q from the name and writes the run log of v3's held-out day, not v2's.
TEST(HeldOutV3, AFileOfItsNameIsRefusedThenLoggedInItsOwnRunLog) {
  const TempDir dir;
  const std::string named = dir.file("S112825-v50.txt.gz", gzip(Stream::session(Stream{}).bytes));
  const FileFingerprint no_final{1, std::nullopt};
  EXPECT_THROW(enforce_guard(named, no_final, kV2), GuardRefusal);
  EXPECT_FALSE(enforce_guard(named, no_final, kV3));

  AppContext ctx{kV2, no_final, dir.path() + "/final/runs.jsonl", kSmall};
  ctx.held_out_run_log = dir.path() + "/held-out/runs.jsonl";
  ctx.held_out_v3_run_log = dir.path() + "/held-out-v3/runs.jsonl";
  ctx.read_of_record = {};  // as for a day not yet read of record
  EXPECT_EQ(run_app({"check", named, "--out", dir.path() + "/check.json"}, ctx), 3);
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/check.json"));
  ctx.build = kV3;
  EXPECT_EQ(run_app({"check", named}, ctx), 2);  // no --out
  EXPECT_FALSE(std::filesystem::exists(ctx.held_out_v3_run_log));
  ASSERT_EQ(run_app({"check", named, "--out", dir.path() + "/check.json"}, ctx), 0);
  const auto log = lines(ctx.held_out_v3_run_log);
  ASSERT_EQ(log.size(), 2u);
  EXPECT_NE(log[0].find("\"command\":[\"itchl3\",\"check\""), std::string::npos);
  EXPECT_NE(log[1].find("\"sha256\":\"" + sha256_file(dir.path() + "/check.json") + "\""),
            std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(ctx.run_log));
  EXPECT_FALSE(std::filesystem::exists(ctx.held_out_run_log));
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

TEST(RunLog, TimesAreUtcToTheSecond) {
  EXPECT_TRUE(std::regex_match(utc_now(), std::regex(R"(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ)")))
      << utc_now();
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

// Every guarded day has been read of record, so a build that may not read one of record reads it
// all the same: its report says "of_record": false, it needs no --out and no run log holds it
// (D045). A clean build with the day's tag still records the run.
TEST(Guard, ADayReadOfRecordIsReadOffTheRecordByAnyOtherBuild) {
  const TempDir dir;
  const Bytes day = gzip(Stream::session(Stream{}).bytes);
  const std::string bx = dir.file("20200130.BX_ITCH_50.gz", day);
  const std::string v3 = dir.file("S112825-v50.txt.gz", day);
  Stream one;
  one.add(1, 1, 'B', 100, 1'000'000);
  const std::string final_copy = dir.file("final.gz", gzip(Stream::session(one).bytes));
  AppContext ctx{kUntagged, fingerprint_of(final_copy), dir.path() + "/final/runs.jsonl", kSmall};
  ctx.bench.calibration_ns = 1'000'000;
  ctx.bench.empty_regions = 1000;
  ctx.held_out_run_log = dir.path() + "/held-out/runs.jsonl";
  ctx.held_out_v3_run_log = dir.path() + "/held-out-v3/runs.jsonl";
  for (const BuildInfo& build : {kUntagged, kV4Dirty}) {
    ctx.build = build;
    for (const std::string& file : {bx, v3, final_copy}) {
      const std::string out = dir.path() + "/check.json";
      ASSERT_EQ(run_app({"check", file, "--market", "Q", "--out", out}, ctx), 0) << file;
      EXPECT_EQ(read_text(out).rfind("{\"of_record\":false,\"file\":", 0), 0u) << file;
      EXPECT_EQ(run_app({"check", file, "--market", "Q"}, ctx), 0) << file;
      ASSERT_EQ(
          run_app({"dump", file, "--symbols", "S1", "--out", dir.path() + "/rows", "--market", "Q"},
                  ctx),
          0);
      EXPECT_EQ(read_text(dir.path() + "/rows/dump.json").rfind("{\"of_record\":false,", 0), 0u);
#ifndef _WIN32  // where the bench exits with status 3 (src/windows.cpp)
      ASSERT_EQ(
          run_app({"bench", file, "--mode", "decode", "--out", dir.path() + "/bench.json"}, ctx),
          0);
      EXPECT_EQ(read_text(dir.path() + "/bench.json").rfind("{\"of_record\":false,", 0), 0u);
#endif
    }
  }
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/final"));
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/held-out"));
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/held-out-v3"));

  ctx.build = kV4;
  ASSERT_EQ(run_app({"check", bx, "--out", dir.path() + "/check.json"}, ctx), 0);
  EXPECT_EQ(read_text(dir.path() + "/check.json").find("of_record"), std::string::npos);
  EXPECT_EQ(lines(ctx.held_out_run_log).size(), 2u);
  // A day not yet read of record is refused as before.
  ctx.build = kUntagged;
  ctx.read_of_record = {};
  for (const std::string& file : {bx, v3, final_copy}) {
    EXPECT_EQ(run_app({"check", file, "--market", "Q", "--out", dir.path() + "/c.json"}, ctx), 3);
  }
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/c.json"));
}

// check on a FIFO fed with gz by another thread; a refused run leaves the FIFO to be drained, so
// the writer can finish.
int check_pipe(const std::string& pipe, const Bytes& gz, const std::string& out,
               const AppContext& ctx) {
  std::thread writer([&] {
    std::ofstream f(pipe, std::ios::binary);
    f.write(reinterpret_cast<const char*>(gz.data()), static_cast<std::streamsize>(gz.size()));
  });
  const int status = run_app({"check", pipe, "--out", out, "--market", "Q"}, ctx);
  if (!std::filesystem::exists(out)) {
    std::ifstream drain(pipe, std::ios::binary);
    std::array<char, 4096> buf{};
    while (drain.read(buf.data(), buf.size()) || drain.gcount() > 0) {
    }
  }
  writer.join();
  return status;
}

// A pipe is never read off the record, whatever its name: a build that may not read every guarded
// day refuses it (D041, D045).
TEST(Guard, APipeIsRefusedByADirtyBuildWhateverItsName) {
  const TempDir dir;
  const Bytes gz = gzip(Stream::session(Stream{}).bytes);
  AppContext ctx{kV4Dirty, {1, std::nullopt}, dir.path() + "/final/runs.jsonl", kSmall};
  ctx.held_out_run_log = dir.path() + "/held-out/runs.jsonl";
  ctx.held_out_v3_run_log = dir.path() + "/held-out-v3/runs.jsonl";
  for (const std::string name : {"day.itch", "S112825-v50.txt.gz", "01302020.NASDAQ_ITCH50.gz",
                                 "20200130.BX_ITCH_50", "S112825-v50.txt"}) {
    const std::string pipe = dir.path() + "/" + name;
    MAKE_FIFO(pipe);
    const std::string out = dir.path() + "/check.json";
    std::filesystem::remove(out);
    EXPECT_EQ(check_pipe(pipe, gz, out, ctx), 3) << name;
    EXPECT_FALSE(std::filesystem::exists(out)) << name;
  }
}

// A guarded day that is not in the list of an untagged build, under the name of one that is.
struct UnlistedDay {
  UnlistedDay() {
    ctx.held_out = {{"20200130.BX_ITCH_50.gz", {std::filesystem::file_size(named), std::nullopt}}};
    ctx.read_of_record = {"S112825-v50.txt.gz"};
  }
  TempDir dir;
  Bytes gz = gzip(Stream::session(Stream{}).bytes);
  std::string named = dir.file("S112825-v50.txt.gz", gz);
  AppContext ctx{kUntagged, {1, std::nullopt}, dir.path() + "/final/runs.jsonl", kSmall};
  std::string out = dir.path() + "/c.json";
};

// Off the record only if every guarded day the path matches is in the list: a day not in it is
// refused under the name of one that is, and as a pipe.
TEST(Guard, AnUnlistedDayIsRefusedUnderTheNameOfAListedOne) {
  const UnlistedDay d;
  EXPECT_EQ(run_app({"check", d.named, "--market", "Q", "--out", d.out}, d.ctx), 3);
  const std::string pipe_dir = d.dir.path() + "/pipe";
  std::filesystem::create_directories(pipe_dir);
  const std::string pipe = pipe_dir + "/S112825-v50.txt.gz";
  MAKE_FIFO(pipe);
  EXPECT_EQ(check_pipe(pipe, d.gz, d.out, d.ctx), 3);
  EXPECT_FALSE(std::filesystem::exists(d.out));
}

// And through a symbolic link of the listed name. Windows makes one only for an elevated process
// or in Developer Mode, and refuses it otherwise with ERROR_PRIVILEGE_NOT_HELD; a POSIX file
// system without links refuses it with EPERM. The step is skipped where the link is refused.
TEST(Guard, AnUnlistedDayIsRefusedThroughASymbolicLink) {
  const UnlistedDay d;
  const std::string link_dir = d.dir.path() + "/link";
  std::filesystem::create_directories(link_dir);
  const std::string link = link_dir + "/S112825-v50.txt.gz";
  try {
    std::filesystem::create_symlink(d.named, link);
  } catch (const std::filesystem::filesystem_error& e) {
#ifdef _WIN32
    if (e.code() != std::error_code(ERROR_PRIVILEGE_NOT_HELD, std::system_category())) throw;
#else
    if (e.code() != std::errc::operation_not_permitted) throw;
#endif
    GTEST_SKIP() << "cannot make a symbolic link: " << e.what();
  }
  EXPECT_EQ(run_app({"check", link, "--market", "Q", "--out", d.out}, d.ctx), 3);
  EXPECT_FALSE(std::filesystem::exists(d.out));
}

#ifdef _WIN32
// The bench times with the time stamp counter and reads Linux's /proc (src/windows.cpp).
TEST(Bench, ExitsWithStatus3OnWindows) {
  const TempDir dir;
  const std::string day = dir.file("day.gz", gzip(Stream::session(Stream{}).bytes));
  const AppContext ctx{kV4, {1, std::nullopt}, dir.path() + "/runs.jsonl", kSmall};
  EXPECT_EQ(run_app({"bench", day, "--mode", "decode", "--out", dir.path() + "/bench.json"}, ctx),
            3);
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/bench.json"));
}
#endif

// handler-memory runs on the development files only (PROTOCOL.md 6.3), in every build: a build not
// of record refuses it on a guarded day as a clean one does.
TEST(Guard, HandlerMemoryIsRefusedOnAGuardedDayByEveryBuild) {
  const TempDir dir;
  const std::string bx = dir.file("20200130.BX_ITCH_50.gz", gzip(Stream::session(Stream{}).bytes));
  AppContext ctx{kV4Dirty, {1, std::nullopt}, dir.path() + "/final/runs.jsonl", kSmall};
  ctx.held_out_run_log = dir.path() + "/held-out/runs.jsonl";
  for (const BuildInfo& build : {kV4Dirty, kUntagged, kV4}) {
    ctx.build = build;
    EXPECT_EQ(run_app({"bench", bx, "--mode", "handler-memory", "--peak", "100", "--out",
                       dir.path() + "/bench.json"},
                      ctx),
              2);
  }
  EXPECT_FALSE(std::filesystem::exists(dir.path() + "/bench.json"));
  EXPECT_FALSE(std::filesystem::exists(ctx.held_out_run_log));
}

TEST(Inflate, WritesTheDecompressedStream) {
  const Bytes plain = Stream::session(Stream{}).bytes;
  TempFile f(gzip(plain, 2));
  const std::string out = f.path() + ".raw";
  const AppContext ctx{kUntagged, {1, std::nullopt}, out + ".log", kSmall};
  ASSERT_EQ(run_app({"inflate", f.path(), "--out", out}, ctx), 0);
  EXPECT_EQ(read_bytes(out), plain);
  std::filesystem::remove(out);
}

// With --drop O the copy lacks every frame of type O and keeps every other byte in order, the end
// frame included, and the counts are printed. A System Event with event code O is not of type O.
TEST(Inflate, DropOLeavesOutTheFramesOfTypeO) {
  Stream with, without;
  with.frame(message('O', 48, 1, 5)).add(1, 7, 'B', 100, 10'000).frame(message('O', 48, 1, 6));
  with.del(1, 7).frame(message('O', 48, 2, 7));
  without.add(1, 7, 'B', 100, 10'000).del(1, 7);
  const Bytes plain = Stream::session(with).bytes;
  const Bytes expected = Stream::session(without).bytes;
  TempFile f(gzip(plain, 2));
  const std::string out = f.path() + ".raw";
  const AppContext ctx{kUntagged, {1, std::nullopt}, out + ".log", kSmall};
  testing::internal::CaptureStdout();
  ASSERT_EQ(run_app({"inflate", f.path(), "--out", out, "--drop", "O"}, ctx), 0);
  const std::string printed = testing::internal::GetCapturedStdout();
  EXPECT_EQ(read_bytes(out), expected);
  // session() frames: O, R, S, Q, the 5 of the body, M, E, C and the end frame.
  EXPECT_EQ(printed,
            "{\"frames\":13,\"dropped_o\":3,\"stream_bytes\":" + std::to_string(plain.size()) +
                ",\"written_bytes\":" + std::to_string(expected.size()) + "}\n");
  // Without the option the copy is the whole stream.
  ASSERT_EQ(run_app({"inflate", f.path(), "--out", out}, ctx), 0);
  EXPECT_EQ(read_bytes(out), plain);
  std::filesystem::remove(out);
}

// A stream that ends inside a frame stops the copy with the status of check C2.
TEST(Inflate, DropOStopsOnATruncatedStream) {
  Bytes plain = Stream::session(Stream{}).bytes;
  plain.pop_back();
  plain.push_back(9);  // the end frame's length becomes 9, with no payload behind it
  TempFile f(gzip(plain));
  const std::string out = f.path() + ".raw";
  const AppContext ctx{kUntagged, {1, std::nullopt}, out + ".log", kSmall};
  EXPECT_EQ(run_app({"inflate", f.path(), "--out", out, "--drop", "O"}, ctx), 1);
  std::filesystem::remove(out);
}

// inflate decompresses, so a file that is not gzip is refused with its first bytes before any
// output is written, and so is a gzip file whose first byte is damaged.
TEST(Inflate, RefusesAFileThatIsNotGzip) {
  const Bytes plain = Stream::session(Stream{}).bytes;
  Bytes damaged = gzip(plain);
  damaged[0] = 0x1e;
  const TempDir dir;
  const std::string out = dir.path() + "/raw";
  const AppContext ctx{kUntagged, {1, std::nullopt}, dir.path() + "/runs.jsonl", kSmall};
  for (const Bytes& input : {plain, damaged}) {
    const std::string f = dir.file("day.gz", input);
    std::array<char, 6> first{};
    std::snprintf(first.data(), first.size(), "%02x %02x", input[0], input[1]);
    for (const bool drop_o : {false, true}) {
      std::vector<std::string> args{"inflate", f, "--out", out};
      if (drop_o) args.insert(args.end(), {"--drop", "O"});
      testing::internal::CaptureStderr();
      EXPECT_EQ(run_app(args, ctx), 1);
      const std::string err = testing::internal::GetCapturedStderr();
      EXPECT_NE(err.find(std::string("is not gzip: it starts with ") + first.data()),
                std::string::npos)
          << err;
      EXPECT_FALSE(std::filesystem::exists(out));
    }
  }
}

// Nasdaq's name form SMMDDYY-v50.txt.gz gives market Q: the report equals that of --market Q and
// differs from that of --market B on a stream whose Operational Halt names market Q.
TEST(App, TheNasdaqDateNameGivesMarketQ) {
  Stream b;
  b.trading_action(1, 'T').add(1, 1, 'B', 100, 10'000).add(1, 2, 'B', 100, 9'900);
  b.operational_halt(1, 'Q', 'H').executed(1, 2, 1);  // K2 on market Q, K4 on market B
  const TempDir dir;
  const std::string named = dir.file("S010203-v50.txt.gz", gzip(Stream::session(b).bytes));
  const AppContext ctx{kUntagged, {1, std::nullopt}, "unused", kSmall};
  const auto report = [&](std::vector<std::string> args) {
    const std::string out = dir.path() + "/check.json";
    args.insert(args.end(), {"--out", out});
    EXPECT_EQ(run_app(args, ctx), 0);
    const Bytes r = read_bytes(out);
    return std::string(r.begin(), r.end());
  };
  const std::string by_name = report({"check", named});
  EXPECT_FALSE(by_name.empty());
  EXPECT_EQ(by_name, report({"check", named, "--market", "Q"}));
  EXPECT_NE(by_name, report({"check", named, "--market", "B"}));
  // Other names give no market.
  for (const char* other :
       {"S01020-v50.txt.gz", "S0102034-v50.txt.gz", "X010203-v50.txt.gz", "S01O203-v50.txt.gz",
        "S010203-v50.txt", "S010203-v51.txt.gz", "aS010203-v50.txt.gz"}) {
    const std::string path = dir.file(other, gzip(Stream::session(b).bytes));
    EXPECT_EQ(run_app({"check", path}, ctx), 2) << other;
  }
}

TEST(App, RejectsBadUsage) {
  const AppContext ctx{kUntagged, {1, std::nullopt}, "unused", kSmall};
  EXPECT_EQ(run_app({}, ctx), 2);
  EXPECT_EQ(run_app({"check"}, ctx), 2);
  EXPECT_EQ(run_app({"inflate", "x.gz"}, ctx), 2);
  EXPECT_EQ(run_app({"frobnicate", "x.gz"}, ctx), 2);
  EXPECT_EQ(run_app({"check", "x.gz", "--bogus", "--market", "Q"}, ctx), 2);
  // --drop takes O alone and belongs to inflate.
  EXPECT_EQ(run_app({"inflate", "x.gz", "--out", "o", "--drop", "P"}, ctx), 2);
  EXPECT_EQ(run_app({"inflate", "x.gz", "--out", "o", "--drop"}, ctx), 2);
  EXPECT_EQ(run_app({"check", "x.gz", "--drop", "O", "--market", "Q"}, ctx), 2);
  // --index-pages needs --index paged, in check and dump only.
  EXPECT_EQ(run_app({"check", "x.gz", "--index-pages", "5", "--market", "Q"}, ctx), 2);
  EXPECT_EQ(
      run_app({"check", "x.gz", "--index", "open", "--index-pages", "5", "--market", "Q"}, ctx), 2);
  EXPECT_EQ(
      run_app({"check", "x.gz", "--index", "paged", "--index-pages", "0", "--market", "Q"}, ctx),
      2);
  EXPECT_EQ(run_app({"inflate", "x.gz", "--out", "o", "--index-pages", "5"}, ctx), 2);
  EXPECT_EQ(run_app({"bench", "x.gz", "--mode", "handler", "--peak", "5", "--index", "paged",
                     "--peak-pages", "5", "--index-pages", "5", "--market", "Q", "--out", "o"},
                    ctx),
            2);
}

}  // namespace
