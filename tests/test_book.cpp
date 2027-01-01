// One scenario per book rule of SPEC.md section 7 and per class of PROTOCOL.md section 4, run on
// all three level structures with each order index.
#include <gtest/gtest.h>
#ifdef __linux__
#include <sys/resource.h>
#include <unistd.h>
#endif

#include <array>
#include <fstream>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

#include "book_helpers.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

template <class T>
class BookRules : public ::testing::Test {};
TYPED_TEST_SUITE(BookRules, Structures);

constexpr std::uint32_t kP = 1'500'000;  // 150.0000
using Q = std::vector<QueueRow>;

// O, the directory for locates 1 and 2, S, trading in both, then Q.
Stream open_market() {
  Stream s;
  s.system_event('O').directory(1, "ONE").directory(2, "TWO").system_event('S');
  s.trading_action(1, 'T').trading_action(2, 'T').system_event('Q');
  return s;
}

TYPED_TEST(BookRules, AddJoinsTheTailOfItsQueue) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 200, kP).add(1, 3, 'B', 50, kP + 100);
  s.add_mpid(1, 4, 'S', 70, kP + 300);
  feed(*h, s);
  const auto bids = side_of(*h, 1, 'B');
  ASSERT_EQ(bids.size(), 2u);
  EXPECT_EQ(bids[0].first, (LevelRow{kP + 100, 50, 1}));  // best bid first
  EXPECT_EQ(bids[1].first, (LevelRow{kP, 300, 2}));
  EXPECT_EQ(bids[1].second, (Q{{1, 100}, {2, 200}}));
  EXPECT_EQ(side_of(*h, 1, 'S')[0].second, (Q{{4, 70}}));
}

TYPED_TEST(BookRules, PartialExecutionAndCancelKeepThePlace) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 200, kP);
  s.executed(1, 1, 30).cancel(1, 1, 20).executed_with_price(1, 1, 10, 'Y', kP - 100);
  feed(*h, s);
  const auto bids = side_of(*h, 1, 'B');
  EXPECT_EQ(bids[0].first, (LevelRow{kP, 240, 2}));
  EXPECT_EQ(bids[0].second, (Q{{1, 40}, {2, 200}}));
}

TYPED_TEST(BookRules, AnOrderAtZeroSharesIsRemoved) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'S', 100, kP).add(1, 2, 'S', 200, kP).add(1, 3, 'S', 10, kP + 100);
  s.executed(1, 1, 100).cancel(1, 3, 10);
  feed(*h, s);
  const auto asks = side_of(*h, 1, 'S');
  ASSERT_EQ(asks.size(), 1u);  // the level at kP + 100 went with its last order
  EXPECT_EQ(asks[0].second, (Q{{2, 200}}));
  EXPECT_EQ(h->book().pool().live(), 1u);
  s = Stream();
  s.executed_with_price(1, 2, 200, 'N', kP);
  feed(*h, s);
  EXPECT_TRUE(side_of(*h, 1, 'S').empty());
  EXPECT_EQ(h->book().pool().live(), 0u);
}

TYPED_TEST(BookRules, DeleteRemovesTheOrder) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 200, kP).add(1, 3, 'B', 300, kP).del(1, 2);
  feed(*h, s);
  EXPECT_EQ(side_of(*h, 1, 'B')[0].second, (Q{{1, 100}, {3, 300}}));
  h->book().check_invariants();
}

TYPED_TEST(BookRules, ReplaceMovesToTheTailUnderTheNewReference) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'S', 100, kP).add(1, 2, 'S', 200, kP);
  s.replace(1, 1, 10, 150, kP);       // same price: to the tail of the queue
  s.replace(1, 2, 20, 50, kP + 100);  // new price, same side and symbol
  feed(*h, s);
  const auto asks = side_of(*h, 1, 'S');
  ASSERT_EQ(asks.size(), 2u);
  EXPECT_EQ(asks[0].second, (Q{{10, 150}}));
  EXPECT_EQ(asks[1].second, (Q{{20, 50}}));
  EXPECT_TRUE(side_of(*h, 1, 'B').empty());
}

// A replace whose references share one probe run of the index with a live order: erasing the
// original empties a slot ahead of where the new reference's first probe ended, so the new order
// must go where a second probe finds room.
TYPED_TEST(BookRules, AReplaceProbesTheIndexAgainAfterErasingTheOriginal) {
  OrderIndex empty(8);  // in an empty index, find_slot gives a reference's home position
  std::vector<std::uint64_t> refs;
  const std::uint32_t home = empty.find_slot(1).pos;
  for (std::uint64_t r = 1; refs.size() < 3; ++r) {
    if (empty.find_slot(r).pos == home) refs.push_back(r);
  }
  auto h = std::make_unique<StudyOf<TypeParam>>(StudyConfig{8, 8, 1 << 20, 16, 'Q', true});
  Stream s = open_market();
  s.add(1, refs[0], 'B', 100, kP).add(1, refs[1], 'B', 200, kP);  // at home and home + 1
  s.replace(1, refs[1], refs[2], 300, kP);  // the first probe of refs[2] ends at home + 2
  feed(*h, s);
  EXPECT_EQ(h->book().slot_of(refs[1]), kNil);
  ASSERT_NE(h->book().slot_of(refs[2]), kNil) << "the new reference is not found in the index";
  h->book().check_invariants();
  EXPECT_EQ(side_of(*h, 1, 'B')[0].second, (Q{{refs[0], 100}, {refs[2], 300}}));
}

TYPED_TEST(BookRules, TradeMessagesChangeNothing) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP);
  feed(*h, s);
  const std::uint64_t before = digest(h->book());
  s = Stream();
  s.trade(1).frame(message('Q', 40, 1, 0)).frame(message('B', 19, 0, 0));
  feed(*h, s);
  EXPECT_EQ(digest(h->book()), before);
}

TYPED_TEST(BookRules, A1FailuresLeaveTheBookUnchanged) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).add(2, 2, 'S', 100, kP);
  feed(*h, s);
  const std::uint64_t before = digest(h->book());
  s = Stream();
  s.executed(1, 99, 1);   // unknown reference
  s.executed(2, 1, 1);    // order 1 belongs to locate 1
  s.executed(1, 1, 101);  // too many shares
  s.cancel(1, 1, 101);    // too many shares
  s.executed_with_price(1, 1, 101, 'Y', kP);
  s.del(1, 99);                  // unknown reference
  s.replace(1, 99, 5, 1, kP);    // unknown original
  s.replace(1, 1, 2, 1, kP);     // new reference already live (order 2)
  s.add(1, 2, 'B', 1, kP);       // reference already live
  s.add_mpid(1, 1, 'B', 1, kP);  // reference already live
  feed(*h, s);
  EXPECT_EQ(digest(h->book()), before);
  const auto& a1 = h->counts().a1;
  EXPECT_EQ(a1[kTypeIndex['E']][kUnknownRef], 1u);
  EXPECT_EQ(a1[kTypeIndex['E']][kOtherLocate], 1u);
  EXPECT_EQ(a1[kTypeIndex['E']][kTooManyShares], 1u);
  EXPECT_EQ(a1[kTypeIndex['X']][kTooManyShares], 1u);
  EXPECT_EQ(a1[kTypeIndex['C']][kTooManyShares], 1u);
  EXPECT_EQ(a1[kTypeIndex['D']][kUnknownRef], 1u);
  EXPECT_EQ(a1[kTypeIndex['U']][kUnknownRef], 1u);
  EXPECT_EQ(a1[kTypeIndex['U']][kRefAlreadyLive], 1u);
  EXPECT_EQ(a1[kTypeIndex['A']][kRefAlreadyLive], 1u);
  EXPECT_EQ(a1[kTypeIndex['F']][kRefAlreadyLive], 1u);
  EXPECT_EQ(h->counts().ra[1].executed, 0u);
}

TYPED_TEST(BookRules, A2ClassifiesExecutionsAwayFromTheBestPrice) {
  auto h = make_study<TypeParam>();
  Stream s;
  s.system_event('O').directory(1, "ONE").directory(2, "TWO").system_event('S');
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 100, kP - 100);
  s.executed(1, 2, 10);  // before Q: K1
  s.trading_action(1, 'T').system_event('Q');
  s.add(2, 3, 'S', 100, kP).add(2, 4, 'S', 100, kP + 100);
  s.executed(2, 4, 10);             // locate 2 has no Stock Trading Action: K2
  s.executed(1, 2, 10);             // trading, not crossed: K4
  s.add(1, 5, 'S', 100, kP - 100);  // ask at or below the best bid: crossed
  s.executed(1, 2, 10);             // crossed or locked: K3 if the references agree
  s.executed(1, 1, 10);             // at the best bid and at the head of its queue: passes, A3
  s.add(1, 6, 'B', 100, kP).executed(1, 6, 10);  // at the best bid, second in the queue
  feed(*h, s);
  EXPECT_EQ(h->counts().ra[1].k1, 1u);
  EXPECT_EQ(h->counts().ra[2].k2, 1u);
  EXPECT_EQ(h->counts().ra[1].k4, 1u);
  EXPECT_EQ(h->counts().ra[1].crossed, 1u);
  EXPECT_EQ(h->counts().ra[1].a2_pass, 2u);
  EXPECT_EQ(h->counts().ra[1].executed, 5u);
  EXPECT_EQ(h->counts().a3_head, 1u);
}

TYPED_TEST(BookRules, OperationalHaltCountsOnlyForTheFilesMarket) {
  auto h = make_study<TypeParam>('B');
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 100, kP - 100);
  s.operational_halt(1, 'Q', 'H');  // another market: ignored
  s.executed(1, 2, 1);              // K4
  s.operational_halt(1, 'B', 'H');  // this market: not trading
  s.executed(1, 2, 1);              // K2
  s.operational_halt(1, 'B', 'T');
  s.executed(1, 2, 1);  // K4
  feed(*h, s);
  EXPECT_EQ(h->counts().ra[1].k4, 2u);
  EXPECT_EQ(h->counts().ra[1].k2, 1u);
}

TYPED_TEST(BookRules, ExecutionsWithPriceAreCountedNotJudged) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'S', 100, kP).add(1, 2, 'S', 100, kP + 100);
  s.executed_with_price(1, 2, 10, 'N', kP);  // not at the best price, non-printable
  s.executed_with_price(1, 1, 10, 'Y', kP);  // at the best price, printable
  feed(*h, s);
  EXPECT_EQ(h->counts().c_counts[0][0], 1u);
  EXPECT_EQ(h->counts().c_counts[1][1], 1u);
  EXPECT_EQ(h->counts().ra[1].k4 + h->counts().ra[1].a2_pass, 0u);
}

TYPED_TEST(BookRules, AnInvalidSideStopsTheRun) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'X', 100, kP);
  EXPECT_THROW(feed(*h, s), DataError);
}

TYPED_TEST(BookRules, AFullPoolStopsTheRunAndLeavesTheBooksWhole) {
  auto h = std::make_unique<StudyOf<TypeParam>>(
      with_small_pages(StudyConfig{4, 8, 1 << 20, 16, 'Q', true}));
  Stream s = open_market();
  for (std::uint64_t r = 1; r <= 5; ++r)
    s.add(1, r, 'B', 1, kP + 100 * static_cast<std::uint32_t>(r));
  EXPECT_THROW(feed(*h, s), CapacityError);
  h->book().check_invariants();
  EXPECT_EQ(h->book().pool().live(), 4u);
}

// Orders with 0 shares, each at a new price, until the level arena is full: the order whose level
// did not fit leaves no trace in the pool, its peak, the index or the counters.
TYPED_TEST(BookRules, AFullLevelArenaStopsTheRunAndRollsTheAddBack) {
  auto h = std::make_unique<StudyOf<TypeParam>>(
      with_small_pages(StudyConfig{1 << 14, 1 << 15, 4096, 16, 'Q', true}));
  Stream s = open_market();
  constexpr std::uint64_t kOrders = 2000;
  for (std::uint64_t r = 1; r <= kOrders; ++r)
    s.add(1, r, 'B', 0, kP + 100 * static_cast<std::uint32_t>(r));
  EXPECT_THROW(feed(*h, s), CapacityError);
  h->book().check_invariants();
  const std::uint64_t live = h->book().pool().live();
  ASSERT_GT(live, 0u);
  ASSERT_LT(live, kOrders);
  EXPECT_EQ(h->book().pool().peak(), live);
  EXPECT_EQ(h->book().added(), live);
  EXPECT_EQ(h->counts().zero_share_orders, live);
  EXPECT_NE(h->book().slot_of(live), kNil);
  EXPECT_EQ(h->book().slot_of(live + 1), kNil);
}

// With digest_at_events off, a System Event records no digest until record_digest() is called,
// and the digest it then records is the one the study would have recorded itself.
TYPED_TEST(BookRules, ADigestCanBeTakenAfterItsSystemEvent) {
  StudyConfig config = small_config();
  auto at_events = std::make_unique<StudyOf<TypeParam>>(config);
  config.digest_at_events = false;
  auto later = std::make_unique<StudyOf<TypeParam>>(config);
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).system_event('M');
  feed(*at_events, s);
  feed(*later, s);
  EXPECT_EQ(at_events->digest_count, 4u);
  EXPECT_EQ(later->digest_count, 0u);
  later->record_digest();
  ASSERT_EQ(later->digest_count, 1u);
  EXPECT_EQ(later->digests[0].event, 'M');
  EXPECT_EQ(later->digests[0].digest, at_events->digests[3].digest);
}

// best and depth give the levels for_each gives, best first, and depth stops at the span's size.
TYPED_TEST(BookRules, BestAndDepthReadTheLevels) {
  auto h = make_study<TypeParam>();
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kP).add(1, 2, 'B', 200, kP).add(1, 3, 'B', 50, kP + 100);
  s.add(1, 4, 'S', 70, kP + 300).add(1, 5, 'B', 10, kP - 200);
  feed(*h, s);
  const auto& book = h->book();
  EXPECT_EQ(book.best(1, 'B'), (LevelView{kP + 100, 50, 1}));
  EXPECT_EQ(book.best(1, 'S'), (LevelView{kP + 300, 70, 1}));
  EXPECT_EQ(book.best(2, 'B'), std::nullopt);
  std::array<LevelView, 5> out{};
  ASSERT_EQ(book.depth(1, 'B', out), 3u);
  EXPECT_EQ(out[0], (LevelView{kP + 100, 50, 1}));
  EXPECT_EQ(out[1], (LevelView{kP, 300, 2}));
  EXPECT_EQ(out[2], (LevelView{kP - 200, 10, 1}));
  EXPECT_EQ(book.depth(1, 'B', std::span(out).first(2)), 2u);
  EXPECT_EQ(book.depth(1, 'S', std::span(out).first(0)), 0u);
  EXPECT_EQ(book.depth(2, 'S', out), 0u);
}

// The symbol table follows the Stock Directory messages, the last one for a locate winning.
TYPED_TEST(BookRules, TheSymbolTableFollowsTheDirectory) {
  const auto padded = [](const char* name) {
    Symbol s;
    s.fill(' ');
    for (std::size_t i = 0; name[i] != 0; ++i) s[i] = name[i];
    return s;
  };
  auto h = make_study<TypeParam>();
  feed(*h, open_market());
  const auto& book = h->book();
  EXPECT_EQ(book.symbol(1), padded("ONE"));
  EXPECT_EQ(book.locate_of(padded("TWO")), std::uint16_t{2});
  EXPECT_EQ(book.symbol(3), std::nullopt);
  EXPECT_EQ(book.locate_of(padded("THREE")), std::nullopt);
  Stream s;
  s.directory(2, "THREE");
  feed(*h, s);
  EXPECT_EQ(book.locate_of(padded("THREE")), std::uint16_t{2});
  EXPECT_EQ(book.locate_of(padded("TWO")), std::nullopt);
}

// With the paged index, an add whose reference is at the cap, or needs a page when none is free,
// stops the run before it changes the book. The reference at the cap is refused while a page is
// free, so only the cap refuses it.
TEST(PagedIndex, AFullIndexStopsTheRunAndLeavesTheBooksWhole) {
  StudyConfig config = small_config();
  config.max_ref = 4096;
  for (const auto& [refused, pages] : {std::pair<std::uint64_t, std::uint32_t>{1100, 2},
                                       std::pair<std::uint64_t, std::uint32_t>{4096, 3}}) {
    config.index_pages = pages;
    auto h = std::make_unique<StudyOf<UseSortedPaged>>(config);
    Stream s = open_market();
    s.add(1, 1, 'B', 100, kP).add(1, 600, 'S', 100, kP + 100);  // pages 0 and 1
    feed(*h, s);
    Stream more;
    more.add(1, refused, 'B', 100, kP - 100);
    EXPECT_THROW(feed(*h, more), CapacityError) << refused;
    h->book().check_invariants();
    EXPECT_EQ(h->book().pool().live(), 2u) << refused;
    EXPECT_EQ(h->book().pool().peak(), 2u) << refused;
    EXPECT_EQ(h->book().added(), 2u) << refused;
    EXPECT_EQ(h->book().slot_of(refused), kNil) << refused;
    EXPECT_EQ(side_of(*h, 1, 'B').size(), 1u) << refused;
  }
}

// Not prefaulted, a book's index doubles as orders join (D051): after each doubling every order is
// found, a replace at the size that is full takes no more slots, and the books are those of the
// prefaulted index.
TEST(GrowingIndex, KeepsEveryOrderThroughItsDoublings) {
  constexpr std::uint32_t kFirst = OrderIndex::kFirstSlots;
  StudyConfig config = small_config();  // 32,768 slots for 16,384 orders
  auto fixed = std::make_unique<StudyOf<UseSorted>>(config);
  config.prefault = false;
  auto growing = std::make_unique<StudyOf<UseSorted>>(config);
  const auto both = [&](const Stream& s) {
    feed(*fixed, s);
    feed(*growing, s);
  };
  const OrderIndex& index = growing->book().index();
  both(open_market());
  std::uint64_t ref = 0, oldest = 1;
  for (std::uint32_t slots = kFirst; slots <= 4 * kFirst; slots *= 2) {
    Stream s;
    while (ref + 1 - oldest < slots / 2) {
      ++ref;
      s.add(1, ref, ref % 2 == 0 ? 'B' : 'S', 100, ref % 2 == 0 ? kP - 100 : kP + 100);
    }
    ref += 1;
    s.replace(1, oldest++, ref, 200, kP + 200);
    both(s);
    EXPECT_EQ(index.size(), slots / 2);
    EXPECT_EQ(index.slots(), slots) << "a replace adds no order";
    ref += 1;
    both(Stream().add(1, ref, 'B', 300, kP - 200));
    EXPECT_EQ(index.slots(), 2 * slots);
    growing->book().check_invariants();
    EXPECT_EQ(digest(growing->book()), digest(fixed->book()));
  }
  EXPECT_EQ(fixed->book().index().slots(), config.index_slots);
}

#ifdef __linux__
// While it lives, the process may map 1 MiB more than it has now: less than any table of the index.
class NoMoreMemory {
 public:
  NoMoreMemory() {
    std::uint64_t pages = 0;
    std::ifstream("/proc/self/statm") >> pages;
    getrlimit(RLIMIT_AS, &before_);
    rlimit limit = before_;
    limit.rlim_cur = pages * static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE)) + (1 << 20);
    setrlimit(RLIMIT_AS, &limit);
  }
  ~NoMoreMemory() { setrlimit(RLIMIT_AS, &before_); }
  NoMoreMemory(const NoMoreMemory&) = delete;
  NoMoreMemory& operator=(const NoMoreMemory&) = delete;
  NoMoreMemory(NoMoreMemory&&) = delete;
  NoMoreMemory& operator=(NoMoreMemory&&) = delete;

 private:
  rlimit before_{};
};

// An index that cannot get the memory for a larger table stops the message with nothing changed,
// and the book goes on: it takes the message again once there is memory.
TEST(GrowingIndex, WithoutMemoryToDoubleLeavesTheBooksWhole) {
  constexpr std::uint32_t kFirst = OrderIndex::kFirstSlots;
  StudyConfig config = small_config();
  config.prefault = false;
  auto h = std::make_unique<StudyOf<UseSorted>>(config);
  const auto& book = h->book();
  Stream s = open_market();
  for (std::uint64_t r = 1; r <= kFirst / 2; ++r) s.add(1, r, 'B', 100, kP);
  feed(*h, s);
  const std::uint64_t before = digest(book);
  constexpr std::uint64_t kNew = kFirst / 2 + 1;
  const Stream one_more = Stream().add(1, kNew, 'S', 100, kP + 100);
  {
    const NoMoreMemory limit;
    EXPECT_THROW(feed(*h, one_more), CapacityError);
    EXPECT_EQ(digest(book), before);
    EXPECT_EQ(book.pool().live(), kFirst / 2);
    EXPECT_EQ(book.added(), kFirst / 2);
    EXPECT_EQ(book.slot_of(kNew), kNil);
    EXPECT_EQ(book.index().slots(), kFirst);
    book.check_invariants();
    feed(*h, Stream().del(1, 1).replace(1, 2, 1, 50, kP));  // needs no larger table
    EXPECT_EQ(book.index().size(), kFirst / 2 - 1);
    feed(*h, Stream().add(1, 2, 'B', 100, kP));
    EXPECT_THROW(feed(*h, one_more), CapacityError);
  }
  feed(*h, one_more);
  EXPECT_NE(book.slot_of(kNew), kNil);
  EXPECT_EQ(book.index().slots(), 2 * kFirst);
  book.check_invariants();
}
#endif

#ifdef __linux__
// The same for each memory that the growing paged index takes: the table of a reference behind its
// end, a further chunk of pages, the open index of references from 2^32 on, and the first table and
// chunk anew, for a reset.
TEST(GrowingPagedIndex, WithoutMemoryLeavesTheBooksWhole) {
  constexpr std::uint64_t kPage = GrowingPagedOrderIndex::kPageRefs;
  constexpr std::uint64_t kFar = GrowingPagedOrderIndex::kFar;
  constexpr std::uint64_t kBehindTheTable = GrowingPagedOrderIndex::kFirstRanges * kPage;
  constexpr std::uint64_t kHalf = OrderIndex::kFirstSlots / 2;
  struct Case {
    const char* memory;
    std::uint64_t first, apart, orders, refused;
  };
  // 8,159 orders alone in their pages fill the first chunk, whose page 0 takes none.
  for (const Case& c : {Case{"table", 1, 1, 100, kBehindTheTable},
                        Case{"chunk", 5, kPage, 8'159, 5 + 8'159 * kPage},
                        Case{"open index", kFar, 1, kHalf, kFar + kHalf}}) {
    SCOPED_TRACE(c.memory);
    StudyConfig config = small_config();
    config.prefault = false;
    auto h = std::make_unique<StudyOf<UseSortedGrowing>>(config);
    const auto& book = h->book();
    Stream s = open_market();
    for (std::uint64_t k = 0; k < c.orders; ++k) s.add(1, c.first + k * c.apart, 'B', 100, kP);
    feed(*h, s);
    const std::uint64_t before = digest(book);
    const Stream one_more = Stream().add(1, c.refused, 'S', 100, kP + 100);
    {
      const NoMoreMemory limit;
      for (int again = 0; again < 2; ++again) {
        EXPECT_THROW(feed(*h, one_more), CapacityError);
        EXPECT_THROW(h->reset(), CapacityError);
        EXPECT_EQ(digest(book), before);
        EXPECT_EQ(book.pool().live(), c.orders);
        EXPECT_EQ(book.pool().peak(), c.orders);
        EXPECT_EQ(book.added(), c.orders);
        EXPECT_EQ(book.slot_of(c.refused), kNil);
        book.check_invariants();
      }
      // A delete and a replace that need no more memory go on.
      feed(*h, Stream().del(1, c.first).replace(1, c.first + c.apart, c.first, 50, kP));
      EXPECT_EQ(book.index().size(), c.orders - 1);
    }
    feed(*h, one_more);
    EXPECT_NE(book.slot_of(c.refused), kNil);
    book.check_invariants();
  }
}
#endif

// The level structures point at the book's arena, so a book can be neither moved nor copied.
TEST(BookOwnership, ABookCannotBeMovedOrCopied) {
  EXPECT_FALSE(std::is_move_constructible_v<Book<MapLevels>>);
  EXPECT_FALSE(std::is_move_constructible_v<Book<SortedLevels>>);
  EXPECT_FALSE(std::is_move_constructible_v<Book<ArrayLevels>>);
  EXPECT_FALSE(std::is_copy_constructible_v<Book<SortedLevels>>);
  EXPECT_FALSE(std::is_move_assignable_v<Book<SortedLevels>>);
}

// A stub quote far from the market places each side's window of 256 ticks first. As the market
// then climbs from 20.00 in steps of 0.10 and trades at each step, its levels must be in the
// window, and the stubs stay in the book outside it. The window moves when the best price leaves
// the middle half of the window: placed on the stub, moved to the market, then at 20.70 and 21.40.
TEST(ArrayWindow, FollowsTheMarketAwayFromAStubQuote) {
  StudyConfig config = small_config();
  config.window = 256;
  auto h = std::make_unique<StudyOf<UseArray>>(config);
  constexpr std::uint32_t kStubBid = 100, kStubAsk = 2'000'000'000;  // 0.0100 and 200,000.0000
  Stream s = open_market();
  s.add(1, 1, 'B', 100, kStubBid).add(1, 2, 'S', 100, kStubAsk);
  feed(*h, s);
  const auto& sides = h->book().sides(1);
  std::uint32_t bid = 0;
  std::uint64_t ref = 1;
  for (std::uint32_t step = 0; step <= 15; ++step) {
    bid = 200'000 + 1'000 * step;
    ref += 2;
    Stream m;
    if (step > 0) m.del(1, ref - 2).del(1, ref - 1);
    m.add(1, ref, 'B', 300, bid).add(1, ref + 1, 'S', 300, bid + 100);
    m.executed(1, ref, 100).executed(1, ref + 1, 100);
    feed(*h, m);
    EXPECT_TRUE(sides.bids.in_window(bid)) << "step " << step;
    EXPECT_TRUE(sides.asks.in_window(bid + 100)) << "step " << step;
  }
  EXPECT_FALSE(sides.bids.in_window(kStubBid));
  EXPECT_FALSE(sides.asks.in_window(kStubAsk));
  const auto bids = side_of(*h, 1, 'B');
  ASSERT_EQ(bids.size(), 2u);
  EXPECT_EQ(bids[0].first, (LevelRow{bid, 200, 1}));
  EXPECT_EQ(bids[0].second, (Q{{ref, 200}}));
  EXPECT_EQ(bids[1].first, (LevelRow{kStubBid, 100, 1}));
  const auto asks = side_of(*h, 1, 'S');
  ASSERT_EQ(asks.size(), 2u);
  EXPECT_EQ(asks[0].first, (LevelRow{bid + 100, 200, 1}));
  EXPECT_EQ(asks[1].first, (LevelRow{kStubAsk, 100, 1}));
  EXPECT_EQ(sides.bids.recentrings(), 4u);
  EXPECT_EQ(sides.asks.recentrings(), 4u);
  h->book().check_invariants();
}

}  // namespace
