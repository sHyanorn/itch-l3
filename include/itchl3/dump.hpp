#pragma once

// `itchl3 dump`: the rows of PROTOCOL.md section 5.4 for chosen symbols (SPEC.md section 9).

#include <cstdint>
#include <string>
#include <vector>

#include "itchl3/check.hpp"

namespace itchl3 {

inline constexpr std::size_t kMaxDepth = 16;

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
