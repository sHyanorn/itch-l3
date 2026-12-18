// groovg/itch-book in the all-symbol comparison, through the interface its README documents for
// C++: itch::parse over each frame, into the default itch::BookManager<>. Its book of a stock
// locate code keeps each side sorted with the best level last (include/itch/book.hpp, side()).

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>

#include "driver.hpp"
#include "itch/book_manager.hpp"
#include "itch/parser.hpp"

namespace {

struct Groovg {
  static constexpr const char* name = "groovg";
  itch::BookManager<> books;
  std::uint64_t unknown = 0, malformed = 0;

  explicit Groovg(const diff::Options& o) {
    if (!o.k3.empty()) throw std::invalid_argument("--k3 is this book's driver's only");
  }
  void apply(std::uint64_t, const unsigned char* frame, std::size_t len) {
    const itch::ParseResult r = itch::parse(
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(frame), 2 + len), books);
    unknown += r.unknown;
    malformed += r.malformed;
  }
  int levels(std::uint16_t locate, char side, diff::Level* out, int max) {
    const auto* b = books.book(locate);
    if (b == nullptr) return 0;
    const bool buy = side == 'B';
    const auto& s = b->side(buy);
    int n = 0;
    for (auto it = s.rbegin(); it != s.rend() && n < max; ++it, ++n) {
      const itch::Level& lv = b->level(it->level);
      const std::int64_t price = buy ? lv.key : -lv.key;
      out[n] = {static_cast<std::uint64_t>(price), lv.shares, lv.orders};
    }
    return n;
  }
  std::string note() const { return {}; }
  void finish() {}
  void counters(std::ostream& j) const {
    const itch::Stats& s = books.stats();
    j << ", \"unknown\": " << unknown << ", \"malformed\": " << malformed
      << ", \"missing_ref\": " << s.missing_ref << ", \"dup_ref\": " << s.dup_ref
      << ", \"rejected\": " << s.rejected << ", \"clamped\": " << s.clamped;
  }
};

}  // namespace

int main(int argc, char** argv) { return diff::run<Groovg>(argc, argv); }
