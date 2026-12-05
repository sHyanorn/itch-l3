// charles-cooper/itch-order-book through the functions of its order_book.h and the message
// decoders of its itch.h. Its main.cpp reads stdin through its own buffered reader; this driver
// walks the frames of the buffer instead, and applies each message as main.cpp does: the seven
// order messages change the book, the other fourteen types it names change nothing, and any other
// type stops main.cpp. Compiled with the flags of its build.sh (C++14). No code of it is copied.

#include <assert.h>
#include <endian.h>
#include <stdint.h>
#include <string.h>

#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

// clang-format off
#include "itch.h"
#include "order_book.h"
// clang-format on

#include "harness.hpp"

namespace {

// The types of its itch_t (itch.h:4-26); main.cpp stops at any other.
const char kHandled[] = "SRHYLVWKAFECXDUPQBINJ";

sprice_t signed_price(price_t price, BUY_SELL side) {
  const auto p = static_cast<std::int32_t>(static_cast<std::uint32_t>(price));
  return sprice_t(side == BUY_SELL::SELL ? -p : p);
}

std::string setup(const compare::Input& in) {
  const compare::FileStats& s = in.stats;
  for (int t = 0; t < 256; ++t) {
    if (s.by_type[t] != 0 && (t == 0 || strchr(kHandled, t) == nullptr)) {
      return std::string("message type '") + static_cast<char>(t) +
             "' is not in itch_t (itch.h:4); main.cpp stops at it (main.cpp:148-150)";
    }
  }
  if (s.max_locate >= order_book::MAX_BOOKS) {
    return "a stock locate code is not below order_book::MAX_BOOKS, 16,384 (order_book.h:199)";
  }
  if (s.max_add_ref >= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
    return "an Add Order reference is not below INT32_MAX, which main.cpp asserts (main.cpp:83)";
  }
  if (s.max_new_ref > std::numeric_limits<std::uint32_t>::max()) {
    return "an order reference does not fit order_id_t, 32 bits (order_book.h:128)";
  }
  if (s.max_new_price >= static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
    return "a price is not below INT32_MAX: sprice_t is int32_t (order_book.h:63), which "
           "main.cpp asserts (main.cpp:28)";
  }
  // As main.cpp:51 does before the first message: the largest reference its author had seen, times
  // two. add_order grows the map past it on its own (order_book.h:163-169), so a larger reference
  // is no capacity.
  order_book::oid_map.reserve(order_id_t(184118975 * 2));
  return {};
}

std::uint64_t process(const compare::Input& in) {
  std::uint64_t messages = 0;
  std::size_t pos = 0;
  while (in.size - pos >= 2) {
    const std::size_t len = std::size_t{in.data[pos]} << 8 | in.data[pos + 1];
    if (len == 0) break;  // end frame
    const char* m = reinterpret_cast<const char*>(in.data + pos + 2);
    pos += 2 + len;
    ++messages;
    switch (m[0]) {
      case 'A': {
        const auto a = itch_message<itch_t::ADD_ORDER>::parse(m);
        order_book::add_order(order_id_t(a.oid), book_id_t(a.stock_locate),
                              signed_price(a.price, a.buy), a.qty);
        break;
      }
      case 'F': {
        const auto f = itch_message<itch_t::ADD_ORDER_MPID>::parse(m).add_msg;
        order_book::add_order(order_id_t(f.oid), book_id_t(f.stock_locate),
                              signed_price(f.price, f.buy), f.qty);
        break;
      }
      case 'E': {
        const auto e = itch_message<itch_t::EXECUTE_ORDER>::parse(m);
        order_book::execute_order(order_id_t(e.oid), e.qty);
        break;
      }
      case 'C': {
        const auto c = itch_message<itch_t::EXECUTE_ORDER_WITH_PRICE>::parse(m).exec;
        order_book::execute_order(order_id_t(c.oid), c.qty);
        break;
      }
      case 'X': {
        const auto x = itch_message<itch_t::REDUCE_ORDER>::parse(m);
        order_book::cancel_order(order_id_t(x.oid), x.qty);
        break;
      }
      case 'D': {
        const auto d = itch_message<itch_t::DELETE_ORDER>::parse(m);
        order_book::delete_order(order_id_t(d.oid));
        break;
      }
      case 'U': {
        // replace_order gives the new price the side of the order it replaces.
        const auto u = itch_message<itch_t::REPLACE_ORDER>::parse(m);
        order_book::replace_order(order_id_t(u.oid), order_id_t(u.new_order_id), u.new_qty,
                                  signed_price(u.new_price, BUY_SELL::BUY));
        break;
      }
      default:
        break;
    }
  }
  return messages;
}

}  // namespace

int main(int argc, char** argv) {
  return compare::run(argc, argv, {"charles-cooper", setup, process});
}
