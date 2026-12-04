#pragma once

// The order-level books of every symbol (SPEC.md sections 5 to 8) and the counters of R-a
// (PROTOCOL.md section 4). One handler per run; everything is allocated in the constructor (D012).

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "itchl3/arena.hpp"
#include "itchl3/completeness.hpp"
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

struct HandlerConfig {
  std::uint32_t orders = 8'388'608;  // D007: the correctness run's pool and index
  std::uint32_t index_slots = 16'777'216;
  std::size_t arena_bytes = std::size_t{512} << 20;
  std::uint32_t window = 256;  // ArrayLevels only
  char market = 'Q';           // the file's own market code in Operational Halt messages
  bool check_invariants_at_events = true;
};

// A1 kinds in the order PROTOCOL.md 4.2 checks them; kA1Pass for a message that passes.
enum A1Kind : std::uint8_t { kUnknownRef, kOtherLocate, kTooManyShares, kRefAlreadyLive, kA1Pass };

// A1 for a message that names a live order (E, C, X, D, the original of U): slot is the index's
// answer for its reference, shares those it removes (nullptr for D and U). The handler and the
// distance recorder share it.
inline A1Kind a1_named(const OrderPool& pool, std::uint32_t slot, std::uint16_t locate,
                       const std::uint32_t* shares) noexcept {
  if (slot == kNil) return kUnknownRef;
  if (pool[slot].locate != locate) return kOtherLocate;
  if (shares != nullptr && *shares > pool[slot].shares) return kTooManyShares;
  return kA1Pass;
}

// A1 for an order to be added (A, F, the new order of U): slot is the index's answer for its
// reference, which must not belong to a live order.
inline A1Kind a1_new(std::uint32_t slot) noexcept {
  return slot == kNil ? kA1Pass : kRefAlreadyLive;
}

// R-a by symbol, for Order Executed messages that pass A1 (PROTOCOL.md 4.3).
struct SymbolRa {
  std::uint64_t executed = 0;  // E messages that pass A1
  std::uint64_t a2_pass = 0;   // of those, the order was at the best price of its side
  std::uint64_t k1 = 0;        // A2 failures outside Market Hours
  std::uint64_t k2 = 0;        // ... the symbol not trading
  std::uint64_t crossed = 0;   // ... this book crossed or locked: K3 if R-b's references agree
  std::uint64_t k4 = 0;        // ... none of the above
};

struct EventDigest {
  char event;
  std::uint64_t digest;
};

template <template <class> class L>
  requires PriceLevelsFamily<L>
class Handler {
 public:
  using Bids = L<BidSide>;
  using Asks = L<AskSide>;
  struct Book {
    Bids bids;
    Asks asks;
  };

  explicit Handler(const HandlerConfig& config);

  // Applies one message; the payload's length was checked against the length table (C1).
  void on_payload(std::uint64_t offset, const std::uint8_t* payload, std::size_t len) {
    offset_ = offset;
    dispatch(payload, len, offset, *this);
  }

  void operator()(const SystemEvent& m);
  void operator()(const StockTradingAction& m);
  void operator()(const OperationalHalt& m);
  void operator()(const AddOrder& m) {
    add(m.h, kTypeIndex['A'], m.ref, m.side, m.shares, m.price);
  }
  void operator()(const AddOrderMpid& m) {
    add(m.h, kTypeIndex['F'], m.ref, m.side, m.shares, m.price);
  }
  void operator()(const OrderExecuted& m);
  void operator()(const OrderExecutedWithPrice& m);
  void operator()(const OrderCancel& m);
  void operator()(const OrderDelete& m);
  void operator()(const OrderReplace& m);
  template <class M>
  void operator()(const M&) noexcept {}  // counted by Completeness; no effect on the book

  // SPEC.md section 8; throws InvariantError naming the first violation.
  void check_invariants() const;
  // A hash of every book: levels from the best price, each with its queue of orders.
  std::uint64_t digest() const;
  // Empties the books and counters, keeping the memory (for the fuzz target).
  void reset();

  const Book& book(std::uint16_t locate) const noexcept { return books_[locate]; }
  const OrderPool& pool() const noexcept { return pool_; }
  // The pool slot of the live order with this reference, or kNil.
  std::uint32_t slot_of(std::uint64_t ref) const noexcept { return index_.find(ref); }

  // Results (PROTOCOL.md 4.5).
  std::array<std::array<std::uint64_t, 4>, 22> a1{};       // by message type and A1Kind
  std::vector<SymbolRa> ra;                                // by locate
  std::array<std::array<std::uint64_t, 2>, 2> c_counts{};  // C passing A1: [printable 'Y'][at best]
  std::uint64_t a3_head = 0;  // E passing A2 whose order was at the head of its queue
  std::uint64_t added = 0, removed = 0;
  std::uint64_t zero_share_orders = 0;  // A, F or U with 0 shares: kept live, as SPEC.md 7 says
                                        // nothing else about them; reported
  std::array<EventDigest, 32> digests{};
  std::size_t digest_count = 0;

 private:
  template <class F>
  void with_side(Book& b, char side, F&& f) {
    if (side == 'B') {
      f(b.bids);
    } else {
      f(b.asks);
    }
  }
  std::uint32_t lookup(std::size_t type, const Header& h, std::uint64_t ref,
                       const std::uint32_t* shares);
  void add(const Header& h, std::size_t type, std::uint64_t ref, char side, std::uint32_t shares,
           std::uint32_t price);
  void insert_order(std::uint16_t locate, std::uint64_t ref, char side, std::uint32_t shares,
                    std::uint32_t price);
  void reduce(std::uint32_t slot, std::uint32_t shares);
  void remove(std::uint32_t slot);
  template <class Levels>
  void unlink(Levels& levels, Level& level, std::uint32_t slot);
  // The best level of the side of a live order, which has one.
  const Level& best_of(const Order& o) const {
    const Level* best = o.side == 'B' ? books_[o.locate].bids.best() : books_[o.locate].asks.best();
    if (best == nullptr) [[unlikely]]
      throw InvariantError("live order " + std::to_string(o.ref) + " has an empty side");
    return *best;
  }
  // The level of a live order, which exists.
  template <class Levels>
  static Level& level_of(Levels& levels, const Order& o) {
    Level* level = levels.find(o.price);
    if (level == nullptr) [[unlikely]]
      throw InvariantError("live order " + std::to_string(o.ref) + " has no level");
    return *level;
  }
  bool trading(std::uint16_t locate) const noexcept {
    return trading_state_[locate] == 'T' && (halt_[locate] == 0 || halt_[locate] == 'T');
  }
  bool crossed(std::uint16_t locate) const noexcept {
    const Level* bid = books_[locate].bids.best();
    const Level* ask = books_[locate].asks.best();
    return bid != nullptr && ask != nullptr && bid->price >= ask->price;
  }
  void touch(std::uint16_t locate) {
    if (!touched_flag_[locate]) {
      touched_flag_[locate] = 1;
      touched_.push_back(locate);  // reserved for every locate in the constructor
    }
  }

  HandlerConfig config_;
  Arena arena_;
  OrderPool pool_;
  OrderIndex index_;
  std::vector<Book> books_;
  std::vector<char> trading_state_;  // last Stock Trading Action state, 0 before the first
  std::vector<char> halt_;           // last Operational Halt action on this market, 0 if none
  std::vector<std::uint8_t> touched_flag_;
  std::vector<std::uint16_t> touched_;
  bool market_open_ = false;    // System Event Q seen
  bool market_closed_ = false;  // System Event M seen
  std::uint64_t offset_ = 0;
};

template <template <class> class L>
  requires PriceLevelsFamily<L>
Handler<L>::Handler(const HandlerConfig& config)
    : ra(kLocates),
      config_(config),
      arena_(config.arena_bytes),
      pool_(config.orders),
      index_(config.index_slots),
      trading_state_(kLocates),
      halt_(kLocates),
      touched_flag_(kLocates) {
  books_.reserve(kLocates);
  const LevelsConfig levels{config.window};
  for (std::size_t i = 0; i < kLocates; ++i) {
    books_.push_back(Book{Bids(arena_, levels), Asks(arena_, levels)});
  }
  touched_.reserve(kLocates);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const SystemEvent& m) {
  if (m.event_code == 'Q') market_open_ = true;
  if (m.event_code == 'M') market_closed_ = true;
  if (config_.check_invariants_at_events) check_invariants();
  if (digest_count < digests.size()) digests[digest_count++] = {m.event_code, digest()};
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const StockTradingAction& m) {
  touch(m.h.locate);
  trading_state_[m.h.locate] = m.trading_state;
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const OperationalHalt& m) {
  if (m.market_code != config_.market) return;
  touch(m.h.locate);
  halt_[m.h.locate] = m.action;
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
std::uint32_t Handler<L>::lookup(std::size_t type, const Header& h, std::uint64_t ref,
                                 const std::uint32_t* shares) {
  const std::uint32_t slot = index_.find(ref);
  const A1Kind kind = a1_named(pool_, slot, h.locate, shares);
  if (kind == kA1Pass) return slot;
  ++a1[type][kind];
  return kNil;
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::add(const Header& h, std::size_t type, std::uint64_t ref, char side,
                     std::uint32_t shares, std::uint32_t price) {
  if (a1_new(index_.find(ref)) != kA1Pass) {
    ++a1[type][kRefAlreadyLive];
    return;
  }
  if (side != 'B' && side != 'S') {
    throw DataError("order " + std::to_string(ref) + " at offset " + std::to_string(offset_) +
                    " has Buy/Sell Indicator byte " +
                    std::to_string(static_cast<unsigned>(static_cast<unsigned char>(side))) +
                    ", expected 'B' or 'S'");
  }
  insert_order(h.locate, ref, side, shares, price);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::insert_order(std::uint16_t locate, std::uint64_t ref, char side,
                              std::uint32_t shares, std::uint32_t price) {
  // Each step that can run out of capacity comes before any change, so a CapacityError leaves every
  // live order in its queue. A U whose new order does not fit has already removed the original;
  // the run stops there either way.
  touch(locate);
  index_.ensure_room();
  const std::uint32_t peak = pool_.peak();
  const std::uint32_t slot = pool_.allocate();
  if (shares == 0) ++zero_share_orders;
  Order& o = pool_[slot];
  o = {ref, price, shares, kNil, kNil, locate, side};
  with_side(books_[locate], side, [&](auto& levels) {
    Level* level = levels.find(price);
    if (level == nullptr) {
      try {
        level = &levels.insert(price);
      } catch (const CapacityError&) {
        pool_.release(slot);
        pool_.restore_peak(peak);
        if (shares == 0) --zero_share_orders;
        throw;
      }
    }
    index_.insert(ref, slot);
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
  ++added;
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
template <class Levels>
void Handler<L>::unlink(Levels& levels, Level& level, std::uint32_t slot) {
  const Order& o = pool_[slot];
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
  if (--level.count == 0) levels.erase(o.price);  // level is gone after this
  index_.erase(o.ref);
  pool_.release(slot);
  ++removed;
}

// Removes shares from an order that keeps its place, and the order once none are left.
template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::reduce(std::uint32_t slot, std::uint32_t shares) {
  Order& o = pool_[slot];
  with_side(books_[o.locate], o.side, [&](auto& levels) {
    Level& level = level_of(levels, o);
    level.total -= shares;
    o.shares -= shares;
    if (o.shares == 0) unlink(levels, level, slot);
  });
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::remove(std::uint32_t slot) {
  Order& o = pool_[slot];
  with_side(books_[o.locate], o.side, [&](auto& levels) {
    Level& level = level_of(levels, o);
    level.total -= o.shares;
    unlink(levels, level, slot);
  });
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const OrderExecuted& m) {
  const std::uint32_t slot = lookup(kTypeIndex['E'], m.h, m.ref, &m.shares);
  if (slot == kNil) return;
  const Order& o = pool_[slot];
  SymbolRa& r = ra[m.h.locate];
  ++r.executed;
  const Level& best = best_of(o);
  if (best.price == o.price) {
    ++r.a2_pass;
    if (best.head == slot) ++a3_head;
  } else if (!market_open_ || market_closed_) {
    ++r.k1;
  } else if (!trading(o.locate)) {
    ++r.k2;
  } else if (crossed(o.locate)) {
    ++r.crossed;
  } else {
    ++r.k4;
  }
  reduce(slot, m.shares);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const OrderExecutedWithPrice& m) {
  const std::uint32_t slot = lookup(kTypeIndex['C'], m.h, m.ref, &m.shares);
  if (slot == kNil) return;
  const Order& o = pool_[slot];
  const bool at_best = best_of(o).price == o.price;
  ++c_counts[m.printable == 'Y'][at_best];
  reduce(slot, m.shares);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const OrderCancel& m) {
  const std::uint32_t slot = lookup(kTypeIndex['X'], m.h, m.ref, &m.shares);
  if (slot != kNil) reduce(slot, m.shares);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const OrderDelete& m) {
  const std::uint32_t slot = lookup(kTypeIndex['D'], m.h, m.ref, nullptr);
  if (slot != kNil) remove(slot);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::operator()(const OrderReplace& m) {
  const std::size_t type = kTypeIndex['U'];
  const std::uint32_t slot = lookup(type, m.h, m.old_ref, nullptr);
  if (slot == kNil) return;
  if (a1_new(index_.find(m.new_ref)) != kA1Pass) {
    ++a1[type][kRefAlreadyLive];  // the original stays and the new order is not added
    return;
  }
  const Order o = pool_[slot];
  remove(slot);
  insert_order(o.locate, m.new_ref, o.side, m.shares, m.price);
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::check_invariants() const {
  std::uint64_t orders = 0;
  const auto fail = [](std::uint16_t locate, char side, std::uint32_t price, const char* what) {
    throw InvariantError("book " + std::to_string(locate) + " side " + side + " price " +
                         std::to_string(price) + ": " + what);
  };
  for (const std::uint16_t locate : touched_) {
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
  if (orders != pool_.live() || orders != index_.size() || orders != added - removed) {
    throw InvariantError("live orders: " + std::to_string(orders) + " in queues, " +
                         std::to_string(pool_.live()) + " in the pool, " +
                         std::to_string(index_.size()) + " in the index, " +
                         std::to_string(added - removed) + " added minus removed");
  }
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
std::uint64_t Handler<L>::digest() const {
  std::uint64_t h = 0xcbf29ce484222325u;  // FNV-1a, 64 bits
  const auto mix = [&h](std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
      h ^= (v >> (8 * i)) & 0xFF;
      h *= 0x100000001b3u;
    }
  };
  for (std::size_t locate = 0; locate < kLocates; ++locate) {
    if (!touched_flag_[locate]) continue;  // ascending locate order, independent of touch order
    const auto fold = [&](const auto& levels, std::uint64_t side) {
      levels.for_each([&](const Level& level) {
        mix(locate << 8 | side);
        mix(level.price);
        mix(level.total);
        mix(level.count);
        std::uint32_t n = 0;
        for (std::uint32_t s = level.head; s != kNil; s = pool_[s].next) {
          if (++n > level.count) throw InvariantError("queue longer than its count in digest()");
          mix(pool_[s].ref);
          mix(pool_[s].shares);
        }
        return true;
      });
    };
    fold(books_[locate].bids, 'B');
    fold(books_[locate].asks, 'S');
  }
  return h;
}

template <template <class> class L>
  requires PriceLevelsFamily<L>
void Handler<L>::reset() {
  for (const std::uint16_t locate : touched_) {
    books_[locate].bids.clear();
    books_[locate].asks.clear();
    trading_state_[locate] = 0;
    halt_[locate] = 0;
    ra[locate] = {};
    touched_flag_[locate] = 0;
  }
  touched_.clear();
  arena_.reset();
  pool_.reset();
  index_.clear();
  a1 = {};
  c_counts = {};
  a3_head = added = removed = zero_share_orders = 0;
  digest_count = 0;
  market_open_ = market_closed_ = false;
}

extern template class Handler<MapLevels>;
extern template class Handler<SortedLevels>;
extern template class Handler<ArrayLevels>;

}  // namespace itchl3
