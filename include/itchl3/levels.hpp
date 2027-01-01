#pragma once

// The price levels of one side of one book, in three structures with one interface (D009), the
// PriceLevels concept at the end of this file:
//   MapLevels     std::map, the baseline
//   SortedLevels  a sorted array with the best price at the end
//   ArrayLevels   an array indexed by price tick around the best price, with a sorted array for
//                 prices outside it

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "itchl3/arena.hpp"
#include "itchl3/orders.hpp"

namespace itchl3 {

struct Level {
  std::uint32_t price;
  std::uint32_t count;  // orders in the queue
  std::uint64_t total;  // their shares
  std::uint32_t head;   // pool slots of the first and last order
  std::uint32_t tail;
};

struct BidSide {
  static constexpr bool better(std::uint32_t a, std::uint32_t b) noexcept { return a > b; }
};
struct AskSide {
  static constexpr bool better(std::uint32_t a, std::uint32_t b) noexcept { return a < b; }
};

inline Level empty_level(std::uint32_t price) noexcept { return {price, 0, 0, kNil, kNil}; }

// What a level structure may be configured with; each takes what applies to it.
struct LevelsConfig {
  std::uint32_t window = 256;  // ArrayLevels: the width of the window in ticks
};

// The map is made by the first insert and destroyed by clear: MSVC's std::map takes a node from
// the arena when it is made, and a book holds two level structures for each of 65,536 locates and
// resets the arena after clearing them.
template <class Side>
class MapLevels {
 public:
  explicit MapLevels(Arena& arena, const LevelsConfig& = {}) noexcept : arena_(&arena) {}

  Level* find(std::uint32_t price) noexcept {
    if (!map_) return nullptr;
    const auto it = map_->find(price);
    return it == map_->end() ? nullptr : &it->second;
  }
  Level& insert(std::uint32_t price) {
    if (!map_) map_.emplace(Better{}, Alloc(*arena_));
    return map_->emplace(price, empty_level(price)).first->second;
  }
  void erase(const Level& level) {
    const std::uint32_t price = level.price;  // a copy: erase frees the node that holds the key
    map_->erase(price);
  }
  const Level* best() const noexcept {
    return !map_ || map_->empty() ? nullptr : &map_->begin()->second;
  }
  template <class F>
  void for_each(F&& f) const {
    if (!map_) return;
    for (const auto& [price, level] : *map_) {
      if (!f(level)) return;
    }
  }
  std::size_t size() const noexcept { return map_ ? map_->size() : 0; }
  void clear() noexcept { map_.reset(); }

 private:
  struct Better {
    bool operator()(std::uint32_t a, std::uint32_t b) const noexcept { return Side::better(a, b); }
  };
  using Alloc = ArenaAllocator<std::pair<const std::uint32_t, Level>>;
  Arena* arena_;
  std::optional<std::map<std::uint32_t, Level, Better, Alloc>> map_;
};

template <class Side>
class SortedLevels {
 public:
  explicit SortedLevels(Arena& arena, const LevelsConfig& = {}) noexcept : arena_(&arena) {}
  SortedLevels(SortedLevels&& o) noexcept
      : arena_(o.arena_),
        data_(std::exchange(o.data_, nullptr)),
        size_(std::exchange(o.size_, 0)),
        capacity_(std::exchange(o.capacity_, 0)) {}
  SortedLevels(const SortedLevels&) = delete;
  SortedLevels& operator=(const SortedLevels&) = delete;
  SortedLevels& operator=(SortedLevels&&) = delete;
  ~SortedLevels() { clear(); }

  Level* find(std::uint32_t price) noexcept {
    if (size_ == 0) return nullptr;
    Level* const l = data_ + size_ - 1 - better_than(price);  // the last of those ahead, or a level
    return l >= data_ && l->price == price ? l : nullptr;
  }

  Level& insert(std::uint32_t price) {
    reserve(size_ + 1);
    const std::uint32_t i = size_ - better_than(price);
    std::memmove(data_ + i + 1, data_ + i, (size_ - i) * sizeof(Level));
    ++size_;
    return data_[i] = empty_level(price);
  }

  // At the level's position, with no search.
  void erase(const Level& level) noexcept {
    const auto i = static_cast<std::uint32_t>(&level - data_);
    std::memmove(data_ + i, data_ + i + 1, (size_ - i - 1) * sizeof(Level));
    --size_;
  }

  const Level* best() const noexcept { return size_ == 0 ? nullptr : &data_[size_ - 1]; }
  template <class F>
  void for_each(F&& f) const {
    for (std::uint32_t i = size_; i-- > 0;) {
      if (!f(data_[i])) return;
    }
  }
  std::size_t size() const noexcept { return size_; }
  void clear() noexcept {
    give_back();
    data_ = nullptr;
    size_ = capacity_ = 0;
  }

  // Room for n levels, so that inserts up to n levels allocate nothing: with those ahead 10, 20, 40
  // and so on, as many as the arena's blocks of 256, 512 and 1,024 bytes hold.
  void reserve(std::uint32_t n) {
    if (n <= capacity_) return;
    std::uint32_t all = 10;
    while (all < kAhead + n) all *= 2;
    reallocate(all - kAhead);
  }
  // For ArrayLevels: the level at position i, 0 being the worst.
  const Level& at(std::uint32_t i) const noexcept { return data_[i]; }
  // Removes the levels for which pred(level) is true, after passing each to take(level).
  template <class Pred, class Take>
  void extract_if(Pred&& pred, Take&& take) noexcept {
    std::uint32_t out = 0;
    for (std::uint32_t i = 0; i < size_; ++i) {
      if (pred(data_[i])) {
        take(data_[i]);
      } else {
        data_[out++] = data_[i];
      }
    }
    size_ = out;
  }

 private:
  // The levels ahead of the first one, whose price is better than none.
  static constexpr std::uint32_t kAhead = 3;
  static constexpr std::uint32_t kWorst = Side::better(1, 0) ? 0 : UINT32_MAX;

  // How many levels have a better price, counted kAhead at a time from the best, where most updates
  // land. Those ahead of the first level end the count. A search that stops at the level itself
  // ends at a branch that the processor cannot guess, and waits there for the order's price (D076).
  std::uint32_t better_than(std::uint32_t price) const noexcept {
    std::uint32_t found = 0;
    for (const Level* end = data_ + size_;; end -= kAhead) {
      std::uint32_t better = 0;
      for (std::uint32_t k = 1; k <= kAhead; ++k) {
        better += Side::better((end - k)->price, price) ? 1u : 0u;
      }
      found += better;
      if (better < kAhead) return found;
    }
  }

  void reallocate(std::uint32_t capacity) {
    Level* data = arena_->allocate_objects<Level>(kAhead + capacity) + kAhead;
    std::fill(data - kAhead, data, empty_level(kWorst));
    if (size_ > 0) std::memcpy(data, data_, size_ * sizeof(Level));
    give_back();
    data_ = data;
    capacity_ = capacity;
  }
  void give_back() noexcept {
    if (data_ != nullptr) {
      arena_->deallocate(data_ - kAhead, (kAhead + capacity_) * sizeof(Level));
    }
  }

  Arena* arena_;
  Level* data_ = nullptr;  // behind the kAhead levels at the start of its block
  std::uint32_t size_ = 0;
  std::uint32_t capacity_ = 0;
};

// Ticks: below 1.0000 every price unit is a tick; from 1.0000 on, a tick is 0.0100, the smallest
// increment Regulation NMS Rule 612 allows there. A price at or above 1.0000 that is not a whole
// cent has no tick and lives in the sorted array, as do prices outside the window.
//
// The window holds the levels whose ticks lie in [base, base + width), a mask marking the slots in
// use. When a level is inserted and the side's best price then lies outside the middle half of the
// window, the window first recentres on the best: its levels that fall outside move to the sorted
// array, and the sorted array's levels inside the new window move in. An erase moves nothing, so
// that erase never allocates; the next insert on the side catches up.
template <class Side>
class ArrayLevels {
 public:
  static constexpr std::uint32_t kNoTick = UINT32_MAX;
  static constexpr std::uint32_t kMaxWidth = 256;  // the bits of the mask

  explicit ArrayLevels(Arena& arena, const LevelsConfig& config = {})
      : arena_(&arena), outside_(arena), width_(config.window) {
    if (width_ == 0 || width_ > kMaxWidth) {
      throw std::invalid_argument("ArrayLevels window of " + std::to_string(width_) +
                                  " ticks; expected 1 to " + std::to_string(kMaxWidth));
    }
  }
  ArrayLevels(ArrayLevels&& o) noexcept
      : arena_(o.arena_),
        outside_(std::move(o.outside_)),
        width_(o.width_),
        slots_(std::exchange(o.slots_, nullptr)),
        used_(std::exchange(o.used_, {})),
        base_(o.base_),
        in_window_(std::exchange(o.in_window_, 0)),
        best_(std::exchange(o.best_, kNil)),
        recentrings_(o.recentrings_) {}
  ArrayLevels(const ArrayLevels&) = delete;
  ArrayLevels& operator=(const ArrayLevels&) = delete;
  ArrayLevels& operator=(ArrayLevels&&) = delete;
  ~ArrayLevels() { clear(); }

  static constexpr std::uint32_t tick(std::uint32_t price) noexcept {
    if (price < 10'000) return price;
    if ((price - 10'000) % 100 != 0) return kNoTick;
    return 10'000 + (price - 10'000) / 100;
  }
  // The tick of the price, or of the whole cent below it.
  static constexpr std::uint32_t tick_at_or_below(std::uint32_t price) noexcept {
    return price < 10'000 ? price : 10'000 + (price - 10'000) / 100;
  }

  Level* find(std::uint32_t price) noexcept {
    const std::uint32_t t = tick(price);
    if (inside(t)) {
      const std::uint32_t i = t - base_;
      return used(i) ? &slots_[i] : nullptr;
    }
    return outside_.find(price);
  }

  Level& insert(std::uint32_t price) {
    const Level* b = best();
    const std::uint32_t best_price =
        b == nullptr || Side::better(price, b->price) ? price : b->price;
    const std::uint32_t centre = tick_at_or_below(best_price);
    if (!central(centre)) recentre(centre);
    const std::uint32_t t = tick(price);
    if (!inside(t)) return outside_.insert(price);
    const std::uint32_t i = t - base_;
    mark(i);
    ++in_window_;
    if (best_ == kNil || better_slot(i, best_)) best_ = i;
    return slots_[i] = empty_level(price);
  }

  // A level in the window by its tick, one in the sorted array at its position.
  void erase(const Level& level) noexcept {
    const std::uint32_t t = tick(level.price);
    if (!inside(t)) {
      outside_.erase(level);
      return;
    }
    const std::uint32_t i = t - base_;
    unmark(i);
    --in_window_;
    if (i == best_) best_ = next_used(i);
  }

  const Level* best() const noexcept {
    const Level* w = best_ == kNil ? nullptr : &slots_[best_];
    const Level* o = outside_.best();
    if (w == nullptr) return o;
    if (o == nullptr) return w;
    return Side::better(o->price, w->price) ? o : w;
  }

  // Merges the window and the sorted array, best price first.
  template <class F>
  void for_each(F&& f) const {
    std::uint32_t w = best_;
    std::uint32_t o = static_cast<std::uint32_t>(outside_.size());
    while (w != kNil || o > 0) {
      const bool take_window =
          o == 0 || (w != kNil && Side::better(slots_[w].price, outside_.at(o - 1).price));
      if (take_window) {
        if (!f(slots_[w])) return;
        w = next_used(w);
      } else {
        if (!f(outside_.at(o - 1))) return;
        --o;
      }
    }
  }

  std::size_t size() const noexcept { return in_window_ + outside_.size(); }

  void clear() noexcept {
    if (slots_ != nullptr) arena_->deallocate(slots_, width_ * sizeof(Level));
    slots_ = nullptr;
    used_ = {};
    in_window_ = 0;
    best_ = kNil;
    outside_.clear();
  }

  // Whether a level at this price lives in the window.
  bool in_window(std::uint32_t price) const noexcept { return inside(tick(price)); }
  // How many times the window was placed or moved.
  std::uint64_t recentrings() const noexcept { return recentrings_; }

 private:
  static constexpr std::uint32_t kWords = kMaxWidth / 64;
  using Mask = std::array<std::uint64_t, kWords>;
  // Higher ticks are better for bids, lower ticks for asks.
  static constexpr bool kHigherIsBetter = Side::better(2, 1);

  bool inside(std::uint32_t t) const noexcept {
    return slots_ != nullptr && t != kNoTick && t >= base_ && t - base_ < width_;
  }
  // Whether tick t lies in the middle half of the window, or below it where the base is 0 and the
  // window can move no lower.
  bool central(std::uint32_t t) const noexcept {
    return slots_ != nullptr && (t >= base_ + width_ / 4 || base_ == 0) &&
           t < base_ + width_ - width_ / 4;
  }
  bool better_slot(std::uint32_t a, std::uint32_t b) const noexcept {
    return kHigherIsBetter ? a > b : a < b;
  }

  static void set(Mask& m, std::uint32_t i) noexcept { m[i / 64] |= std::uint64_t{1} << (i % 64); }
  bool used(std::uint32_t i) const noexcept { return (used_[i / 64] >> (i % 64)) & 1; }
  void mark(std::uint32_t i) noexcept { set(used_, i); }
  void unmark(std::uint32_t i) noexcept { used_[i / 64] &= ~(std::uint64_t{1} << (i % 64)); }
  // The highest used slot below i (i at most kMaxWidth), or kNil.
  std::uint32_t used_below(std::uint32_t i) const noexcept {
    for (std::uint32_t w = (i + 63) / 64; w-- > 0;) {
      std::uint64_t bits = used_[w];
      if (w == i / 64) bits &= (std::uint64_t{1} << (i % 64)) - 1;
      if (bits != 0) return w * 64 + 63 - static_cast<std::uint32_t>(std::countl_zero(bits));
    }
    return kNil;
  }
  // The lowest used slot at or above i, or kNil.
  std::uint32_t used_from(std::uint32_t i) const noexcept {
    for (std::uint32_t w = i / 64; w < kWords; ++w) {
      std::uint64_t bits = used_[w];
      if (w == i / 64) bits &= ~std::uint64_t{0} << (i % 64);
      if (bits != 0) return w * 64 + static_cast<std::uint32_t>(std::countr_zero(bits));
    }
    return kNil;
  }
  // The used slot after slot i from the best price to the worst, the best if i is kNil; or kNil.
  std::uint32_t next_used(std::uint32_t i) const noexcept {
    if constexpr (kHigherIsBetter) {
      return used_below(i == kNil ? kMaxWidth : i);
    } else {
      return used_from(i == kNil ? 0 : i + 1);
    }
  }
  template <class F>
  void for_each_used(F&& f) const {
    for (std::uint32_t w = 0; w < kWords; ++w) {
      for (std::uint64_t bits = used_[w]; bits != 0; bits &= bits - 1) {
        f(w * 64 + static_cast<std::uint32_t>(std::countr_zero(bits)));
      }
    }
  }

  // Places the window with tick t in its middle. Both allocations come before any level moves, so
  // a CapacityError leaves the levels where they were.
  void recentre(std::uint32_t t) {
    const std::uint32_t base = t >= width_ / 2 ? t - width_ / 2 : 0;
    const auto stays = [&](std::uint32_t i) {
      return base_ + i >= base && base_ + i - base < width_;
    };
    std::uint32_t leaving = 0;
    for_each_used([&](std::uint32_t i) {
      if (!stays(i)) ++leaving;
    });
    outside_.reserve(static_cast<std::uint32_t>(outside_.size()) + leaving);
    if (slots_ == nullptr) slots_ = arena_->allocate_objects<Level>(width_);
    Mask used{};
    for_each_used([&](std::uint32_t i) {
      if (stays(i)) {
        set(used, base_ + i - base);
      } else {
        outside_.insert(slots_[i].price) = slots_[i];
      }
    });
    // The slots the old and the new window share move together; memmove allows the overlap.
    const std::uint32_t lo = (std::max)(base, base_), hi = (std::min)(base, base_) + width_;
    if (lo < hi) {
      std::memmove(slots_ + (lo - base), slots_ + (lo - base_), (hi - lo) * sizeof(Level));
    }
    used_ = used;
    base_ = base;
    in_window_ -= leaving;
    outside_.extract_if([this](const Level& l) { return inside(tick(l.price)); },
                        [this](const Level& l) {
                          const std::uint32_t i = tick(l.price) - base_;
                          mark(i);
                          slots_[i] = l;
                          ++in_window_;
                        });
    best_ = next_used(kNil);
    ++recentrings_;
  }

  Arena* arena_;
  SortedLevels<Side> outside_;
  std::uint32_t width_;
  Level* slots_ = nullptr;  // width_ levels by tick from base_; those marked in used_ are live
  Mask used_{};
  std::uint32_t base_ = 0;
  std::uint32_t in_window_ = 0;
  std::uint32_t best_ = kNil;  // slot of the best level in the window
  std::uint64_t recentrings_ = 0;
};

// What a book needs of one side's levels. find(price) returns the level or nullptr; insert(price)
// adds an empty level at a price that has none; erase(level) removes a level that find or insert
// returned; best() returns the best level or nullptr; for_each(f) calls f(const Level&) from the
// best price to the worst while f returns true; size() counts the levels; clear() removes them
// all. insert and erase invalidate pointers to levels.
template <class L>
concept PriceLevels =
    std::constructible_from<L, Arena&, const LevelsConfig&> && std::move_constructible<L> &&
    requires(L& l, const L& c, std::uint32_t price, const Level& level,
             bool (&visit)(const Level&)) {
      { l.find(price) } -> std::same_as<Level*>;
      { l.insert(price) } -> std::same_as<Level&>;
      { l.erase(level) } -> std::same_as<void>;
      { c.best() } -> std::same_as<const Level*>;
      { c.size() } -> std::same_as<std::size_t>;
      { l.clear() } -> std::same_as<void>;
      c.for_each(visit);
    };

// A book's two sides in one structure family.
template <template <class> class L>
concept PriceLevelsFamily = PriceLevels<L<BidSide>> && PriceLevels<L<AskSide>>;

static_assert(PriceLevelsFamily<MapLevels>);
static_assert(PriceLevelsFamily<SortedLevels>);
static_assert(PriceLevelsFamily<ArrayLevels>);

}  // namespace itchl3
