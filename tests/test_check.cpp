#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>

#include "itchl3/app.hpp"
#include "itchl3/book.hpp"
#include "itchl3/check.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "synth.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

// Small capacities: the correctness run's 512 MiB pool and index are not needed here.
const CheckOptions kOptions{StudyConfig{1 << 16, 1 << 17, 16 << 20, 256, 'Q', true},
                            LevelKind::kSorted};

CheckResult check_bytes(const Bytes& plain, std::size_t members = 1) {
  TempFile f(gzip(plain, members));
  return run_check(f.path(), kOptions);
}

Stream body() {
  Stream b;
  b.add(1, 1, 'B', 100, 1'000'000, 10).executed(1, 1, 40, 11).trade(1, 12).del(1, 1, 13);
  return b;
}

TEST(Check, AWholeSessionMeetsEveryCheck) {
  const CheckResult r = check_bytes(Stream::session(body()).bytes, 3);
  EXPECT_TRUE(r.completed());
  EXPECT_EQ(r.c1, Status::kMet);
  EXPECT_EQ(r.c2, Status::kMet);
  EXPECT_EQ(r.c3, Status::kMet);
  EXPECT_EQ(r.c5, Status::kMet);
  EXPECT_EQ(r.overall(), Status::kMet);
  EXPECT_TRUE(r.completeness.c4_end_frame());
  EXPECT_EQ(r.completeness.c6_decreases, 1u);  // M after the body: session events carry 0
  EXPECT_EQ(r.completeness.messages, 11u);
  EXPECT_EQ(r.gzip_members, 3u);
  EXPECT_EQ(r.completeness.book_messages[1], 3u);
  const std::string json = check_report(r, "x.gz");
  // R-a is met: the one E hit the best bid.
  EXPECT_NE(json.find("\"status\":\"met\"", json.find("\"r_a\"")), std::string::npos);
  EXPECT_NE(json.find("\"completeness\":\"met\""), std::string::npos);
  EXPECT_NE(json.find("\"symbol\":\"S1\""), std::string::npos);
}

TEST(Check, ReportsAMissingEndFrameWithoutFailing) {
  Bytes plain = Stream::session(body()).bytes;
  plain.resize(plain.size() - 2);  // drop the end frame
  const CheckResult r = check_bytes(plain);
  EXPECT_EQ(r.overall(), Status::kMet);
  EXPECT_FALSE(r.completeness.c4_end_frame());
  EXPECT_EQ(r.completeness.end_frames, 0u);
}

TEST(Check, CountsFramesAfterTheEndFrame) {
  Stream s = Stream::session(body());
  s.end_frame();
  const CheckResult r = check_bytes(s.bytes);
  EXPECT_EQ(r.completeness.end_frames, 2u);
  EXPECT_EQ(r.completeness.frames_after_end, 1u);
  EXPECT_TRUE(r.completeness.c4_end_frame());
}

TEST(Check, C3NeedsEachDailyEventOnceInOrder) {
  const auto with_events = [](const std::string& events) {
    Stream s;
    for (const char e : events) {
      s.system_event(e);
      if (e == 'O') s.directory(1, "S1");
    }
    return s.end_frame().bytes;
  };
  EXPECT_EQ(check_bytes(with_events("OSQMEC")).c3, Status::kMet);
  EXPECT_EQ(check_bytes(with_events("OSAQMBEC")).c3, Status::kMet);  // other codes are counted
  EXPECT_EQ(check_bytes(with_events("OSMQEC")).c3, Status::kNotMet);
  EXPECT_EQ(check_bytes(with_events("OSQQMEC")).c3, Status::kNotMet);
  EXPECT_EQ(check_bytes(with_events("OSMEC")).c3, Status::kNotMet);
  EXPECT_EQ(check_bytes(with_events("SOQMEC")).c3, Status::kNotMet);
  EXPECT_EQ(check_bytes(with_events("OSQMECA")).c3, Status::kNotMet);  // C is not the last message
  const CheckResult r = check_bytes(with_events("OSAQMBEC"));
  EXPECT_EQ(r.completeness.events, "OSAQMBEC");
}

TEST(Check, C5NeedsADirectoryMessageBeforeALocate) {
  Stream late;
  late.add(2, 1, 'B', 1, 1).directory(2, "LATE");
  const CheckResult r = check_bytes(Stream::session(late).bytes);
  EXPECT_EQ(r.c5, Status::kNotMet);
  EXPECT_EQ(r.completeness.c5_violations, 1u);
  EXPECT_EQ(r.overall(), Status::kNotMet);
}

TEST(Check, C6CountsDecreasingTimestamps) {
  Stream b;
  b.add(1, 1, 'B', 1, 1, 100)
      .add(1, 2, 'B', 1, 1, 50)
      .add(1, 3, 'B', 1, 1, 50)
      .add(1, 4, 'B', 1, 1, 10);
  Stream s;
  s.system_event('O', 0).directory(1, "S1", 0).system_event('S', 1).system_event('Q', 2);
  s.bytes.insert(s.bytes.end(), b.bytes.begin(), b.bytes.end());
  s.system_event('M', 200).system_event('E', 300).system_event('C', 400).end_frame();
  EXPECT_EQ(check_bytes(s.bytes).completeness.c6_decreases, 2u);
}

// A known type of a wrong length is damage, not a new type: the run stops there (C1).
TEST(Check, C1StopsTheRunAtAKnownTypeOfAWrongLength) {
  Stream s;
  s.system_event('O').directory(1, "S1");
  const std::uint64_t bad_offset = s.bytes.size();
  s.frame(message('A', 35, 1, 0));
  s.system_event('C').end_frame();
  const CheckResult r = check_bytes(s.bytes);
  EXPECT_FALSE(r.completed());
  EXPECT_EQ(r.c1, Status::kNotMet);
  EXPECT_EQ(r.c2, Status::kNotRun);
  EXPECT_EQ(r.c3, Status::kNotRun);
  EXPECT_EQ(r.c5, Status::kNotRun);
  EXPECT_NE(r.stop_reason.find("offset " + std::to_string(bad_offset)), std::string::npos)
      << r.stop_reason;
  EXPECT_EQ(r.completeness.messages, 2u);
}

// A frame of a type outside SPEC.md section 4 is skipped by its length and counted by its type
// byte (D048): every other message is read as in the day without it, C2 to C6 run, and C1 is not
// met, with the counts and the offset of the first such frame in the report.
TEST(Check, SkipsAndCountsAFrameOfAnUnknownType) {
  const Bytes unknown = message('Z', 48, 1, 12);
  Stream with;
  with.add(1, 1, 'B', 100, 1'000'000, 10).executed(1, 1, 40, 11).frame(unknown);
  with.trade(1, 12).del(1, 1, 13);
  const Bytes bytes = Stream::session(with).bytes;
  const auto at = static_cast<std::uint64_t>(
      std::search(bytes.begin(), bytes.end(), unknown.begin(), unknown.end()) - bytes.begin() - 2);
  const CheckResult r = check_bytes(bytes);
  const CheckResult plain = check_bytes(Stream::session(body()).bytes);
  EXPECT_TRUE(r.completed()) << r.stop_reason;
  EXPECT_EQ(r.c1, Status::kNotMet);
  EXPECT_EQ(r.c2, Status::kMet);
  EXPECT_EQ(r.c3, Status::kMet);
  EXPECT_EQ(r.c5, Status::kMet);
  EXPECT_EQ(r.overall(), Status::kNotMet);
  EXPECT_EQ(r.unknown_types.frames, 1u);
  EXPECT_EQ(r.unknown_types.counts['Z'], 1u);
  EXPECT_EQ(r.unknown_types.first_offset, at);
  EXPECT_EQ(r.stream_bytes, plain.stream_bytes + 2 + unknown.size());
  EXPECT_EQ(r.completeness.messages, plain.completeness.messages);
  EXPECT_EQ(r.completeness.by_type, plain.completeness.by_type);
  ASSERT_EQ(r.book.digests.size(), plain.book.digests.size());
  for (std::size_t i = 0; i < r.book.digests.size(); ++i) {
    EXPECT_EQ(r.book.digests[i].digest, plain.book.digests[i].digest) << i;
  }
  const std::string report = check_report(r, "x.gz");
  const std::string of_plain = check_report(plain, "x.gz");
  const std::string c1 =
      "\"C1\":{\"status\":\"not met\",\"unknown_type_frames\":1,"
      "\"first_unknown_type_offset\":" +
      std::to_string(at) + ",\"unknown_types\":{\"0x5a\":1}}";
  EXPECT_NE(report.find(c1), std::string::npos) << report;
  // C3 to C6, the counts by type and symbol, R-a's counters and the digests are those of the day
  // without the frame; R-a is not run, as for any file that fails completeness.
  const auto from = [](const std::string& j, const std::string& key) {
    return j.substr(j.find(key));
  };
  std::string rest = from(report, "\"C2\"");
  std::string rest_plain = from(of_plain, "\"C2\"");
  const std::string not_run =
      "\"status\":\"not run\",\"reason\":\"completeness not met or run stopped\"";
  const std::string met = "\"status\":\"met\"";
  const std::size_t status = rest.find(not_run);
  ASSERT_NE(status, std::string::npos) << rest;
  rest.replace(status, not_run.size(), met);
  EXPECT_EQ(rest, rest_plain);
}

// An unknown type whose length runs past the end of the stream is cut inside a frame (C2), gzip or
// plain, as any frame is.
TEST(Check, AnUnknownTypeCutByTheEndIsATruncatedStream) {
  Stream s;
  s.system_event('O').directory(1, "S1");
  const std::uint64_t cut_at = s.bytes.size();
  s.frame(message('Z', 48, 1, 0));
  Bytes plain = s.bytes;
  plain.resize(plain.size() - 10);
  TempFile f(plain);
  for (const CheckResult& r : {check_bytes(plain), run_check(f.path(), kOptions)}) {
    EXPECT_FALSE(r.completed());
    EXPECT_EQ(r.c2, Status::kNotMet);
    EXPECT_EQ(r.c1, Status::kNotRun);
    EXPECT_EQ(r.stop_reason, "stream ends inside the frame at offset " + std::to_string(cut_at) +
                                 " with 40 bytes of it");
  }
}

// A Direct Listing with Capital Raise message is counted and leaves the book as it was.
TEST(Check, CountsADirectListingWithNoEffectOnTheBook) {
  Stream with = body();
  with.frame(message('O', 48, 1, 14));
  const CheckResult r = check_bytes(Stream::session(with).bytes);
  const CheckResult plain = check_bytes(Stream::session(body()).bytes);
  EXPECT_EQ(r.overall(), Status::kMet);
  EXPECT_EQ(r.completeness.messages, plain.completeness.messages + 1);
  EXPECT_EQ(r.completeness.by_type[kTypeIndex['O']], 1u);
  ASSERT_EQ(r.book.digests.size(), plain.book.digests.size());
  for (std::size_t i = 0; i < r.book.digests.size(); ++i) {
    EXPECT_EQ(r.book.digests[i].digest, plain.book.digests[i].digest) << i;
  }
  EXPECT_NE(check_report(r, "x.gz").find("\"N\":0,\"O\":1}"), std::string::npos);
}

TEST(Check, C1RejectsAWrongLength) {
  Stream s;
  s.system_event('O');
  Bytes short_add = message('A', 35, 1, 0);
  s.frame(short_add);
  const CheckResult r = check_bytes(s.bytes);
  EXPECT_EQ(r.c1, Status::kNotMet);
  EXPECT_NE(r.stop_reason.find("length 35, expected 36"), std::string::npos) << r.stop_reason;
}

TEST(Check, C2FailsOnAStreamEndingInsideAFrame) {
  Bytes plain = Stream::session(body()).bytes;
  plain.resize(plain.size() - 5);
  const CheckResult r = check_bytes(plain);
  EXPECT_EQ(r.c2, Status::kNotMet);
  EXPECT_EQ(r.c1, Status::kNotRun);
  EXPECT_EQ(r.overall(), Status::kNotMet);
}

// C2 is about the gzip members, so a plain file never meets it: the report says "not applicable",
// and completeness and every other field but the file's own bytes are those of its gzip file.
TEST(Check, C2IsNotApplicableToAPlainFile) {
  const Bytes plain = Stream::session(body()).bytes;
  TempFile f(plain);
  const CheckResult p = run_check(f.path(), kOptions);
  const CheckResult g = check_bytes(plain);
  EXPECT_TRUE(p.completed());
  EXPECT_EQ(g.c2, Status::kMet);
  EXPECT_EQ(p.gzip_members, 0u);
  EXPECT_EQ(p.input_bytes, plain.size());
  EXPECT_EQ(p.stream_bytes, g.stream_bytes);
  std::string report = check_report(p, "x");
  const std::string c2 = "\"C2\":{\"status\":\"not applicable\"}";
  const auto at = report.find(c2);
  ASSERT_NE(at, std::string::npos) << report;
  report.replace(at, c2.size(), "\"C2\":{\"status\":\"met\"}");
  std::string of_gzip = check_report(g, "x");
  const auto members = of_gzip.find("\"gzip_members\":1");
  ASSERT_NE(members, std::string::npos);
  of_gzip.replace(members, 16, "\"gzip_members\":0");
  const auto bytes = [](std::string& j, std::uint64_t n) {
    const std::string key = "\"input_bytes\":" + std::to_string(n);
    j.replace(j.find(key), key.size(), "\"input_bytes\":N");
  };
  bytes(report, p.input_bytes);
  bytes(of_gzip, g.input_bytes);
  EXPECT_EQ(report, of_gzip);
  EXPECT_NE(report.find("\"completeness\":\"met\""), std::string::npos);
}

// A plain file cut inside a frame fails C2, as a gzip file of the same bytes does.
TEST(Check, C2FailsOnAPlainFileEndingInsideAFrame) {
  Bytes plain = Stream::session(body()).bytes;
  plain.resize(plain.size() - 5);
  TempFile f(plain);
  const CheckResult r = run_check(f.path(), kOptions);
  EXPECT_EQ(r.c2, Status::kNotMet);
  EXPECT_EQ(r.stop_reason, check_bytes(plain).stop_reason);
}

TEST(Check, C2FailsOnAnEmptyFile) {
  TempFile f(Bytes{});
  const CheckResult r = run_check(f.path(), kOptions);
  EXPECT_EQ(r.c2, Status::kNotMet);
  EXPECT_EQ(r.overall(), Status::kNotMet);
  EXPECT_EQ(check_report(r, "x").find("ranking"), std::string::npos);
}

TEST(Check, C1IsCheckedOnTheBytesBeforeADamagedTrailer) {
  Stream s;
  s.system_event('O').directory(1, "S1");
  s.frame(message('A', 35, 1, 0));  // breaks C1 in the same 1 MiB block as the damaged trailer
  Bytes gz = gzip(s.bytes);
  gz[gz.size() - 6] ^= 0xFF;
  TempFile f(gz);
  const CheckResult r = run_check(f.path(), kOptions);
  EXPECT_EQ(r.c1, Status::kNotMet);
  EXPECT_EQ(r.c2, Status::kNotRun);
}

TEST(Check, C2FailsOnADamagedMember) {
  Bytes gz = gzip(Stream::session(body()).bytes, 2);
  gz[gz.size() - 6] ^= 0xFF;  // the last member's CRC-32
  TempFile f(gz);
  const CheckResult r = run_check(f.path(), kOptions);
  EXPECT_EQ(r.c2, Status::kNotMet);
  EXPECT_FALSE(r.completed());
}

// A read error on the compressed input is a C2 failure with a report, as damage is: here the
// input is a directory, which opens but cannot be read.
#ifndef _WIN32  // Windows does not open a directory as a file
TEST(Check, C2FailsOnAReadError) {
  const CheckResult r = run_check(std::filesystem::temp_directory_path().string(), kOptions);
  EXPECT_EQ(r.c2, Status::kNotMet);
  EXPECT_EQ(r.stop_status, 1);
  EXPECT_NE(r.stop_reason.find("read error"), std::string::npos) << r.stop_reason;
}
#endif

// The exit status of `itchl3 check` tells a whole day from one that fails completeness, so that a
// batch job can stop on it: 0 when completeness is met, 4 when the run read the file and C3 fails.
TEST(Check, TheExitStatusSaysWhetherCompletenessIsMet) {
  const auto status = [](const std::string& events) {
    Stream s;
    std::uint64_t ts = 0;
    for (const char c : events) s.system_event(c, ts += 1'000'000'000);
    TempFile f(gzip(s.bytes));
    const AppContext ctx{
        {"abc123", true, false}, {1, std::nullopt}, f.path() + ".log", kOptions.study};
    const int code =
        run_app({"check", f.path(), "--market", "Q", "--out", f.path() + ".json"}, ctx);
    std::filesystem::remove(f.path() + ".json");
    return code;
  };
  EXPECT_EQ(status("OSQMEC"), 0);
  EXPECT_EQ(status("OSMEC"), 4);
}

// A message the book refuses shows that the file lacks messages, so `itchl3 check` and `itchl3
// dump` exit with 4 though completeness is met (D055); an execution away from the best price of a
// crossed book waits for R-b and counts as nothing here.
TEST(Check, TheExitStatusSaysWhetherTheBookRefusedMessages) {
  const auto run = [](const std::string& command, const Stream& b, const std::string& symbols) {
    TempFile f(gzip(Stream::session(b).bytes));
    const AppContext ctx{
        {"abc123", true, false}, {1, std::nullopt}, f.path() + ".log", kOptions.study};
    const std::string out = f.path() + ".out";
    std::vector<std::string> args{command, f.path(), "--market", "Q", "--out", out};
    if (command == "dump") args.insert(args.end(), {"--symbols", symbols});
    ::testing::internal::CaptureStdout();
    ::testing::internal::CaptureStderr();
    const int code = run_app(args, ctx);
    ::testing::internal::GetCapturedStdout();
    std::string said = ::testing::internal::GetCapturedStderr();
    std::filesystem::remove_all(out);
    if (const std::size_t at = said.find(f.path()); at != std::string::npos) {
      said.replace(at, f.path().size(), "FILE");
    }
    return std::pair{code, said};
  };
  Stream gap = body();
  gap.del(1, 9, 14).executed(1, 8, 10, 15);
  const std::string refused =
      "itchl3: the book refused 2 of the 13 messages: FILE lacks messages or repeats some, and the "
      "book after them may be wrong\n";
  Stream crossed;
  crossed.trading_action(1, 'T')
      .add(1, 1, 'B', 100, 1'000'000, 10)
      .add(1, 2, 'B', 100, 990'000, 11)
      .add(1, 3, 'S', 100, 980'000, 12)
      .executed(1, 2, 10, 13);
  for (const std::string command : {"check", "dump"}) {
    EXPECT_EQ(run(command, gap, "S1"), (std::pair{4, refused})) << command;
    EXPECT_EQ(run(command, body(), "S1"), (std::pair{0, std::string()})) << command;
    EXPECT_EQ(run(command, crossed, "S1"), (std::pair{0, std::string()})) << command;
  }
  // A symbol the file never announces has no rows, which stays status 1.
  EXPECT_EQ(run("dump", gap, "NONE"),
            (std::pair{1, "itchl3: NONE was never announced\n" + refused}));

  const CheckResult r = check_bytes(Stream::session(gap).bytes);
  EXPECT_EQ(r.overall(), Status::kMet);
  EXPECT_NE(check_report(r, "x.gz").find("\"completeness\":\"met\",\"refused_messages\":2,"),
            std::string::npos);
}

TEST(Ranking, FollowsProtocolSection53) {
  const auto ranks = [](std::size_t n) {
    std::vector<std::uint64_t> book(kLocates);
    for (std::size_t l = 1; l <= n; ++l) book[l] = 10'000 - l;  // locate l has rank l
    std::vector<std::uint64_t> out;
    for (const auto& x : rank_symbols(book).compared) {
      EXPECT_EQ(x.locate, x.rank);
      out.push_back(x.rank);
    }
    return out;
  };
  using V = std::vector<std::uint64_t>;
  EXPECT_EQ(ranks(2500), (V{1, 2, 3, 5, 10, 30, 100, 300, 1000, 2500}));
  EXPECT_EQ(ranks(500), (V{1, 2, 3, 5, 10, 30, 100, 300, 500}));
  EXPECT_EQ(ranks(1000), (V{1, 2, 3, 5, 10, 30, 100, 300, 1000}));
  EXPECT_EQ(ranks(4000), (V{1, 2, 3, 5, 10, 30, 100, 300, 1000, 3000}));
  EXPECT_EQ(ranks(4), (V{1, 2, 3, 4}));
  EXPECT_EQ(ranks(0), V{});
}

TEST(Ranking, BreaksTiesByTheLowerLocate) {
  std::vector<std::uint64_t> book(kLocates);
  book[9] = 5;
  book[4] = 5;
  book[7] = 6;
  const Ranking r = rank_symbols(book);
  ASSERT_EQ(r.n, 3u);
  ASSERT_EQ(r.compared.size(), 3u);
  EXPECT_EQ(r.compared[0].locate, 7);
  EXPECT_EQ(r.compared[1].locate, 4);
  EXPECT_EQ(r.compared[2].locate, 9);
}

// Counts the messages read_frame hands to a study.
struct Counter {
  std::uint64_t applied = 0;
  char last = 0;
  template <class M>
  void apply(std::uint64_t, const M& m) {
    ++applied;
    last = M::kType;
    EXPECT_EQ(m.h.type, M::kType);
  }
};

// read_frame decodes each frame once and hands the same message to the checks, the study and the
// caller; an end frame reaches none of them, and a frame that breaks C1 stops before any.
TEST(ReadFrame, DecodesEachFrameOnceForChecksStudyAndCaller) {
  Completeness checks;
  Counter study;
  std::uint64_t after_calls = 0;
  const auto after = [&](const Counter& s, const Completeness& c, const auto& m) {
    ++after_calls;
    EXPECT_EQ(s.applied, after_calls);  // after the study applied the message
    EXPECT_EQ(c.messages, after_calls);
    EXPECT_EQ(static_cast<char>(m.h.type), s.last);
  };
  Stream s;
  s.system_event('O').directory(1, "ONE").add(1, 7, 'B', 100, 10'000);
  MemorySource src(s.bytes.data(), s.bytes.size());
  FrameReader<MemorySource> frames(src);
  while (frames.next_block(
      [&](std::uint64_t off, Payload p) { read_frame(checks, study, off, p, after); })) {
  }
  EXPECT_EQ(after_calls, 3u);
  EXPECT_EQ(checks.by_type[kTypeIndex['A']], 1u);
  EXPECT_EQ(checks.symbols[1][0], 'O');

  read_frame(checks, study, 0, Payload(), after);  // an end frame
  EXPECT_EQ(checks.end_frames, 1u);
  EXPECT_EQ(after_calls, 3u);

  const std::array<std::uint8_t, 35> short_add{'A'};  // one byte short of an Add Order
  EXPECT_THROW(read_frame(checks, study, 99, short_add, after), FrameError);
  EXPECT_EQ(checks.messages, 3u);
  EXPECT_EQ(study.applied, 3u);
  EXPECT_EQ(checks.frames_after_end, 1u);
}

// The counts of a Book with the listener RefusalCounts, fed a file frame by frame as in README.md.
std::array<std::uint64_t, kAccepted> refusals(const std::string& path) {
  auto book = std::make_unique<Book<SortedLevels, RefusalCounts>>(
      BookConfig{.orders = 1 << 16, .index_slots = 1 << 17, .arena_bytes = 16 << 20});
  GzipReader gz(path);
  FrameReader<GzipReader> frames(gz);
  while (frames.next_block([&](std::uint64_t offset, Payload p) {
    if (!p.empty()) book->on_payload(offset, p);
  })) {
  }
  return book->listener().counts;
}

TEST(RefusalCounts, CountsADeleteOfAnUnknownOrder) {
  Stream b;
  b.add(1, 1, 'B', 100, 1'000'000, 10).del(1, 9, 11);
  TempFile f(gzip(Stream::session(b).bytes));
  const std::array<std::uint64_t, kAccepted> want{1, 0, 0, 0};
  EXPECT_EQ(refusals(f.path()), want);
  EXPECT_STREQ(RefusalCounts::kNames[kUnknownRef], "unknown_reference");
}

TEST(RefusalCounts, EqualTheA1FailuresOfCheck) {
  Stream b;
  b.add(1, 1, 'B', 100, 1'000'000, 10)
      .add(2, 2, 'S', 50, 2'000'000, 11)
      .executed(1, 9, 10, 12)              // unknown reference
      .executed(1, 2, 10, 13)              // another locate's order
      .cancel(1, 1, 101, 14)               // too many shares
      .replace(1, 1, 2, 5, 1'000'000, 15)  // the new reference is live
      .del(2, 9, 16)
      .add(1, 1, 'S', 5, 990'000, 17);  // the reference is live
  TempFile f(gzip(Stream::session(b, 2).bytes));
  const CheckResult r = run_check(f.path(), kOptions);
  ASSERT_TRUE(r.completed());
  std::array<std::uint64_t, kAccepted> want{};
  for (const auto& by_kind : r.book.a1) {
    for (std::size_t k = 0; k < want.size(); ++k) want[k] += by_kind[k];
  }
  EXPECT_EQ(want, (std::array<std::uint64_t, kAccepted>{2, 1, 1, 2}));
  EXPECT_EQ(refusals(f.path()), want);
}

}  // namespace
