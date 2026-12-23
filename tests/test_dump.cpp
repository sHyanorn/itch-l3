#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <tuple>
#include <utility>

#include "itchl3/dump.hpp"
#include "synth.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

std::vector<std::string> read_lines(const std::string& path) {
  std::ifstream f(path);
  std::vector<std::string> out;
  for (std::string line; std::getline(f, line);) out.push_back(line);
  return out;
}

struct Dumped {
  DumpResult result;
  std::vector<std::string> rows;  // S1's file, header first
};

Dumped dump_s1(const Stream& body, std::uint16_t locates = 2, std::size_t depth = 2) {
  TempFile f(gzip(Stream::session(body, locates).bytes));
  const std::string dir = f.path() + ".d";
  DumpOptions o{
      CheckOptions{StudyConfig{1 << 16, 1 << 17, 16 << 20, 256, 'Q', true}, LevelKind::kSorted},
      {"S1"},
      depth,
      dir};
  Dumped d{run_dump(f.path(), o), {}};
  d.rows = read_lines(dir + "/S1.csv");
  std::filesystem::remove_all(dir);
  return d;
}

TEST(Dump, WritesOneRowAfterEachBookMessageOfTheSymbol) {
  Stream b;
  b.add(1, 1, 'B', 100, 1'000'000, 10)
      .add(2, 2, 'S', 50, 2'000'000, 11)  // another symbol: no row
      .add_mpid(1, 3, 'S', 30, 1'010'000, 12)
      .executed(1, 1, 40, 13)
      .replace(1, 3, 4, 20, 1'020'000, 14)
      .add(1, 5, 'B', 7, 990'000, 15)
      .del(1, 9, 16)  // fails A1: a row with the book unchanged
      .trade(1, 17);  // not a book message: no row
  const Dumped d = dump_s1(b);
  ASSERT_TRUE(d.result.completed());
  ASSERT_EQ(d.result.symbols.size(), 1u);
  EXPECT_EQ(d.result.symbols[0].locate, 1u);
  EXPECT_EQ(d.result.symbols[0].rows, 6u);
  const std::vector<std::string> want = {
      // NOLINTNEXTLINE(bugprone-suspicious-missing-comma): one header line in two literals
      "timestamp,type,ref,a2_crossed,a1,1_bid_price,1_bid_shares,1_ask_price,1_ask_shares,"
      "2_bid_price,2_bid_shares,2_ask_price,2_ask_shares",
      "10,A,1,0,0,1000000,100,,,,,,",
      "12,F,3,0,0,1000000,100,1010000,30,,,,",
      "13,E,1,0,0,1000000,60,1010000,30,,,,",
      "14,U,4,0,0,1000000,60,1020000,20,,,,",
      "15,A,5,0,0,1000000,60,1020000,20,990000,7,,",
      "16,D,9,0,1,1000000,60,1020000,20,990000,7,,",
  };
  EXPECT_EQ(d.rows, want);
}

// A frame of a type outside SPEC.md section 4 is skipped (D048): the rows are those of the day
// without it, and the report gives its count with completeness not met.
TEST(Dump, SkipsAFrameOfAnUnknownType) {
  Stream with, without;
  with.add(1, 1, 'B', 100, 1'000'000, 10).frame(message('Z', 48, 1, 11)).executed(1, 1, 40, 12);
  without.add(1, 1, 'B', 100, 1'000'000, 10).executed(1, 1, 40, 12);
  const Dumped d = dump_s1(with);
  ASSERT_TRUE(d.result.completed());
  EXPECT_EQ(d.rows, dump_s1(without).rows);
  EXPECT_EQ(d.rows.size(), 3u);
  const std::string report = dump_report(d.result, "x.gz");
  EXPECT_NE(report.find("\"completeness\":\"not met\",\"refused_messages\":0,"
                        "\"unknown_type_frames\":1,"),
            std::string::npos)
      << report;
  EXPECT_NE(report.find("\"unknown_types\":{\"0x5a\":1}"), std::string::npos) << report;
}

TEST(Dump, FlagsAnExecutionThatFailedA2OnACrossedBook) {
  Stream b;
  b.trading_action(1, 'T')
      .add(1, 1, 'B', 100, 1'000'000, 10)
      .add(1, 2, 'B', 100, 990'000, 11)
      .add(1, 3, 'S', 100, 980'000, 12)  // the book is now crossed
      .executed(1, 2, 10, 13)            // not at the best bid: K3 if the references agree
      .executed(1, 1, 10, 14);           // at the best bid: passes A2
  const Dumped d = dump_s1(b, 1);
  ASSERT_TRUE(d.result.completed());
  EXPECT_EQ(d.result.check.book.ra[1].crossed, 1u);
  ASSERT_EQ(d.rows.size(), 6u);
  EXPECT_EQ(d.rows[4], "13,E,2,1,0,1000000,100,980000,100,990000,90,,");
  EXPECT_EQ(d.rows[5], "14,E,1,0,0,1000000,90,980000,100,990000,90,,");
}

// The execution that failed A2 before the directory message is not told by the symbol's first row.
TEST(Dump, StartsASymbolAnnouncedLateWithoutAnA2FailureOfBefore) {
  Stream b;
  b.trading_action(1, 'T')
      .add(1, 1, 'B', 100, 1'000'000, 10)
      .add(1, 2, 'B', 100, 990'000, 11)
      .add(1, 3, 'S', 100, 980'000, 12)
      .executed(1, 2, 10, 13)  // fails A2 on the crossed book
      .directory(1, "S1", 14)
      .executed(1, 1, 10, 15)   // at the best bid: passes A2
      .executed(1, 2, 10, 16);  // fails A2
  const Dumped d = dump_s1(b, 0, 1);
  ASSERT_TRUE(d.result.completed());
  ASSERT_EQ(d.rows.size(), 3u);
  EXPECT_EQ(d.rows[1], "15,E,1,0,0,1000000,90,980000,100");
  EXPECT_EQ(d.rows[2], "16,E,2,1,0,1000000,90,980000,100");
}

TEST(Dump, MarksTheA1KindOfEachRow) {
  Stream b;
  b.add(1, 1, 'B', 100, 1'000'000, 10)
      .add(2, 2, 'S', 50, 2'000'000, 11)   // S2's order: no row
      .executed(1, 9, 10, 12)              // kind 1: unknown reference
      .executed(1, 2, 10, 13)              // kind 2: S2's order under S1's locate
      .cancel(1, 1, 101, 14)               // kind 3: too many shares
      .replace(1, 1, 2, 5, 1'000'000, 15)  // kind 4: the new reference is live (S2's order)
      .del(2, 9, 16)                       // S2's failure: no row, and S1's next D is not marked
      .add(1, 3, 'B', 5, 990'000, 17)
      .del(1, 3, 18);
  const Dumped d = dump_s1(b);
  ASSERT_TRUE(d.result.completed());
  std::vector<std::string> kinds;  // timestamp:a1 of each row
  for (std::size_t i = 1; i < d.rows.size(); ++i) {
    std::istringstream row(d.rows[i]);
    std::array<std::string, 5> f;
    for (std::string& field : f) std::getline(row, field, ',');
    kinds.push_back(f[0] + ":" + f[4]);
  }
  const std::vector<std::string> want = {"10:0", "12:1", "13:2", "14:3", "15:4", "17:0", "18:0"};
  EXPECT_EQ(kinds, want);
}

TEST(Dump, WritesExactlyDepthLevelsOfEachSideWhenTheBookHasMore) {
  Stream b;
  for (std::uint32_t k = 1; k <= 17; ++k) {
    b.add(1, std::uint64_t{2} * k, 'B', k, 1'000'000 - 100 * k, 10);
    b.add(1, std::uint64_t{2} * k + 1, 'S', k, 1'000'000 + 100 * k, 10);
  }
  for (const std::size_t depth : {std::size_t{1}, std::size_t{5}, kMaxDepth}) {
    std::string want = "10,A,35,0,0";
    for (std::size_t k = 1; k <= depth; ++k) {
      want += "," + std::to_string(1'000'000 - 100 * k) + "," + std::to_string(k) + "," +
              std::to_string(1'000'000 + 100 * k) + "," + std::to_string(k);
    }
    const Dumped d = dump_s1(b, 1, depth);
    ASSERT_TRUE(d.result.completed());
    EXPECT_EQ(d.rows.back(), want) << "depth " << depth;
  }
}

TEST(Dump, StopsWritingALocateAnnouncedAgainForAnotherSymbol) {
  Stream b;
  b.add(1, 1, 'B', 100, 1'000'000, 10).directory(1, "S9", 11).add(1, 2, 'B', 5, 990'000, 12);
  const Dumped d = dump_s1(b, 1);
  ASSERT_TRUE(d.result.completed());
  EXPECT_EQ(d.result.symbols[0].rows, 1u);
  EXPECT_EQ(d.rows.size(), 2u);
}

TEST(Dump, ReportsASymbolNeverAnnounced) {
  TempFile f(gzip(Stream::session(Stream{}).bytes));
  const std::string dir = f.path() + ".d";
  DumpOptions o{
      CheckOptions{StudyConfig{1 << 16, 1 << 17, 16 << 20, 256, 'Q', true}, LevelKind::kSorted},
      {"S1", "NONE"},
      5,
      dir};
  const DumpResult r = run_dump(f.path(), o);
  EXPECT_TRUE(r.check.completed());
  EXPECT_FALSE(r.completed());
  EXPECT_EQ(r.symbols[0].locate, 1u);
  EXPECT_EQ(r.symbols[1].locate, 0u);
  EXPECT_EQ(read_lines(dir + "/NONE.csv").size(), 1u);  // the header only
  std::filesystem::remove_all(dir);
}

// The rows of a C marked non-printable, of another symbol and of an order the book does not know
// are left out, and each row's quote is the one before its message.
TEST(TradeRows, GiveEachCountedExecutionWithTheQuoteBeforeIt) {
  Stream b;
  b.trade(1, 10)  // before any order, of price 0 and side 0 as Stream writes it
      .add(1, 1, 'B', 100, 1'000'000, 11)
      .add(1, 2, 'S', 30, 1'010'000, 12)
      .add(2, 3, 'S', 30, 1'010'000, 13)
      .executed(2, 3, 5, 14)
      .executed(1, 9, 5, 15)
      .executed(1, 1, 100, 16)
      .executed_with_price(1, 2, 10, 'N', 1'005'000, 17)
      .executed_with_price(1, 2, 10, 'Y', 1'005'000, 18);
  const Stream s = Stream::session(b, 2);
  const auto book = std::make_unique<Book<SortedLevels>>(BookConfig{1 << 10, 1 << 11, 8 << 20});
  TradeRows trades({"S1"});
  using Quote = std::pair<std::uint32_t, std::uint64_t>;  // 0 and 0 for an empty side
  const auto quote = [](const Level* l) { return l ? Quote{l->price, l->total} : Quote{}; };
  using Row = std::tuple<std::uint64_t, char, char, std::uint32_t, std::uint64_t, Quote, Quote>;
  std::vector<Row> rows;
  MemorySource source(s.bytes.data(), s.bytes.size());
  FrameReader<MemorySource> frames(source);
  while (frames.next_block([&](std::uint64_t offset, Payload p) {
    if (p.empty()) return;
    dispatch(p, offset, [&](const auto& m) {
      trades(*book, m, [&](const TradeRow& r) {
        rows.emplace_back(r.timestamp, r.type, r.side, r.price, r.shares, quote(r.bid),
                          quote(r.ask));
      });
      book->apply(offset, m);
    });
  })) {
  }
  const std::vector<Row> want = {
      {10, 'P', '\0', 0, 0, {}, {}},
      {16, 'E', 'B', 1'000'000, 100, {1'000'000, 100}, {1'010'000, 30}},
      {18, 'C', 'S', 1'005'000, 10, {}, {1'010'000, 20}},
  };
  EXPECT_EQ(rows, want);
  EXPECT_EQ(trades.symbols().locate(0), 1u);
}

}  // namespace
