#pragma once

// The price levels of one side of one book, in three structures with one interface (D009), the
// PriceLevels concept at the end of this file:
//   MapLevels     std::map, the baseline
//   SortedLevels  a sorted array with the best price at the end
//   ArrayLevels   an array indexed by price tick from a base that moves, with a sorted array for
//                 prices outside it

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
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

template <class Side>
class MapLevels {
 public:
  explicit MapLevels(Arena& arena, const LevelsConfig& = {}) : map_(Better{}, Alloc(arena)) {}

  Level* find(std::uint32_t price) noexcept {
    const auto it = map_.find(price);
    return it == map_.end() ? nullptr : &it->second;
  }
  Level& insert(std::uint32_t price) {
    return map_.emplace(price, empty_level(price)).first->second;
  }
  void erase(const Level& level) {
    const std::uint32_t price = level.price;  // a copy: erase frees the node that holds the key
    map_.erase(price);
  }
  const Level* best() const noexcept { return map_.empty() ? nullptr : &map_.begin()->second; }
  template <class F>
  void for_each(F&& f) const {
    for (const auto& [price, level] : map_) {
      if (!f(level)) return;
    }
  }
  std::size_t size() const noexcept { return map_.size(); }
  void clear() noexcept { map_.clear(); }

 private:
  struct Better {
    bool operator()(std::uint32_t a, std::uint32_t b) const noexcept { return Side::better(a, b); }
  };
  using Alloc = ArenaAllocator<std::pair<const std::uint32_t, Level>>;
  std::map<std::uint32_t, Level, Better, Alloc> map_;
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

  // Searches from the best price, where most updates land.
  Level* find(std::uint32_t price) noexcept {
    for (std::uint32_t i = size_; i-- > 0;) {
      if (data_[i].price == price) return &data_[i];
      if (Side::better(price, data_[i].price)) return nullptr;
    }
    return nullptr;
  }

  Level& insert(std::uint32_t price) {
    if (size_ == capacity_) grow();
    std::uint32_t i = size_;
    while (i > 0 && Side::better(data_[i - 1].price, price)) --i;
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
    if (data_ != nullptr) arena_->deallocate(data_, capacity_ * sizeof(Level));
    data_ = nullptr;
    size_ = capacity_ = 0;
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
  void grow() {
    const std::uint32_t capacity = capacity_ == 0 ? 8 : capacity_ * 2;
    Level* data = arena_->allocate_objects<Level>(capacity);
    if (size_ > 0) std::memcpy(data, data_, size_ * sizeof(Level));
    if (data_ != nullptr) arena_->deallocate(data_, capacity_ * sizeof(Level));
    data_ = data;
    capacity_ = capacity;
  }

  Arena* arena_;
  Level* data_ = nullptr;
  std::uint32_t size_ = 0;
  std::uint32_t capacity_ = 0;
};

// Ticks: below 1.0000 every price unit is a tick; from 1.0000 on, a tick is 0.0100, the smallest
// increment Regulation NMS Rule 612 allows there. A price at or above 1.0000 that is not a whole
// cent has no tick and lives in the sorted array, as do prices outside the window.
template <class Side>
class ArrayLevels {
 public:
  static constexpr std::uint32_t kNoTick = UINT32_MAX;

  explicit ArrayLevels(Arena& arena, const LevelsConfig& config = {}) noexcept
      : arena_(&arena), outside_(arena), width_(config.window) {}
  ArrayLevels(ArrayLevels&& o) noexcept
      : arena_(o.arena_),
        outside_(std::move(o.outside_)),
        width_(o.width_),
        slots_(std::exchange(o.slots_, nullptr)),
        base_(o.base_),
        in_window_(o.in_window_),
        best_(o.best_) {}
  ArrayLevels(const ArrayLevels&) = delete;
  ArrayLevels& operator=(const ArrayLevels&) = delete;
  ArrayLevels& operator=(ArrayLevels&&) = delete;
  ~ArrayLevels() { clear(); }

  static constexpr std::uint32_t tick(std::uint32_t price) noexcept {
    if (price < 10'000) return price;
    if ((price - 10'000) % 100 != 0) return kNoTick;
    return 10'000 + (price - 10'000) / 100;
  }
  static constexpr std::uint32_t price_of(std::uint32_t t) noexcept {
    return t < 10'000 ? t : 10'000 + (t - 10'000) * 100;
  }

  Level* find(std::uint32_t price) noexcept {
    const std::uint32_t t = tick(price);
    if (inside(t)) {
      Slot& s = slots_[t - base_];
      return s.used ? &s.level : nullptr;
    }
    return outside_.find(price);
  }

  Level& insert(std::uint32_t price) {
    const std::uint32_t t = tick(price);
    if (t != kNoTick && in_window_ == 0) rebase(t);
    if (!inside(t)) return outside_.insert(price);
    const std::uint32_t i = t - base_;
    slots_[i].used = true;
    slots_[i].level = empty_level(price);
    ++in_window_;
    if (best_ == kNil || better_slot(i, best_)) best_ = i;
    return slots_[i].level;
  }

  // A level in the window by its tick, one in the sorted array at its position.
  void erase(const Level& level) noexcept {
    const std::uint32_t t = tick(level.price);
    if (!inside(t)) {
      outside_.erase(level);
      return;
    }
    const std::uint32_t i = t - base_;
    slots_[i].used = false;
    if (--in_window_ == 0) {
      best_ = kNil;
    } else if (i == best_) {
      do best_ = worse(best_);
      while (!slots_[best_].used);
    }
  }

  const Level* best() const noexcept {
    const Level* w = best_ == kNil ? nullptr : &slots_[best_].level;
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
          o == 0 || (w != kNil && Side::better(slots_[w].level.price, outside_.at(o - 1).price));
      if (take_window) {
        if (!f(slots_[w].level)) return;
        w = next_used(w);
      } else {
        if (!f(outside_.at(o - 1))) return;
        --o;
      }
    }
  }

  std::size_t size() const noexcept { return in_window_ + outside_.size(); }

  void clear() noexcept {
    if (slots_ != nullptr) arena_->deallocate(slots_, width_ * sizeof(Slot));
    slots_ = nullptr;
    in_window_ = 0;
    best_ = kNil;
    outside_.clear();
  }

 private:
  struct Slot {
    Level level;
    bool used;
  };

  // Higher ticks are better for bids, lower ticks for asks.
  static constexpr bool kHigherIsBetter = Side::better(2, 1);

  bool inside(std::uint32_t t) const noexcept {
    return slots_ != nullptr && t != kNoTick && t >= base_ && t - base_ < width_;
  }
  bool better_slot(std::uint32_t a, std::uint32_t b) const noexcept {
    return kHigherIsBetter ? a > b : a < b;
  }
  std::uint32_t worse(std::uint32_t i) const noexcept { return kHigherIsBetter ? i - 1 : i + 1; }
  std::uint32_t next_used(std::uint32_t i) const noexcept {
    for (std::uint32_t seen = 0; seen < width_; ++seen) {
      if ((kHigherIsBetter && i == 0) || (!kHigherIsBetter && i + 1 == width_)) return kNil;
      i = worse(i);
      if (slots_[i].used) return i;
    }
    return kNil;
  }

  // Centres the empty window on tick t and moves in the levels of the sorted array that fall in
  // it, so that a price lives in the window exactly when its tick is inside the window.
  void rebase(std::uint32_t t) {
    if (slots_ == nullptr) {
      slots_ = arena_->allocate_objects<Slot>(width_);
      for (std::uint32_t i = 0; i < width_; ++i) slots_[i].used = false;
    }
    base_ = t >= width_ / 2 ? t - width_ / 2 : 0;
    outside_.extract_if([this](const Level& l) { return inside(tick(l.price)); },
                        [this](const Level& l) {
                          const std::uint32_t i = tick(l.price) - base_;
                          slots_[i].used = true;
                          slots_[i].level = l;
                          ++in_window_;
                          if (best_ == kNil || better_slot(i, best_)) best_ = i;
                        });
  }

  Arena* arena_;
  SortedLevels<Side> outside_;
  std::uint32_t width_;
  Slot* slots_ = nullptr;
  std::uint32_t base_ = 0;
  std::uint32_t in_window_ = 0;
  std::uint32_t best_ = kNil;  // slot of the best level in the window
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
