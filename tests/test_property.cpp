// Property test (SPEC.md section 11): random valid and invalid message flows, checked after each
// of the first 2,000 messages and every tenth after, against a plain model (a map of orders), with
// the invariants of SPEC.md section 8 and the A2 and A3 counts, on all three level structures with
// each order index; and
// no allocation after start over a synthetic day (D012).
#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <random>
#include <tuple>
#include <type_traits>

#include "alloc_counter.hpp"
#include "book_helpers.hpp"
#include "itchl3/check.hpp"
#include "itchl3/completeness.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

struct ModelOrder {
  std::uint16_t locate;
  char side;
  std::uint32_t price;
  std::uint32_t shares;
  std::uint64_t seq;  // arrival: A, F and U give a new one; E, C and X keep it
};

// The model's view of one side, in the form side_of() returns.
std::vector<std::pair<LevelRow, std::vector<QueueRow>>> model_side(
    const std::map<std::uint64_t, ModelOrder>& orders, std::uint16_t locate, char side) {
  std::map<std::uint32_t, std::vector<std::pair<std::uint64_t, QueueRow>>> by_price;
  for (const auto& [ref, o] : orders) {
    if (o.locate == locate && o.side == side) by_price[o.price].push_back({o.seq, {ref, o.shares}});
  }
  std::vector<std::pair<LevelRow, std::vector<QueueRow>>> out;
  for (auto& [price, entries] : by_price) {
    std::sort(entries.begin(), entries.end());
    std::uint64_t total = 0;
    std::vector<QueueRow> q;
    for (const auto& [seq, row] : entries) {
      total += row.second;
      q.push_back(row);
    }
    out.emplace_back(LevelRow{price, total, static_cast<std::uint32_t>(q.size())}, q);
  }
  if (side == 'B') std::reverse(out.begin(), out.end());
  return out;
}

class Flow {
 public:
  // first_ref is the reference of the first order; each new one takes the next.
  explicit Flow(std::uint64_t seed, std::uint64_t first_ref = 1)
      : rng_(seed), next_ref_(first_ref) {}

  // The next message as one frame, applied to the model.
  Stream next() {
    Stream s;
    const std::uint32_t roll = pick(100);
    const bool have = !orders_.empty();
    if (!have || roll < 35 || (orders_.size() < 50 && roll < 60)) {
      const std::uint64_t ref = next_ref_++;
      const auto locate = static_cast<std::uint16_t>(1 + pick(3));
      const char side = pick(2) ? 'B' : 'S';
      const std::uint32_t price = random_price();
      const std::uint32_t shares = 1 + pick(500);
      if (pick(2)) {
        s.add(locate, ref, side, shares, price);
      } else {
        s.add_mpid(locate, ref, side, shares, price);
      }
      orders_[ref] = {locate, side, price, shares, seq_++};
      return s;
    }
    if (roll < 42) return invalid();
    auto it = orders_.begin();
    std::advance(it, pick(static_cast<std::uint32_t>(orders_.size())));
    const std::uint64_t ref = it->first;
    ModelOrder& o = it->second;
    if (roll < 60) {
      const std::uint32_t n = 1 + pick(o.shares);
      s.executed(o.locate, ref, n);
      count_execution(o);
      reduce(it, n);
    } else if (roll < 68) {
      const std::uint32_t n = 1 + pick(o.shares);
      const char printable = pick(2) ? 'Y' : 'N';
      s.executed_with_price(o.locate, ref, n, printable, random_price());
      reduce(it, n);
    } else if (roll < 78) {
      const std::uint32_t n = 1 + pick(o.shares);
      s.cancel(o.locate, ref, n);
      reduce(it, n);
    } else if (roll < 88) {
      s.del(o.locate, ref);
      orders_.erase(it);
    } else {
      const std::uint64_t new_ref = next_ref_++;
      const std::uint32_t price = pick(3) ? o.price : random_price();
      const std::uint32_t shares = 1 + pick(500);
      s.replace(o.locate, ref, new_ref, shares, price);
      const ModelOrder replaced{o.locate, o.side, price, shares, seq_++};
      orders_.erase(it);
      orders_[new_ref] = replaced;
    }
    return s;
  }

  std::uint64_t invalid_messages = 0;
  // E messages that pass A1, those at the best price of their side (A2), and of those the ones at
  // the head of their queue (A3), worked out from the model before the message is applied.
  std::uint64_t executed = 0, at_best = 0, at_head = 0;
  const std::map<std::uint64_t, ModelOrder>& orders() const { return orders_; }

 private:
  std::uint32_t pick(std::uint32_t n) { return static_cast<std::uint32_t>(rng_() % n); }

  // Whole cents around 15.00, sub-dollar prices, and prices with no tick.
  std::uint32_t random_price() {
    switch (pick(4)) {
      case 0:
        return 150'000 + 100 * pick(60) - 3'000;
      case 1:
        return 9'950 + pick(100);
      case 2:
        return 150'000 + pick(3'000);
      default:
        return 150'000 + 100 * pick(5);
    }
  }

  void count_execution(const ModelOrder& o) {
    ++executed;
    bool best = true, head = true;
    for (const auto& entry : orders_) {
      const ModelOrder& x = entry.second;
      if (x.locate != o.locate || x.side != o.side) continue;
      if (o.side == 'B' ? x.price > o.price : x.price < o.price) best = false;
      if (x.price == o.price && x.seq < o.seq) head = false;
    }
    if (best) {
      ++at_best;
      if (head) ++at_head;
    }
  }

  void reduce(std::map<std::uint64_t, ModelOrder>::iterator it, std::uint32_t n) {
    it->second.shares -= n;
    if (it->second.shares == 0) orders_.erase(it);
  }

  // A message that fails A1 and must leave the books unchanged.
  Stream invalid() {
    Stream s;
    ++invalid_messages;
    const auto& [ref, o] = *orders_.begin();
    switch (pick(5)) {
      case 0:
        s.executed(o.locate, next_ref_ + 1'000'000, 1);
        break;  // unknown reference
      case 1:
        s.cancel(o.locate == 1 ? 2 : 1, ref, 1);
        break;  // other locate
      case 2:
        s.executed(o.locate, ref, o.shares + 1);
        break;  // too many shares
      case 3:
        s.add(o.locate, ref, 'B', 1, 150'000);
        break;  // reference already live
      default:
        s.replace(o.locate, ref, ref, 1, 150'000);
        break;  // new reference is live
    }
    return s;
  }

  std::mt19937_64 rng_;
  std::map<std::uint64_t, ModelOrder> orders_;
  std::uint64_t next_ref_;
  std::uint64_t seq_ = 0;
};

template <class T>
class Property : public ::testing::Test {};
TYPED_TEST_SUITE(Property, Structures);

TYPED_TEST(Property, BooksMatchAPlainModel) {
  auto h = make_study<TypeParam>();
  Flow flow(2026);
  for (int step = 0; step < 20'000; ++step) {
    feed(*h, flow.next());
    if (step < 2'000 || step % 10 == 0) {  // every message at first, then every tenth
      h->book().check_invariants();
      for (std::uint16_t locate = 1; locate <= 3; ++locate) {
        for (const char side : {'B', 'S'}) {
          ASSERT_EQ(side_of(*h, locate, side), model_side(flow.orders(), locate, side))
              << "step " << step << " locate " << locate << " side " << side;
        }
      }
    }
  }
  std::uint64_t a1_failures = 0;
  for (const auto& kinds : h->counts().a1) {
    for (const std::uint64_t n : kinds) a1_failures += n;
  }
  EXPECT_EQ(a1_failures, flow.invalid_messages);
  std::uint64_t executed = 0, a2_pass = 0;
  for (const SymbolRa& r : h->counts().ra) {
    executed += r.executed;
    a2_pass += r.a2_pass;
  }
  EXPECT_EQ(executed, flow.executed);
  EXPECT_EQ(a2_pass, flow.at_best);
  EXPECT_EQ(h->counts().a3_head, flow.at_head);
  EXPECT_GT(flow.executed, flow.at_best);  // both outcomes occur
  EXPECT_EQ(h->book().pool().live(), flow.orders().size());
}

// Records the book's events: level changes replayed into a map of levels, and counts of the rest.
// At each event after a change it also checks that the book is whole, by its invariants. The map
// may throw only bad_alloc, which ends the test.
struct Recorder : NoListener {
  using Key = std::tuple<std::uint16_t, char, std::uint32_t>;     // locate, side, price
  std::map<Key, std::pair<std::uint64_t, std::uint32_t>> levels;  // total, count
  std::uint64_t refusals = 0, adds = 0, executions = 0, executions_with_price = 0, cancels = 0,
                deletes = 0, replaces = 0, mid_change = 0;

  template <class B>
  void whole(const B& b) noexcept {
    try {
      b.check_invariants();
    } catch (const InvariantError&) {
      ++mid_change;
    }
  }

  template <class B>
  void refused(const B&, char, Refusal) {
    ++refusals;
  }
  template <class B>
  void added(const B& b, std::uint32_t) noexcept {
    ++adds;
    whole(b);
  }
  template <class B, class M>
  void executing(const B&, const M&, std::uint32_t) {
    ++(std::is_same_v<M, OrderExecuted> ? executions : executions_with_price);
  }
  template <class B>
  void canceling(const B&, const OrderCancel&, std::uint32_t) {
    ++cancels;
  }
  template <class B>
  void deleting(const B&, const OrderDelete&, std::uint32_t) {
    ++deletes;
  }
  template <class B>
  void replacing(const B&, const OrderReplace&, std::uint32_t) {
    ++replaces;
  }
  template <class B>
  void level_changed(const B& b, std::uint16_t locate, char side, const Level& l) noexcept {
    levels[{locate, side, l.price}] = {l.total, l.count};
    whole(b);
  }
  template <class B>
  void level_removed(const B& b, std::uint16_t locate, char side, std::uint32_t price) noexcept {
    levels.erase({locate, side, price});
    whole(b);
  }
};

// A book with a listener and no study: its events, replayed, give its levels after every message,
// every message the flow made invalid is refused, and every event after a change sees the book
// whole.
TYPED_TEST(Property, ListenerEventsReproduceTheLevels) {
  using B = Book<TypeParam::template L, Recorder, typename TypeParam::Index>;
  auto book = std::make_unique<B>(small_config().book());
  Flow flow(7);
  for (int step = 0; step < 5'000; ++step) {
    feed(*book, flow.next());
    std::map<Recorder::Key, std::pair<std::uint64_t, std::uint32_t>> levels;
    for (std::uint16_t locate = 1; locate <= 3; ++locate) {
      const auto collect = [&](const auto& side_levels, char side) {
        side_levels.for_each([&](const Level& l) {
          levels[{locate, side, l.price}] = {l.total, l.count};
          return true;
        });
      };
      collect(book->sides(locate).bids, 'B');
      collect(book->sides(locate).asks, 'S');
    }
    ASSERT_EQ(book->listener().levels, levels) << "step " << step;
  }
  const Recorder& r = book->listener();
  EXPECT_EQ(r.refusals, flow.invalid_messages);
  EXPECT_EQ(r.adds, book->added());
  EXPECT_EQ(r.executions, flow.executed);
  EXPECT_GT(r.executions_with_price, 0u);
  EXPECT_GT(r.cancels, 0u);
  EXPECT_GT(r.deletes, 0u);
  EXPECT_GT(r.replaces, 0u);
  EXPECT_EQ(r.mid_change, 0u);
}

TEST(Property, TheThreeStructuresAndThreeIndexesGiveTheSameDigests) {
  auto map = make_study<UseMap>();
  auto sorted = make_study<UseSorted>();
  auto array = make_study<UseArray>();
  auto map_paged = make_study<UseMapPaged>();
  auto sorted_paged = make_study<UseSortedPaged>();
  auto array_paged = make_study<UseArrayPaged>();
  auto sorted_growing = make_study<UseSortedGrowing>();
  Flow flow(99);
  for (int step = 0; step < 5'000; ++step) {
    const Stream s = flow.next();
    feed(*map, s);
    feed(*sorted, s);
    feed(*array, s);
    feed(*map_paged, s);
    feed(*sorted_paged, s);
    feed(*array_paged, s);
    feed(*sorted_growing, s);
    if (step % 100 == 0) {
      const std::uint64_t d = digest(map->book());
      ASSERT_EQ(d, digest(sorted->book())) << step;
      ASSERT_EQ(d, digest(array->book())) << step;
      ASSERT_EQ(d, digest(map_paged->book())) << step;
      ASSERT_EQ(d, digest(sorted_paged->book())) << step;
      ASSERT_EQ(d, digest(array_paged->book())) << step;
      ASSERT_EQ(d, digest(sorted_growing->book())) << step;
    }
  }
  sorted_paged->book().check_invariants();
}

// The references of the flow pass from the growing paged index's table to its open index at 2^32.
// Orders live on both sides, and a replace takes its order from one to the other.
TEST(Property, TheGrowingIndexGivesTheOpenOnesBooksAcross32Bits) {
  auto open = make_study<UseSorted>();
  auto growing = make_study<UseSortedGrowing>();
  constexpr std::uint64_t kFar = GrowingPagedOrderIndex::kFar;
  Flow flow(32, kFar - 2'000);
  int both_sides = 0;
  for (int step = 0; step < 10'000; ++step) {
    const Stream s = flow.next();
    feed(*open, s);
    feed(*growing, s);
    const auto& orders = flow.orders();
    if (!orders.empty() && orders.begin()->first < kFar && orders.rbegin()->first >= kFar) {
      ++both_sides;
      ASSERT_EQ(digest(open->book()), digest(growing->book())) << step;
      growing->book().check_invariants();
    }
  }
  EXPECT_GT(both_sides, 100);
  EXPECT_EQ(digest(open->book()), digest(growing->book()));
  EXPECT_EQ(open->counts().a1, growing->counts().a1);
}

template <class T>
class NoAllocation : public ::testing::Test {};
TYPED_TEST_SUITE(NoAllocation, Structures);

TYPED_TEST(NoAllocation, ASyntheticDayAllocatesNothingAfterStart) {
  Flow flow(5);
  Stream body;
  for (int step = 0; step < 20'000; ++step) {
    const Stream s = flow.next();
    body.bytes.insert(body.bytes.end(), s.bytes.begin(), s.bytes.end());
  }
  const Stream day = Stream::session(body, 3);
  // Everything a run allocates at start: handler, checks, frame buffer.
  auto h = make_study<TypeParam>();
  Completeness completeness;
  MemorySource src(day.bytes.data(), day.bytes.size());
  FrameReader<MemorySource> frames(src, 1 << 12);
  const std::uint64_t before = allocation_count();
  const auto none = [](const auto&, const Completeness&, const auto&) {};
  while (frames.next_block(
      [&](std::uint64_t off, Payload p) { read_frame(completeness, *h, off, p, none); })) {
  }
  EXPECT_EQ(allocation_count(), before);
  EXPECT_GT(h->book().added(), 5'000u);  // the day is not trivial
  EXPECT_EQ(h->digest_count, 6u);
}

}  // namespace
