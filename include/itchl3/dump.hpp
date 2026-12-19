#pragma once

// `itchl3 dump`: the rows of PROTOCOL.md section 5.4 for chosen symbols (SPEC.md section 9).

#include <array>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "itchl3/check.hpp"

namespace itchl3 {

inline constexpr std::size_t kMaxDepth = 16;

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

// The rows of run_dump for chosen symbols, which the Python package's top_levels gives as numpy
// columns. After a study has applied a message, operator() passes its row, if it has one, to
// sink(i, row), where i is the symbol's position in the list. Allocates only in the constructor.
class TopRows {
 public:
  // Throws std::invalid_argument for a depth outside 1 to kMaxDepth, a symbol that is empty or
  // longer than 8 characters, or one given twice.
  TopRows(const std::vector<std::string>& symbols, std::size_t depth);

  template <class S, class M, class Sink>
  void operator()(const S& study, const M& m, Sink&& sink) {
    if constexpr (std::is_same_v<M, StockDirectory>) {
      resolve(m.stock, m.h.locate);
    } else if constexpr (is_book_message(M::kType)) {
      row(study, m, sink);
    }
  }

  std::size_t size() const noexcept { return names_.size(); }
  std::size_t depth() const noexcept { return depth_; }
  const std::string& symbol(std::size_t i) const noexcept { return names_[i]; }
  // The stock locate code that announced symbol i, 0 until one did.
  std::uint16_t locate(std::size_t i) const noexcept { return locates_[i]; }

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
    const std::int32_t s = slot_[locate];
    if (s < 0) return;
    const auto i = static_cast<std::size_t>(s);
    TopRow r;
    r.a1 = kind;
    // An E that failed A2 on a crossed or locked book raised the symbol's counter.
    const std::uint64_t crossed = study.counts().ra[locate].crossed;
    r.a2_crossed = M::kType == 'E' && crossed != last_crossed_[i];
    last_crossed_[i] = crossed;
    r.timestamp = m.h.timestamp;
    r.type = M::kType;
    if constexpr (std::is_same_v<M, OrderReplace>) {
      r.ref = m.new_ref;
    } else {
      r.ref = m.ref;
    }
    const auto& book = study.book().sides(locate);
    book.bids.for_each([&](const Level& l) {
      r.bid[r.bids++] = &l;
      return r.bids < depth_;
    });
    book.asks.for_each([&](const Level& l) {
      r.ask[r.asks++] = &l;
      return r.asks < depth_;
    });
    sink(i, std::as_const(r));
  }

  void resolve(const Symbol& symbol, std::uint16_t locate);

  std::size_t depth_;
  std::vector<std::string> names_;
  std::vector<Symbol> wanted_;
  std::vector<std::uint16_t> locates_;
  std::vector<std::uint64_t> last_crossed_;
  std::array<std::array<std::uint64_t, 4>, kMessageTypes.size()> last_a1_{};  // a1 at the last row
  std::vector<std::int32_t> slot_;  // by locate: the symbol's position, -1 if none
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
