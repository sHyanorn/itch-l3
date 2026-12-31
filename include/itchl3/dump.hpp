#pragma once

// `itchl3 dump`: the rows of PROTOCOL.md section 5.4 for chosen symbols (SPEC.md section 9); and
// the trades and the orders of chosen symbols or of all.

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "itchl3/check.hpp"

namespace itchl3 {

inline constexpr std::size_t kMaxDepth = 16;

// The symbols a caller chose, found by the stock locate code that announces each, or all symbols.
// Allocates only in the constructor.
class ChosenSymbols {
 public:
  // Every symbol, also one the file never announces; the list grows as the file announces them.
  ChosenSymbols();
  // Throws std::invalid_argument for a symbol that is empty or longer than 8 characters, or one
  // given twice.
  explicit ChosenSymbols(const std::vector<std::string>& names);

  // Throws DataError if a chosen symbol is announced under a second code.
  void announce(const StockDirectory& m);

  std::size_t size() const noexcept { return names_.size(); }
  const std::string& name(std::size_t i) const noexcept { return names_[i]; }
  // The stock locate code that announced symbol i, 0 until one did.
  std::uint16_t locate(std::size_t i) const noexcept { return locates_[i]; }
  // The position in the list of the symbol under this code, -1 if none.
  std::int32_t at(std::uint16_t locate) const noexcept { return slot_[locate]; }
  bool all() const noexcept { return all_; }  // whether they are every symbol
  // Whether the caller chose the symbol under this code.
  bool chosen(std::uint16_t locate) const noexcept { return all_ || slot_[locate] >= 0; }

 private:
  bool all_ = false;
  std::vector<std::string> names_;
  std::vector<Symbol> wanted_;
  std::vector<std::uint16_t> locates_;
  std::vector<std::int32_t> slot_;
};

// One row of run_dump before it is written; run_dump below says what each field holds. The levels
// point into the book and are valid until it next changes.
struct TopRow {
  std::uint64_t timestamp = 0;
  char type = 0;
  std::uint64_t ref = 0;  // for U the new one
  bool a2_crossed = false;
  std::uint8_t a1 = 0;             // 0, or the kind 1 to 4
  std::size_t bids = 0, asks = 0;  // the levels present, at most the depth
  std::array<const Level*, kMaxDepth> bid{}, ask{};
};

// The rows of run_dump for chosen symbols or for all, which the Python package's top_levels gives
// as numpy columns. After a study has applied a message, operator() passes its row, if it has one,
// to sink(i, row), where i is the symbol's position in the list, or its stock locate where the rows
// are those of every symbol. Allocates only in the constructor.
class TopRows {
 public:
  // Both throw std::invalid_argument for a depth outside 1 to kMaxDepth, the second also for a
  // symbol that is empty or longer than 8 characters, or one given twice.
  explicit TopRows(std::size_t depth);  // of all symbols
  TopRows(const std::vector<std::string>& symbols, std::size_t depth);

  template <class S, class M, class Sink>
  void operator()(const S& study, const M& m, Sink&& sink) {
    if constexpr (std::is_same_v<M, StockDirectory>) {
      symbols_.announce(m);
      // A failure of A2 before this message is none of the symbol's first row.
      last_crossed_[m.h.locate] = study.counts().ra[m.h.locate].crossed;
    } else if constexpr (is_book_message(M::kType)) {
      row(study, m, sink);
    }
  }

  const ChosenSymbols& symbols() const noexcept { return symbols_; }
  std::size_t depth() const noexcept { return depth_; }

 private:
  template <class S, class M, class Sink>
  void row(const S& study, const M& m, Sink& sink) {
    // The A1 counters are counted over all symbols, so the last ones are kept before the symbol
    // is known; the counter that moved gives the kind, 1 to 4 in Refusal's order.
    constexpr std::size_t t = kTypeIndex[static_cast<unsigned char>(M::kType)];
    const auto& a1 = study.counts().a1[t];
    std::uint8_t kind = 0;
    for (std::size_t k = 0; k < a1.size(); ++k) {
      if (a1[k] != last_a1_[t][k]) kind = static_cast<std::uint8_t>(k + 1);
    }
    last_a1_[t] = a1;
    const std::uint16_t locate = m.h.locate;
    if (!symbols_.chosen(locate)) return;
    // One row for all: to clear a new one's 256 bytes of pointers for each message takes a tenth of
    // the time of a day (D068).
    TopRow& r = row_;
    r.a1 = kind;
    // An E that failed A2 on a crossed or locked book raised the symbol's counter.
    const std::uint64_t crossed = study.counts().ra[locate].crossed;
    r.a2_crossed = M::kType == 'E' && crossed != last_crossed_[locate];
    last_crossed_[locate] = crossed;
    r.timestamp = m.h.timestamp;
    r.type = M::kType;
    if constexpr (std::is_same_v<M, OrderReplace>) {
      r.ref = m.new_ref;
    } else {
      r.ref = m.ref;
    }
    const auto& book = study.book().sides(locate);
    r.bids = best(book.bids, r.bid);
    r.asks = best(book.asks, r.ask);
    sink(symbols_.all() ? locate : static_cast<std::size_t>(symbols_.at(locate)), std::as_const(r));
  }

  // Points out at the best levels of a side, and at none past the last; returns how many.
  template <class Levels>
  std::size_t best(const Levels& levels, std::array<const Level*, kMaxDepth>& out) const {
    std::size_t n = 0;
    levels.for_each([&](const Level& l) {
      out[n++] = &l;
      return n < depth_;
    });
    std::fill(out.begin() + n, out.begin() + depth_, nullptr);
    return n;
  }

  TopRow row_;
  ChosenSymbols symbols_;
  std::size_t depth_;
  std::vector<std::uint64_t> last_crossed_;                                   // by locate
  std::array<std::array<std::uint64_t, 4>, kMessageTypes.size()> last_a1_{};  // a1 at the last row
};

// An execution that counts in the day's volume, with the best levels of the book just before it.
// The levels point into the book and are valid until it next changes.
struct TradeRow {
  std::uint64_t timestamp = 0;
  char type = 0;            // E, C, P or Q
  std::uint64_t match = 0;  // the number a later Broken Trade message names
  char side = ' ';          // the resting order's for E and C, the message's own for P
  std::uint32_t price = 0;  // for E the resting order's
  std::uint64_t shares = 0;
  const Level* bid = nullptr;  // nullptr for an empty side
  const Level* ask = nullptr;
  char cross_type = ' ';  // for Q its Cross Type
};

// The trades of chosen symbols or of all, which the Python package's trades gives as numpy columns.
// Before a book applies a message, operator() passes its row, if it has one, to sink(row). Without
// a row are a C marked non-printable, whose shares a later bulk print reports again, a Q of 0
// shares, which says that no cross took place, and an E or C the book will refuse. Allocates only
// in the constructor.
class TradeRows {
 public:
  TradeRows() = default;  // of all symbols
  explicit TradeRows(const std::vector<std::string>& symbols) : symbols_(symbols) {}

  template <class B, class M, class Sink>
  void operator()(const B& book, const M& m, Sink&& sink) {
    constexpr bool on_book = std::is_same_v<M, OrderExecuted> ||  //
                             std::is_same_v<M, OrderExecutedWithPrice>;
    if constexpr (std::is_same_v<M, StockDirectory>) {
      symbols_.announce(m);
    } else if constexpr (on_book || std::is_same_v<M, Trade> || std::is_same_v<M, CrossTrade>) {
      if (!symbols_.chosen(m.h.locate)) return;
      if constexpr (std::is_same_v<M, OrderExecutedWithPrice>) {
        if (m.printable != 'Y') return;
      }
      if constexpr (std::is_same_v<M, CrossTrade>) {
        if (m.shares == 0) return;
      }
      TradeRow r;
      if constexpr (on_book) {
        const std::uint32_t slot = book.slot_of(m.ref);
        if (check_named(book.pool(), slot, m.h.locate, &m.shares) != kAccepted) return;
        r.side = book.pool()[slot].side;
        r.price = book.pool()[slot].price;
      }
      if constexpr (std::is_same_v<M, Trade>) r.side = m.side;
      if constexpr (std::is_same_v<M, CrossTrade>) r.cross_type = m.cross_type;
      if constexpr (!std::is_same_v<M, OrderExecuted>) r.price = m.price;
      r.timestamp = m.h.timestamp;
      r.type = M::kType;
      r.match = m.match;
      r.shares = m.shares;
      r.bid = book.best_level(m.h.locate, 'B');
      r.ask = book.best_level(m.h.locate, 'S');
      sink(std::as_const(r));
    }
  }

  const ChosenSymbols& symbols() const noexcept { return symbols_; }

 private:
  ChosenSymbols symbols_;
};

// An order message that the book applies, with the order it names.
struct OrderRow {
  std::uint64_t timestamp = 0;
  char type = 0;              // A, F, E, C, X, D or U
  std::uint64_t ref = 0;      // for U the new one
  std::uint64_t old_ref = 0;  // for U the order replaced, 0 otherwise
  char side = 0;
  std::uint32_t price = 0;      // the order's, for C that of the execution
  std::uint32_t shares = 0;     // added, executed or canceled; for D what was left of the order
  std::uint32_t remaining = 0;  // the order's shares after the message
};

// The order messages of chosen symbols or of all, which the Python package's orders gives as numpy
// columns. Before a book applies a message, operator() passes its row, if it has one, to sink(row).
// A message the book will refuse has none. Allocates only in the constructor.
class OrderRows {
 public:
  OrderRows() = default;  // of all symbols
  explicit OrderRows(const std::vector<std::string>& symbols) : symbols_(symbols) {}

  template <class B, class M, class Sink>
  void operator()(const B& book, const M& m, Sink&& sink) {
    constexpr bool takes = std::is_same_v<M, OrderExecuted> ||
                           std::is_same_v<M, OrderExecutedWithPrice> ||
                           std::is_same_v<M, OrderCancel>;
    if constexpr (std::is_same_v<M, StockDirectory>) {
      symbols_.announce(m);
    } else if constexpr (is_book_message(M::kType)) {
      if (!symbols_.chosen(m.h.locate)) return;
      OrderRow r;
      r.timestamp = m.h.timestamp;
      r.type = M::kType;
      if constexpr (std::is_same_v<M, AddOrder> || std::is_same_v<M, AddOrderMpid>) {
        if (check_new(book.slot_of(m.ref)) != kAccepted) return;
        r.ref = m.ref;
        r.side = m.side;
        r.price = m.price;
        r.shares = r.remaining = m.shares;
      } else if constexpr (std::is_same_v<M, OrderReplace>) {
        const std::uint32_t slot = book.slot_of(m.old_ref);
        if (check_named(book.pool(), slot, m.h.locate, nullptr) != kAccepted) return;
        if (check_new(book.slot_of(m.new_ref)) != kAccepted) return;
        r.ref = m.new_ref;
        r.old_ref = m.old_ref;
        r.side = book.pool()[slot].side;
        r.price = m.price;
        r.shares = r.remaining = m.shares;
      } else {
        const std::uint32_t slot = book.slot_of(m.ref);
        const std::uint32_t* shares = nullptr;
        if constexpr (takes) shares = &m.shares;
        if (check_named(book.pool(), slot, m.h.locate, shares) != kAccepted) return;
        const Order& o = book.pool()[slot];
        r.ref = m.ref;
        r.side = o.side;
        r.price = o.price;
        if constexpr (std::is_same_v<M, OrderExecutedWithPrice>) r.price = m.price;
        r.shares = shares != nullptr ? *shares : o.shares;
        r.remaining = o.shares - r.shares;
      }
      sink(std::as_const(r));
    }
  }

  const ChosenSymbols& symbols() const noexcept { return symbols_; }

 private:
  ChosenSymbols symbols_;
};

struct DumpOptions {
  CheckOptions check;
  std::vector<std::string> symbols;  // as the Stock Directory names them, without padding
  std::size_t depth = 5;             // 1 to kMaxDepth
  std::string out_dir;
};

struct DumpedSymbol {
  std::string symbol;
  std::string path;
  std::uint16_t locate = 0;  // 0 until a Stock Directory message announces the symbol
  std::uint64_t rows = 0;
};

struct DumpResult {
  CheckResult check;  // the same statuses and counts as `itchl3 check`
  std::vector<DumpedSymbol> symbols;
  bool completed() const noexcept;  // the whole file was read and every symbol was announced
};

// Writes OUT_DIR/SYMBOL.csv for each symbol: a header, then one row after each book message (A, F,
// E, C, X, D, U) that carries the symbol's stock locate code, in file order, also when the message
// failed A1 and left the book unchanged. Columns: timestamp in nanoseconds; type; order reference
// (for U the new one); a2_crossed, 1 for an E that failed A2 on a crossed or locked book (the
// candidates for K3, PROTOCOL.md 4.3) and 0 otherwise; a1, the kind of the message's A1 failure
// in the order of PROTOCOL.md 4.2 (1 unknown reference, 2 other locate, 3 too many shares,
// 4 reference already live) and 0 if it passed; then for levels 1 to depth the bid price,
// bid shares, ask price and ask shares. Prices are integers with four implied decimals. A missing
// level is two empty fields.
DumpResult run_dump(const std::string& path, const DumpOptions& options);
std::string dump_report(const DumpResult& r, const std::string& path);

}  // namespace itchl3
