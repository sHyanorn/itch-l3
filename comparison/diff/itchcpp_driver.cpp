// bbalouki/itchcpp in the all-symbol comparison, through the interface its README documents for
// the full-market book: itch::Parser::parse over each frame, each message passed to
// itch::book::BookManager::process, and L3Book::depth for the levels, best first.

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>

#include "driver.hpp"
#include "itch/book/book_manager.hpp"
#include "itch/parser.hpp"

namespace {

struct Itchcpp {
  static constexpr const char* name = "itchcpp";
  itch::book::BookManager manager;
  itch::Parser parser;
  std::uint64_t messages = 0;

  explicit Itchcpp(const diff::Options& o) {
    if (!o.k3.empty()) throw std::invalid_argument("--k3 is this book's driver's only");
  }
  void apply(std::uint64_t, const unsigned char* frame, std::size_t len) {
    parser.parse(std::span<const std::byte>(reinterpret_cast<const std::byte*>(frame), 2 + len),
                 [this](const itch::Message& m) {
                   manager.process(m);
                   ++messages;
                 });
  }
  int levels(std::uint16_t locate, char side, diff::Level* out, int max) {
    const itch::book::L3Book* b = manager.book(locate);
    if (b == nullptr) return 0;
    const auto d = b->depth(side == 'B' ? itch::book::Side::buy : itch::book::Side::sell,
                            static_cast<std::size_t>(max));
    int n = 0;
    for (const auto& lv : d) out[n++] = {lv.price.raw(), lv.shares, lv.order_count};
    return n;
  }
  std::string note() const { return {}; }
  void finish() {}
  void counters(std::ostream& j) const { j << ", \"messages_processed\": " << messages; }
};

}  // namespace

int main(int argc, char** argv) { return diff::run<Itchcpp>(argc, argv); }
