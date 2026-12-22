// Follows one symbol's best quote through a day: best_quote DAY SYMBOL prints a line after each
// message that changes the best bid or the best ask. Prices have four implied decimals; 0 x 0 is an
// empty side.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <numeric>
#include <optional>
#include <string_view>

#include "itchl3/book.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"

int main(int argc, char** argv) try {
  const std::string_view name = argc == 3 ? argv[2] : "";
  if (name.empty() || name.size() > 8) {
    std::fputs("usage: best_quote DAY SYMBOL\n", stderr);
    return 2;
  }
  itchl3::Symbol wanted;  // padded with spaces, as in the feed
  wanted.fill(' ');
  std::copy(name.begin(), name.end(), wanted.begin());

  using Book = itchl3::Book<itchl3::SortedLevels, itchl3::RefusalCounts>;
  const auto book = std::make_unique<Book>(itchl3::BookConfig{.prefault = false});
  std::optional<itchl3::LevelView> bid, ask;  // price, shares, orders
  const auto on_message = [&](std::uint64_t offset, const auto& m) {
    book->apply(offset, m);
    if (book->symbol(m.h.locate) != wanted) return;
    const auto new_bid = book->best(m.h.locate, 'B'), new_ask = book->best(m.h.locate, 'S');
    if (new_bid == bid && new_ask == ask) return;
    bid = new_bid;
    ask = new_ask;
    const itchl3::LevelView b = bid.value_or(itchl3::LevelView{});
    const itchl3::LevelView a = ask.value_or(itchl3::LevelView{});
    std::printf("%llu %u x %llu, %u x %llu\n", static_cast<unsigned long long>(m.h.timestamp),
                b.price, static_cast<unsigned long long>(b.shares), a.price,
                static_cast<unsigned long long>(a.shares));  // act on the new quote here
  };

  itchl3::GzipReader gz(argv[1]);
  itchl3::FrameReader<itchl3::GzipReader> frames(gz);
  while (frames.next_block([&](std::uint64_t offset, itchl3::Payload p) {
    if (p.empty()) return;  // the end frame
    itchl3::dispatch(p, offset, [&](const auto& m) { on_message(offset, m); });
  })) {
  }
  const auto& refused = book->listener().counts;
  if (std::accumulate(refused.begin(), refused.end(), std::uint64_t{0}) > 0) {
    std::fputs("the file has gaps: some quotes are wrong\n", stderr);
    return 1;
  }
  if (!book->locate_of(wanted)) {
    std::fputs("the file never announces this symbol\n", stderr);
    return 1;
  }
} catch (const std::exception& e) {  // a missing, empty or cut file
  std::fprintf(stderr, "%s\n", e.what());
  return 1;
}
