#pragma once

// Where each update lands, counted in levels from the best price of its side (D009): the number of
// levels on that side whose price is strictly better than the update's. Only book messages that
// pass A1 (PROTOCOL.md 4.2) are counted; each is measured on the book before it is applied.

#include <array>
#include <bit>
#include <cstdint>

#include "itchl3/handler.hpp"
#include "itchl3/messages.hpp"

namespace itchl3 {

enum DistanceKind : std::uint8_t {
  kAddNewLevel,       // A or F at a price with no level on its side
  kAddExistingLevel,  // A or F joining a level
  kExecute,           // E or C
  kCancel,            // X
  kDelete,            // D
  kReplaceRemove,     // U, the original order
  kReplaceAdd,        // U, the new order, after the original has gone
  kDistanceKinds
};

inline constexpr const char* kDistanceKindNames[kDistanceKinds] = {
    "add_new_level", "add_existing_level", "execute",    "cancel",
    "delete",        "replace_remove",     "replace_add"};

struct DistanceCounts {
  static constexpr std::uint32_t kCap = 64;  // the last bucket holds 64 levels and more
  std::array<std::array<std::uint64_t, kCap + 1>, kDistanceKinds> by_kind{};
  // Levels on the updated side before the message, by bit width: 0, 1, 2 to 3, 4 to 7, ...
  std::array<std::uint64_t, 33> side_levels{};
  std::uint32_t max_side_levels = 0;  // most levels on one side of one book after any update
  std::uint64_t counted = 0;          // book messages counted; a U once
  std::uint64_t failed_a1 = 0;        // book messages not counted
};

// Call on_payload with each non-empty payload before the handler applies it.
template <class H>
class DistanceRecorder {
 public:
  DistanceRecorder(const H& handler, DistanceCounts& counts) : h_(handler), c_(counts) {}

  void on_payload(std::uint64_t offset, const std::uint8_t* payload, std::size_t len) {
    dispatch(payload, len, offset, *this);
  }

  void operator()(const AddOrder& m) { add(m.h.locate, m.ref, m.side, m.price); }
  void operator()(const AddOrderMpid& m) { add(m.h.locate, m.ref, m.side, m.price); }
  void operator()(const OrderExecuted& m) { remove(kExecute, m.h.locate, m.ref, &m.shares); }
  void operator()(const OrderExecutedWithPrice& m) {
    remove(kExecute, m.h.locate, m.ref, &m.shares);
  }
  void operator()(const OrderCancel& m) { remove(kCancel, m.h.locate, m.ref, &m.shares); }
  void operator()(const OrderDelete& m) { remove(kDelete, m.h.locate, m.ref, nullptr); }
  void operator()(const OrderReplace& m);
  template <class M>
  void operator()(const M&) noexcept {}

 private:
  struct Position {
    std::uint32_t better;  // levels with a strictly better price
    bool exists;           // a level at the price itself
    std::uint32_t size;    // levels on the side
  };

  Position position(std::uint16_t locate, char side, std::uint32_t price) const {
    const auto walk = [price](const auto& levels, bool bid) {
      Position p{0, false, static_cast<std::uint32_t>(levels.size())};
      levels.for_each([&](const Level& l) {
        if (bid ? l.price > price : l.price < price) {
          ++p.better;
          return true;
        }
        p.exists = l.price == price;
        return false;
      });
      return p;
    };
    const auto& book = h_.book(locate);
    return side == 'B' ? walk(book.bids, true) : walk(book.asks, false);
  }

  // The live order of this symbol with this reference and at least these shares, else nullptr.
  const Order* live(std::uint16_t locate, std::uint64_t ref, const std::uint32_t* shares) const {
    const std::uint32_t slot = h_.slot_of(ref);
    if (slot == kNil) return nullptr;
    const Order& o = h_.pool()[slot];
    if (o.locate != locate || (shares != nullptr && *shares > o.shares)) return nullptr;
    return &o;
  }

  void count(DistanceKind kind, std::uint32_t better) {
    ++c_.by_kind[kind][better < DistanceCounts::kCap ? better : DistanceCounts::kCap];
  }
  void count_message(std::uint32_t size_before, std::uint32_t size_after) {
    ++c_.counted;
    ++c_.side_levels[static_cast<std::size_t>(std::bit_width(size_before))];
    if (size_after > c_.max_side_levels) c_.max_side_levels = size_after;
  }

  void add(std::uint16_t locate, std::uint64_t ref, char side, std::uint32_t price) {
    if (h_.slot_of(ref) != kNil) {
      ++c_.failed_a1;
      return;
    }
    if (side != 'B' && side != 'S') return;  // the handler stops the run on it
    const Position p = position(locate, side, price);
    count(p.exists ? kAddExistingLevel : kAddNewLevel, p.better);
    count_message(p.size, p.size + (p.exists ? 0 : 1));
  }

  void remove(DistanceKind kind, std::uint16_t locate, std::uint64_t ref,
              const std::uint32_t* shares) {
    const Order* o = live(locate, ref, shares);
    if (o == nullptr) {
      ++c_.failed_a1;
      return;
    }
    const Position p = position(locate, o->side, o->price);
    count(kind, p.better);
    count_message(p.size, p.size);
  }

  const H& h_;
  DistanceCounts& c_;
};

template <class H>
void DistanceRecorder<H>::operator()(const OrderReplace& m) {
  const Order* o = live(m.h.locate, m.old_ref, nullptr);
  if (o == nullptr || h_.slot_of(m.new_ref) != kNil) {
    ++c_.failed_a1;
    return;
  }
  const Position old_pos = position(m.h.locate, o->side, o->price);
  count(kReplaceRemove, old_pos.better);
  // The new order is measured on the book without the original: if the original was alone in its
  // level, that level is gone by then.
  Position new_pos = position(m.h.locate, o->side, m.price);
  const bool alone = o->prev == kNil && o->next == kNil;
  if (alone && o->price == m.price) {
    new_pos.exists = false;
  } else if (alone && (o->side == 'B' ? o->price > m.price : o->price < m.price)) {
    --new_pos.better;
  }
  count(kReplaceAdd, new_pos.better);
  count_message(old_pos.size, old_pos.size - (alone ? 1 : 0) + (new_pos.exists ? 0 : 1));
}

}  // namespace itchl3
