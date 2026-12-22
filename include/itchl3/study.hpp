#pragma once

// The study built on the book: the counters of R-a (PROTOCOL.md section 4) as a listener, and the
// state digests and invariant checks at the System Events. One study per run; everything is
// allocated in the constructor (D012), but for what a book without prefault adds (D051).

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "itchl3/book.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/messages.hpp"

namespace itchl3 {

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

// R-a's counters (PROTOCOL.md 4.5), kept as a listener of the book. The market hours and trading
// states that A2 needs come from messages the book ignores, which the study passes on.
class RaCounts : public NoListener {
 public:
  explicit RaCounts(char market = 'Q')
      : ra(kLocates),
        market_(market),
        trading_state_(kLocates),
        halt_(kLocates),
        touched_flag_(kLocates) {
    touched_.reserve(kLocates);
  }

  void on(const SystemEvent& m) noexcept {
    if (m.event_code == 'Q') market_open_ = true;
    if (m.event_code == 'M') market_closed_ = true;
  }
  void on(const StockTradingAction& m) {
    touch(m.h.locate);
    trading_state_[m.h.locate] = m.trading_state;
  }
  void on(const OperationalHalt& m) {
    if (m.market_code != market_) return;
    touch(m.h.locate);
    halt_[m.h.locate] = m.action;
  }

  template <class B>
  void refused(const B&, char type, Refusal why) noexcept {
    ++a1[kTypeIndex[static_cast<unsigned char>(type)]][why];
  }
  template <class B>
  void added(const B& book, std::uint32_t slot) noexcept {
    if (book.pool()[slot].shares == 0) ++zero_share_orders;
  }
  // A2, its classes and A3 for an E, before its shares leave the order.
  template <class B>
  void executing(const B& book, const OrderExecuted& m, std::uint32_t slot) {
    const Order& o = book.pool()[slot];
    touch(m.h.locate);
    SymbolRa& r = ra[m.h.locate];
    ++r.executed;
    const Level& best = best_of(book, o);
    if (best.price == o.price) {
      ++r.a2_pass;
      if (best.head == slot) ++a3_head;
    } else if (!market_open_ || market_closed_) {
      ++r.k1;
    } else if (!trading(o.locate)) {
      ++r.k2;
    } else if (crossed(book, o.locate)) {
      ++r.crossed;
    } else {
      ++r.k4;
    }
  }
  // C by its Printable flag and by whether the order was at the best price of its side.
  template <class B>
  void executing(const B& book, const OrderExecutedWithPrice& m, std::uint32_t slot) {
    const Order& o = book.pool()[slot];
    const bool at_best = best_of(book, o).price == o.price;
    ++c_counts[m.printable == 'Y'][at_best];
  }

  // Back to the state of a new instance, keeping the memory.
  void reset() noexcept {
    for (const std::uint16_t locate : touched_) {
      trading_state_[locate] = 0;
      halt_[locate] = 0;
      ra[locate] = {};
      touched_flag_[locate] = 0;
    }
    touched_.clear();
    a1 = {};
    c_counts = {};
    a3_head = zero_share_orders = 0;
    market_open_ = market_closed_ = false;
  }

  // Results (PROTOCOL.md 4.5).
  std::array<std::array<std::uint64_t, 4>, kMessageTypes.size()>
      a1{};                                                // by message type and Refusal
  std::vector<SymbolRa> ra;                                // by locate
  std::array<std::array<std::uint64_t, 2>, 2> c_counts{};  // C passing A1: [printable 'Y'][at best]
  std::uint64_t a3_head = 0;            // E passing A2 whose order was at the head of its queue
  std::uint64_t zero_share_orders = 0;  // A, F or U with 0 shares: kept live, as SPEC.md 7 says
                                        // nothing else about them; reported

 private:
  template <class B>
  static const Level& best_of(const B& book, const Order& o) {
    const Level* best = book.best_level(o.locate, o.side);
    if (best == nullptr) [[unlikely]]
      throw InvariantError("live order " + std::to_string(o.ref) + " has an empty side");
    return *best;
  }
  bool trading(std::uint16_t locate) const noexcept {
    return trading_state_[locate] == 'T' && (halt_[locate] == 0 || halt_[locate] == 'T');
  }
  template <class B>
  static bool crossed(const B& book, std::uint16_t locate) noexcept {
    const Level* bid = book.best_level(locate, 'B');
    const Level* ask = book.best_level(locate, 'S');
    return bid != nullptr && ask != nullptr && bid->price >= ask->price;
  }
  void touch(std::uint16_t locate) {
    if (!touched_flag_[locate]) {
      touched_flag_[locate] = 1;
      touched_.push_back(locate);  // reserved for every locate in the constructor
    }
  }

  char market_;                      // the file's own market code in Operational Halt messages
  bool market_open_ = false;         // System Event Q seen
  bool market_closed_ = false;       // System Event M seen
  std::vector<char> trading_state_;  // last Stock Trading Action state, 0 before the first
  std::vector<char> halt_;           // last Operational Halt action on this market, 0 if none
  std::vector<std::uint8_t> touched_flag_;
  std::vector<std::uint16_t> touched_;
};

// A hash of every book: levels from the best price, each with its queue of orders.
template <class B>
std::uint64_t digest(const B& book) {
  std::uint64_t h = 0xcbf29ce484222325u;  // FNV-1a, 64 bits
  const auto mix = [&h](std::uint64_t v) {
    for (int i = 0; i < 8; ++i) {
      h ^= (v >> (8 * i)) & 0xFF;
      h *= 0x100000001b3u;
    }
  };
  const OrderPool& pool = book.pool();
  for (std::size_t locate = 0; locate < kLocates; ++locate) {
    const auto l = static_cast<std::uint16_t>(locate);
    if (!book.seen(l)) continue;  // ascending locate order, independent of the order seen
    const auto fold = [&](const auto& levels, std::uint64_t side) {
      levels.for_each([&](const Level& level) {
        mix(locate << 8 | side);
        mix(level.price);
        mix(level.total);
        mix(level.count);
        std::uint32_t n = 0;
        for (std::uint32_t s = level.head; s != kNil; s = pool[s].next) {
          if (++n > level.count) throw InvariantError("queue longer than its count in digest()");
          mix(pool[s].ref);
          mix(pool[s].shares);
        }
        return true;
      });
    };
    fold(book.sides(l).bids, 'B');
    fold(book.sides(l).asks, 'S');
  }
  return h;
}

struct StudyConfig {
  std::uint32_t orders = 8'388'608;  // D007: the correctness run's pool and index
  std::uint32_t index_slots = 16'777'216;
  std::size_t arena_bytes = std::size_t{512} << 20;
  std::uint32_t window = 256;  // ArrayLevels only
  char market = 'Q';           // the file's own market code in Operational Halt messages
  bool check_invariants_at_events = true;
  // Off, the study records no digest at a System Event until record_digest() is called, so a
  // benchmark can compute it outside its timed part.
  bool digest_at_events = true;
  std::size_t arena_touch_bytes = 0;  // the level arena's first bytes, touched before any message

  std::uint64_t max_ref = BookConfig{}.max_ref;  // PagedOrderIndex only
  std::uint32_t index_pages = BookConfig{}.index_pages;
  bool prefault = BookConfig{}.prefault;

  BookConfig book() const noexcept {
    return {orders,  index_slots, arena_bytes, LevelsConfig{window}, arena_touch_bytes,
            max_ref, index_pages, prefault};
  }
};

// Reads messages into the book with R-a's counters attached, and at every System Event checks the
// invariants and records the state digest, each if configured.
template <template <class> class L, class Index = OrderIndex>
  requires PriceLevelsFamily<L>
class Study {
 public:
  using BookType = Book<L, RaCounts, Index>;

  explicit Study(const StudyConfig& config)
      : config_(config), book_(config.book(), RaCounts(config.market)) {}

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

  void operator()(const SystemEvent& m) {
    book_.listener().on(m);
    last_event_ = m.event_code;
    if (config_.check_invariants_at_events) book_.check_invariants();
    if (config_.digest_at_events) record_digest();
  }
  void operator()(const StockTradingAction& m) { book_.listener().on(m); }
  void operator()(const OperationalHalt& m) { book_.listener().on(m); }
  template <class M>
  void operator()(const M& m) {
    book_.apply(offset_, m);
  }

  const BookType& book() const noexcept { return book_; }
  const RaCounts& counts() const noexcept { return book_.listener(); }

  // Records the digest of every book under the last System Event's code.
  void record_digest() {
    if (digest_count < digests.size()) digests[digest_count++] = {last_event_, digest(book_)};
  }

  // Empties the books and counters, keeping the memory (for the fuzz targets).
  void reset() {
    book_.reset();
    book_.listener().reset();
    digest_count = 0;
  }

  std::array<EventDigest, 32> digests{};
  std::size_t digest_count = 0;

 private:
  StudyConfig config_;
  BookType book_;
  std::uint64_t offset_ = 0;
  char last_event_ = 0;
};

extern template class Study<MapLevels>;
extern template class Study<SortedLevels>;
extern template class Study<ArrayLevels>;
extern template class Study<MapLevels, PagedOrderIndex>;
extern template class Study<SortedLevels, PagedOrderIndex>;
extern template class Study<ArrayLevels, PagedOrderIndex>;

}  // namespace itchl3
