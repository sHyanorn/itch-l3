// A program that uses the book alone: decodes a System Event and an Add Order through dispatch and
// applies the order to a book.
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "itchl3/book.hpp"

int main() {
  std::array<std::uint8_t, itchl3::SystemEvent::kLength> event{};
  event[0] = 'S';
  event[11] = 'O';
  char code = 0;
  itchl3::dispatch(event, 0, [&](const auto& msg) {
    if constexpr (requires { msg.event_code; }) code = msg.event_code;
  });

  std::array<std::uint8_t, itchl3::AddOrder::kLength> add{};
  add[0] = 'A';
  add[2] = 7;   // stock locate 7
  add[18] = 1;  // reference 1
  add[19] = 'B';
  add[23] = 100;   // 100 shares
  add[34] = 0x27;  // price 10,000: 1.0000
  add[35] = 0x10;
  auto book = std::make_unique<itchl3::Book<itchl3::SortedLevels>>(
      itchl3::BookConfig{16, 32, std::size_t{1} << 20, {}});
  book->on_payload(0, add);
  const itchl3::Level* best = book->best_level(7, 'B');
  if (code != 'O' || best == nullptr || best->price != 10'000 || best->total != 100) {
    std::fprintf(stderr, "event %c, best bid %u\n", code, best == nullptr ? 0u : best->price);
    return 1;
  }
  return 0;
}
