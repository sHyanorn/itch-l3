// The distance of each update from the best price (include/itchl3/distance.hpp), on all three
// level structures.
#include <gtest/gtest.h>

#include <initializer_list>
#include <numeric>
#include <utility>

#include "book_helpers.hpp"
#include "itchl3/distance.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

template <class T>
class Distance : public ::testing::Test {};
using Structures = ::testing::Types<UseMap, UseSorted, UseArray>;
TYPED_TEST_SUITE(Distance, Structures);

constexpr std::uint32_t kP = 1'500'000;  // 150.0000; one tick is 100

using Buckets = std::array<std::uint64_t, DistanceCounts::kCap + 1>;

Buckets buckets(std::initializer_list<std::pair<std::size_t, std::uint64_t>> at) {
  Buckets b{};
  for (const auto& [i, n] : at) b[i] = n;
  return b;
}

// Measures each message before the handler applies it, as itchl3_distance does.
template <class H>
DistanceCounts measure(H& h, const Stream& s) {
  DistanceCounts c;
  DistanceRecorder<H> recorder(h, c);
  MemorySource src(s.bytes.data(), s.bytes.size());
  FrameReader<MemorySource> frames(src, 4096);
  while (frames.next_block([&](std::uint64_t off, const std::uint8_t* p, std::size_t len) {
    if (len == 0) return;
    recorder.on_payload(off, p, len);
    h.on_payload(off, p, len);
  })) {
  }
  return c;
}

TYPED_TEST(Distance, AddsCountTheLevelsBetterThanTheirPrice) {
  auto h = make_handler<TypeParam>();
  Stream s;
  s.add(1, 1, 'B', 100, kP);        // new, 0; side had 0 levels
  s.add(1, 2, 'B', 100, kP);        // existing, 0; 1
  s.add(1, 3, 'B', 100, kP - 100);  // new, 1; 1
  s.add(1, 4, 'B', 100, kP + 100);  // new best, 0; 2
  s.add(1, 5, 'B', 100, kP - 100);  // existing, 2; 3
  s.add(1, 6, 'S', 100, kP + 500);  // new, 0; 0
  s.add(1, 7, 'S', 100, kP + 300);  // new best ask, 0; 1
  s.add(1, 8, 'S', 100, kP + 600);  // new, 2; 2
  const DistanceCounts c = measure(*h, s);
  EXPECT_EQ(c.by_kind[kAddNewLevel], buckets({{0, 4}, {1, 1}, {2, 1}}));
  EXPECT_EQ(c.by_kind[kAddExistingLevel], buckets({{0, 1}, {2, 1}}));
  EXPECT_EQ(c.side_levels[0], 2u);  // 0 levels
  EXPECT_EQ(c.side_levels[1], 3u);  // 1 level
  EXPECT_EQ(c.side_levels[2], 3u);  // 2 or 3 levels
  EXPECT_EQ(c.max_side_levels, 3u);
  EXPECT_EQ(c.counted, 8u);
  EXPECT_EQ(c.failed_a1, 0u);
}

TYPED_TEST(Distance, RemovalsCountTheLevelsBetterThanTheOrder) {
  auto h = make_handler<TypeParam>();
  Stream s;
  s.add(1, 1, 'B', 100, kP + 100).add(1, 2, 'B', 100, kP).add(1, 3, 'B', 100, kP);
  s.add(1, 4, 'B', 100, kP - 100).add(1, 5, 'B', 100, kP - 200);
  s.executed(1, 4, 50);                           // 2
  s.executed_with_price(1, 2, 10, 'Y', kP - 50);  // 1
  s.cancel(1, 5, 1);                              // 3
  s.del(1, 1);                                    // 0
  s.executed(1, 3, 100);                          // 0: kP is now the best bid
  const DistanceCounts c = measure(*h, s);
  EXPECT_EQ(c.by_kind[kExecute], buckets({{0, 1}, {1, 1}, {2, 1}}));
  EXPECT_EQ(c.by_kind[kCancel], buckets({{3, 1}}));
  EXPECT_EQ(c.by_kind[kDelete], buckets({{0, 1}}));
  EXPECT_EQ(c.counted, 10u);
}

TYPED_TEST(Distance, AReplaceCountsBothHalvesAndTheNewOneWithoutTheOriginal) {
  auto h = make_handler<TypeParam>();
  Stream s;
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 100, kP - 100);
  s.add(1, 3, 'B', 100, kP - 200).add(1, 4, 'B', 100, kP - 200);
  // Alone at the best bid, moved below three levels of which its own then goes: 0 and 2.
  s.replace(1, 1, 10, 100, kP - 300);
  // Shares its level with order 4 and stays at its price: 1 and 1.
  s.replace(1, 3, 11, 100, kP - 200);
  // Alone at the best bid, same price: its level goes and comes back as a new one: 0 and 0.
  s.replace(1, 2, 12, 100, kP - 100);
  // An ask alone at the best price, moved behind one other level: 0 and 1.
  s.add(1, 20, 'S', 100, kP + 100).add(1, 21, 'S', 100, kP + 200);
  s.replace(1, 20, 22, 100, kP + 300);
  const DistanceCounts c = measure(*h, s);
  EXPECT_EQ(c.by_kind[kReplaceRemove], buckets({{0, 3}, {1, 1}}));
  EXPECT_EQ(c.by_kind[kReplaceAdd], buckets({{0, 1}, {1, 2}, {2, 1}}));
  EXPECT_EQ(c.max_side_levels, 3u);  // the bids throughout: each replace takes one level, adds one
  EXPECT_EQ(c.counted, 10u);
}

TYPED_TEST(Distance, DistancesOf64LevelsAndMoreShareTheLastBucket) {
  auto h = make_handler<TypeParam>();
  Stream s;
  for (std::uint32_t i = 0; i < 70; ++i) s.add(1, 1 + i, 'B', 100, kP - 100 * i);
  s.add(1, 100, 'B', 100, kP - 100 * 70);  // 70
  s.add(1, 101, 'B', 100, kP - 100 * 63);  // existing, 63
  s.executed(1, 70, 1);                    // the order at kP - 6900: 69
  const DistanceCounts c = measure(*h, s);
  Buckets added{};
  for (std::size_t i = 0; i < 64; ++i) added[i] = 1;
  added[64] = 7;  // 64 to 70
  EXPECT_EQ(c.by_kind[kAddNewLevel], added);
  EXPECT_EQ(c.by_kind[kAddExistingLevel], buckets({{63, 1}}));
  EXPECT_EQ(c.by_kind[kExecute], buckets({{64, 1}}));
  EXPECT_EQ(c.max_side_levels, 71u);
}

TYPED_TEST(Distance, MessagesThatFailA1AreNotCounted) {
  auto h = make_handler<TypeParam>();
  Stream s;
  s.add(1, 1, 'B', 100, kP).add(2, 2, 'S', 100, kP);
  s.executed(1, 99, 1);                       // unknown reference
  s.executed(2, 1, 1);                        // order 1 belongs to locate 1
  s.executed(1, 1, 101);                      // too many shares
  s.executed_with_price(1, 1, 101, 'Y', kP);  // too many shares
  s.cancel(1, 1, 101);                        // too many shares
  s.del(1, 99);                               // unknown reference
  s.del(2, 1);                                // other locate
  s.replace(1, 99, 5, 1, kP);                 // unknown original
  s.replace(1, 1, 2, 1, kP);                  // new reference already live
  s.add(1, 2, 'B', 1, kP);                    // reference already live
  s.add_mpid(1, 1, 'B', 1, kP);               // reference already live
  const DistanceCounts c = measure(*h, s);
  EXPECT_EQ(c.counted, 2u);
  EXPECT_EQ(c.failed_a1, 11u);
  std::uint64_t handler_a1 = 0;
  for (const auto& kinds : h->a1)
    handler_a1 += std::accumulate(kinds.begin(), kinds.end(), std::uint64_t{0});
  EXPECT_EQ(handler_a1, c.failed_a1);
}

}  // namespace
