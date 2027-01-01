#pragma once

// The order-level books of every symbol (SPEC.md sections 5 to 8). Everything is allocated in the
// constructor (D012), but for the larger tables of an order index that grows, with prefault false
// (D051). A listener, a template parameter called inline, sees every change; the default listener
// does nothing, so a program that needs no events pays for none.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "itchl3/arena.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/messages.hpp"
#include "itchl3/orders.hpp"

namespace itchl3 {

// A value the specification does not allow in a field the book depends on; the run stops.
class DataError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

class InvariantError : public std::logic_error {
 public:
  using std::logic_error::logic_error;
};

struct BookConfig {
  std::uint32_t orders = 8'388'608;  // D007: the correctness run's pool and index
  std::uint32_t index_slots = 16'777'216;
  std::size_t arena_bytes = std::size_t{512} << 20;
  LevelsConfig levels{};
  std::size_t arena_touch_bytes = 0;  // the arena's first bytes, touched in the constructor
  // PagedOrderIndex only: references from 0 to max_ref - 1, at most index_pages pages of them with
  // a live order at once (D026: 1 GiB, about twice the peak of the main file of 2019-12-30).
  std::uint64_t max_ref = std::uint64_t{1} << 32;
  std::uint32_t index_pages = 524'288;
  // Pool and index written whole in the constructor and huge pages asked for, so that no message
  // takes a page fault there (the benchmarks); false takes each page at its first use and starts
  // the open index small, doubling it as orders need it, up to index_slots, so memory follows the
  // file (Python and `itchl3 check`, D047, D051).
  bool prefault = true;
};

// One level of a side as a reader sees it.
struct LevelView {
  std::uint32_t price;   // four implied decimals
  std::uint64_t shares;  // the displayed shares of its orders
  std::uint32_t orders;
  bool operator==(const LevelView&) const = default;
};

// Why the book leaves a message unapplied, in the order the checks run (PROTOCOL.md 4.2, A1);
// kAccepted for a message it applies.
enum Refusal : std::uint8_t {
  kUnknownRef,
  kOtherLocate,
  kTooManyShares,
  kRefAlreadyLive,
  kAccepted
};

// The check for a message that names a live order (E, C, X, D, the original of U): slot is the
// index's answer for its reference, shares those it removes (nullptr for D and U).
inline Refusal check_named(const OrderPool& pool, std::uint32_t slot, std::uint16_t locate,
                           const std::uint32_t* shares) noexcept {
  if (slot == kNil) return kUnknownRef;
  if (pool[slot].locate != locate) return kOtherLocate;
  if (shares != nullptr && *shares > pool[slot].shares) return kTooManyShares;
  return kAccepted;
}

// The check for an order to be added (A, F, the new order of U): slot is the index's answer for its
// reference, which must not belong to a live order.
inline Refusal check_new(std::uint32_t slot) noexcept {
  return slot == kNil ? kAccepted : kRefAlreadyLive;
}

// The events of a book, each called with the book that calls it. A listener derives from NoListener
// and declares the events it needs. The events before a change (refused and the four "about to"
// events) see the book as it was and may throw, which stops the message with nothing changed. The
// events after a change (level_changed, level_removed, added) see the book whole again: queue,
// level, index, pool and counters all updated. They must be noexcept, which Book checks.
struct NoListener {
  // A message the book left unapplied, by its type and the reason.
  template <class B>
  void refused(const B&, char, Refusal) noexcept {}
  // An order added (A, F, the new order of U), at the tail of its level; after level_changed.
  template <class B>
  void added(const B&, std::uint32_t) noexcept {}
  // An execution (E or C) about to take shares from the order in the slot.
  template <class B, class M>
  void executing(const B&, const M&, std::uint32_t) noexcept {}
  // A cancel (X) about to take shares from the order in the slot.
  template <class B>
  void canceling(const B&, const OrderCancel&, std::uint32_t) noexcept {}
  // A delete (D) about to remove the order in the slot.
  template <class B>
  void deleting(const B&, const OrderDelete&, std::uint32_t) noexcept {}
  // A replace (U) about to remove the order in the slot; added() follows for the new order.
  template <class B>
  void replacing(const B&, const OrderReplace&, std::uint32_t) noexcept {}
  // A level whose shares or order count changed, or which was just created.
  template <class B>
  void level_changed(const B&, std::uint16_t, char, const Level&) noexcept {}
  // The last order of the level at this price left it, and the level is gone.
  template <class B>
  void level_removed(const B&, std::uint16_t, char, std::uint32_t) noexcept {}
};

// A listener that counts the messages the book left unapplied, by reason: counts[kUnknownRef] and
// so on, named in kNames as in `a1_failures` of the report of check. A book built from a file with
// gaps shows them here; `Book<SortedLevels, RefusalCounts>`, then `book.listener().counts`.
struct RefusalCounts : NoListener {
  static constexpr std::array<const char*, kAccepted> kNames = {
      "unknown_reference", "other_locate", "too_many_shares", "reference_already_live"};
  std::array<std::uint64_t, kAccepted> counts{};

  template <class B>
  void refused(const B&, char, Refusal why) noexcept {
    ++counts[why];
  }
};

// The order index: OrderIndex, open addressing, or PagedOrderIndex, direct and paged (D026), or
// GrowingPagedOrderIndex, paged and never prefaulted (D074).
template <class Index>
Index make_index(const BookConfig& config) {
  if constexpr (std::is_same_v<Index, PagedOrderIndex>) {
    return Index(config.max_ref, config.index_pages, config.prefault);
  } else if constexpr (std::is_same_v<Index, GrowingPagedOrderIndex>) {
    return Index(config.orders);
  } else {
    return Index(config.index_slots, config.prefault);
  }
}

template <template <class> class L, class Listener = NoListener, class Index = OrderIndex>
  requires PriceLevelsFamily<L>
class Book {
 public:
  using Bids = L<BidSide>;
  using Asks = L<AskSide>;
  // The two sides of one symbol's book.
  struct Sides {
    Bids bids;
    Asks asks;
  };

  explicit Book(const BookConfig& config, Listener listener = {});

  // Applies one message; the payload's length is checked against the length table (C1).
  void on_payload(std::uint64_t offset, Payload payload) {
    offset_ = offset;
    dispatch(payload, offset, *this);
  }
  // Applies one decoded message, read at this offset of the stream.
  template <class M>
  void apply(std::uint64_t offset, const M& m) {
    offset_ = offset;
    (*this)(m);
  }

  void operator()(const AddOrder& m) { add('A', m.h.locate, m.ref, m.side, m.shares, m.price); }
  void operator()(const AddOrderMpid& m) { add('F', m.h.locate, m.ref, m.side, m.shares, m.price); }
  void operator()(const OrderExecuted& m);
  void operator()(const OrderExecutedWithPrice& m);
  void operator()(const OrderCancel& m);
  void operator()(const OrderDelete& m);
  void operator()(const OrderReplace& m);
  void operator()(const StockDirectory& m);
  template <class M>
  void operator()(const M&) noexcept {}  // no effect on the book

  // The best level of a side ('B' or 'S'), or none if the side is empty.
  std::optional<LevelView> best(std::uint16_t locate, char side) const noexcept {
    const Level* l = best_level(locate, side);
    if (l == nullptr) return std::nullopt;
    return LevelView{l->price, l->total, l->count};
  }
  // Writes the best levels of a side into out, best first, as many as fit; returns how many.
  std::size_t depth(std::uint16_t locate, char side, std::span<LevelView> out) const {
    std::size_t n = 0;
    const auto take = [&](const Level& l) {
      if (n == out.size()) return false;
      out[n++] = {l.price, l.total, l.count};
      return n < out.size();
    };
    if (side == 'B') {
      books_[locate].bids.for_each(take);
    } else {
      books_[locate].asks.for_each(take);
    }
    return n;
  }
  // The symbol that the last Stock Directory message for this locate named, padded with spaces as
  // in the feed, or none.
  std::optional<Symbol> symbol(std::uint16_t locate) const noexcept {
    if (!announced_flag_[locate]) return std::nullopt;
    return symbols_[locate];
  }
  // The locate a symbol (padded with spaces to eight characters) was last announced under, or
  // none. Linear in the number of announced locates: for setting up, not for every message.
  std::optional<std::uint16_t> locate_of(const Symbol& symbol) const noexcept {
    for (auto it = announced_.rbegin(); it != announced_.rend(); ++it) {
      if (symbols_[*it] == symbol) return *it;
    }
    return std::nullopt;
  }

  const Sides& sides(std::uint16_t locate) const noexcept { return books_[locate]; }
  // The best level of a side ('B' or 'S'), or nullptr if the side is empty.
  const Level* best_level(std::uint16_t locate, char side) const noexcept {
    return side == 'B' ? books_[locate].bids.best() : books_[locate].asks.best();
  }
  const OrderPool& pool() const noexcept { return pool_; }
  const Index& index() const noexcept { return index_; }
  // The pool slot of the live order with this reference, or kNil.
  std::uint32_t slot_of(std::uint64_t ref) const noexcept { return index_.find(ref); }
  // Whether an order was ever added under this locate since the start or the last reset.
  bool seen(std::uint16_t locate) const noexcept { return seen_flag_[locate] != 0; }
  std::uint64_t added() const noexcept { return added_; }
  std::uint64_t removed() const noexcept { return removed_; }
  Listener& listener() noexcept { return listener_; }
  const Listener& listener() const noexcept { return listener_; }

  // SPEC.md section 8; throws InvariantError naming the first violation.
  void check_invariants() const;
  // Empties every book, keeping the memory; the listener is the caller's to reset.
  void reset();

 private:
  template <class F>
  void with_side(Sides& b, char side, F&& f) {
    if (side == 'B') {
      f(b.bids);
    } else {
      f(b.asks);
    }
  }
  using Probe = typename Index::Probe;
  // Where the index holds the live order a message names; its value is kNil after the listener has
  // been told why the message is refused.
  Probe lookup(char type, std::uint16_t locate, std::uint64_t ref, const std::uint32_t* shares);
  void add(char type, std::uint16_t locate, std::uint64_t ref, char side, std::uint32_t shares,
           std::uint32_t price);
  // at: find_slot's answer for ref, with no change to the index since.
  void insert_order(std::uint16_t locate, std::uint64_t ref, char side, std::uint32_t shares,
                    std::uint32_t price, Probe at);
  void reduce(Probe at, std::uint32_t shares);
  void remove(Probe at);
  template <class Levels>
  void unlink(Levels& levels, Level& level, Probe at);
  // The level of a live order, which exists.
  template <class Levels>
  static Level& level_of(Levels& levels, const Order& o) {
    Level* level = levels.find(o.price);
    if (level == nullptr) [[unlikely]]
      throw InvariantError("live order " + std::to_string(o.ref) + " has no level");
    return *level;
  }
  void mark_seen(std::uint16_t locate) {
    if (!seen_flag_[locate]) {
      seen_flag_[locate] = 1;
      seen_.push_back(locate);  // reserved for every locate in the constructor
    }
  }

  [[no_unique_address]] Listener listener_;
  Arena arena_;
  OrderPool pool_;
  Index index_;
  std::vector<Sides> books_;
  std::vector<std::uint8_t> seen_flag_;
  std::vector<std::uint16_t> seen_;
  std::vector<Symbol> symbols_;  // by locate, from Stock Directory messages
  std::vector<std::uint8_t> announced_flag_;
  std::vector<std::uint16_t> announced_;  // locates in the order first announced
  std::uint64_t added_ = 0, removed_ = 0;
  std::uint64_t offset_ = 0;
};

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
Book<L, Listener, Index>::Book(const BookConfig& config, Listener listener)
    : listener_(std::move(listener)),
      arena_(config.arena_bytes, config.arena_touch_bytes, config.prefault),
      pool_(config.orders, config.prefault),
      index_(make_index<Index>(config)),
      seen_flag_(kLocates),
      symbols_(kLocates),
      announced_flag_(kLocates) {
  static_assert(noexcept(listener_.added(*this, std::uint32_t{})),
                "a listener's added() must be noexcept");
  static_assert(noexcept(listener_.level_changed(*this, std::uint16_t{}, char{},
                                                 std::declval<const Level&>())),
                "a listener's level_changed() must be noexcept");
  static_assert(noexcept(listener_.level_removed(*this, std::uint16_t{}, char{}, std::uint32_t{})),
                "a listener's level_removed() must be noexcept");
  books_.reserve(kLocates);
  for (std::size_t i = 0; i < kLocates; ++i) {
    books_.push_back(Sides{Bids(arena_, config.levels), Asks(arena_, config.levels)});
  }
  seen_.reserve(kLocates);
  announced_.reserve(kLocates);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::operator()(const StockDirectory& m) {
  symbols_[m.h.locate] = m.stock;
  if (!announced_flag_[m.h.locate]) {
    announced_flag_[m.h.locate] = 1;
    announced_.push_back(m.h.locate);  // reserved for every locate in the constructor
  }
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
typename Index::Probe Book<L, Listener, Index>::lookup(char type, std::uint16_t locate,
                                                       std::uint64_t ref,
                                                       const std::uint32_t* shares) {
  const Probe at = index_.find_slot(ref);
  const Refusal why = check_named(pool_, at.value, locate, shares);
  if (why == kAccepted) return at;
  listener_.refused(*this, type, why);
  Probe refused = at;
  refused.value = kNil;
  return refused;
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::add(char type, std::uint16_t locate, std::uint64_t ref, char side,
                                   std::uint32_t shares, std::uint32_t price) {
  const Probe at = index_.find_slot(ref);
  if (check_new(at.value) != kAccepted) {
    listener_.refused(*this, type, kRefAlreadyLive);
    return;
  }
  if (side != 'B' && side != 'S') {
    throw DataError("order " + std::to_string(ref) + " at offset " + std::to_string(offset_) +
                    " has Buy/Sell Indicator byte " +
                    std::to_string(static_cast<unsigned>(static_cast<unsigned char>(side))) +
                    ", expected 'B' or 'S'");
  }
  insert_order(locate, ref, side, shares, price, at);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::insert_order(std::uint16_t locate, std::uint64_t ref, char side,
                                            std::uint32_t shares, std::uint32_t price, Probe at) {
  // Each step that can run out of capacity comes before any change, so a CapacityError leaves every
  // live order in its queue. A U whose new order does not fit has already removed the original;
  // the run stops there either way.
  mark_seen(locate);
  at = index_.ensure_room(at, ref);
  const std::uint32_t peak = pool_.peak();
  const std::uint32_t slot = pool_.allocate();
  Order& o = pool_[slot];
  o = {ref, price, shares, kNil, kNil, locate, side};
  Level* level = nullptr;
  with_side(books_[locate], side, [&](auto& levels) {
    level = levels.find(price);
    if (level == nullptr) {
      try {
        level = &levels.insert(price);
      } catch (const CapacityError&) {
        pool_.release(slot);
        pool_.restore_peak(peak);
        throw;
      }
    }
    index_.insert_at(at, ref, slot);
    o.prev = level->tail;  // a new order joins the tail of its queue
    if (level->tail != kNil) {
      pool_[level->tail].next = slot;
    } else {
      level->head = slot;
    }
    level->tail = slot;
    ++level->count;
    level->total += shares;
  });
  ++added_;
  listener_.level_changed(*this, locate, side, *level);
  listener_.added(*this, slot);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
template <class Levels>
void Book<L, Listener, Index>::unlink(Levels& levels, Level& level, Probe at) {
  const std::uint32_t slot = at.value;
  const Order& o = pool_[slot];
  const std::uint16_t locate = o.locate;
  const char side = o.side;
  const std::uint32_t price = o.price;
  if (o.prev != kNil) {
    pool_[o.prev].next = o.next;
  } else {
    level.head = o.next;
  }
  if (o.next != kNil) {
    pool_[o.next].prev = o.prev;
  } else {
    level.tail = o.prev;
  }
  const bool emptied = --level.count == 0;
  if (emptied) levels.erase(level);  // level is gone after this
  index_.erase_at(at);
  pool_.release(slot);  // o is free after this
  ++removed_;
  if (emptied) {
    listener_.level_removed(*this, locate, side, price);
  } else {
    listener_.level_changed(*this, locate, side, level);
  }
}

// Removes shares from an order that keeps its place, and the order once none are left.
template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::reduce(Probe at, std::uint32_t shares) {
  Order& o = pool_[at.value];
  with_side(books_[o.locate], o.side, [&](auto& levels) {
    Level& level = level_of(levels, o);
    level.total -= shares;
    o.shares -= shares;
    if (o.shares == 0) {
      unlink(levels, level, at);
    } else {
      listener_.level_changed(*this, o.locate, o.side, level);
    }
  });
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::remove(Probe at) {
  Order& o = pool_[at.value];
  with_side(books_[o.locate], o.side, [&](auto& levels) {
    Level& level = level_of(levels, o);
    level.total -= o.shares;
    unlink(levels, level, at);
  });
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::operator()(const OrderExecuted& m) {
  const Probe at = lookup('E', m.h.locate, m.ref, &m.shares);
  if (at.value == kNil) return;
  listener_.executing(*this, m, at.value);
  reduce(at, m.shares);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::operator()(const OrderExecutedWithPrice& m) {
  const Probe at = lookup('C', m.h.locate, m.ref, &m.shares);
  if (at.value == kNil) return;
  listener_.executing(*this, m, at.value);
  reduce(at, m.shares);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::operator()(const OrderCancel& m) {
  const Probe at = lookup('X', m.h.locate, m.ref, &m.shares);
  if (at.value == kNil) return;
  listener_.canceling(*this, m, at.value);
  reduce(at, m.shares);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::operator()(const OrderDelete& m) {
  const Probe at = lookup('D', m.h.locate, m.ref, nullptr);
  if (at.value == kNil) return;
  listener_.deleting(*this, m, at.value);
  remove(at);
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::operator()(const OrderReplace& m) {
  const Probe at = lookup('U', m.h.locate, m.old_ref, nullptr);
  if (at.value == kNil) return;
  if (check_new(index_.find(m.new_ref)) != kAccepted) {
    listener_.refused(*this, 'U', kRefAlreadyLive);  // the original stays; no new order
    return;
  }
  listener_.replacing(*this, m, at.value);
  const Order o = pool_[at.value];
  remove(at);
  // Erasing the original can empty a slot in the new reference's probe run, ahead of where its
  // first probe ended, so the new reference is probed again.
  insert_order(o.locate, m.new_ref, o.side, m.shares, m.price, index_.find_slot(m.new_ref));
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::check_invariants() const {
  std::uint64_t orders = 0;
  const auto fail = [](std::uint16_t locate, char side, std::uint32_t price, const char* what) {
    throw InvariantError("book " + std::to_string(locate) + " side " + side + " price " +
                         std::to_string(price) + ": " + what);
  };
  for (const std::uint16_t locate : seen_) {
    const auto check_side = [&](const auto& levels, char side) {
      std::size_t levels_seen = 0;
      std::uint32_t last_price = 0;
      levels.for_each([&](const Level& level) {
        // Strictly from the best price to the worst: one level per price, best() first.
        if (levels_seen == 0 && levels.best() != &level) {
          fail(locate, side, level.price, "best() is not the first level");
        }
        if (levels_seen > 0 &&
            (side == 'B' ? level.price >= last_price : level.price <= last_price)) {
          fail(locate, side, level.price, "levels out of order or repeated");
        }
        last_price = level.price;
        ++levels_seen;
        if (level.count == 0) fail(locate, side, level.price, "empty level");
        std::uint32_t n = 0, prev = kNil;
        std::uint64_t total = 0;
        for (std::uint32_t s = level.head; s != kNil; s = pool_[s].next) {
          const Order& o = pool_[s];
          if (o.locate != locate || o.side != side || o.price != level.price) {
            fail(locate, side, level.price, "order in the wrong queue");
          }
          if (o.prev != prev) fail(locate, side, level.price, "broken queue link");
          if (index_.find(o.ref) != s) fail(locate, side, level.price, "order not in the index");
          if (++n > level.count) fail(locate, side, level.price, "queue longer than its count");
          total += o.shares;
          prev = s;
        }
        if (n != level.count) fail(locate, side, level.price, "queue shorter than its count");
        if (prev != level.tail) fail(locate, side, level.price, "tail is not the last order");
        if (total != level.total) fail(locate, side, level.price, "total differs from the sum");
        orders += n;
        return true;
      });
      if (levels_seen != levels.size()) fail(locate, side, 0, "level count differs");
    };
    check_side(books_[locate].bids, 'B');
    check_side(books_[locate].asks, 'S');
  }
  if (orders != pool_.live() || orders != index_.size() || orders != added_ - removed_) {
    throw InvariantError("live orders: " + std::to_string(orders) + " in queues, " +
                         std::to_string(pool_.live()) + " in the pool, " +
                         std::to_string(index_.size()) + " in the index, " +
                         std::to_string(added_ - removed_) + " added minus removed");
  }
}

template <template <class> class L, class Listener, class Index>
  requires PriceLevelsFamily<L>
void Book<L, Listener, Index>::reset() {
  index_.clear();  // first, since a growing paged index maps memory for it and may find none
  for (const std::uint16_t locate : seen_) {
    books_[locate].bids.clear();
    books_[locate].asks.clear();
    seen_flag_[locate] = 0;
  }
  seen_.clear();
  for (const std::uint16_t locate : announced_) announced_flag_[locate] = 0;
  announced_.clear();
  arena_.reset();
  pool_.reset();
  added_ = removed_ = 0;
}

}  // namespace itchl3
