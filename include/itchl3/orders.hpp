#pragma once

// Orders in a pool, found through an open-addressing index (D007).

#include <algorithm>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "itchl3/arena.hpp"

namespace itchl3 {

inline constexpr std::uint32_t kNil = UINT32_MAX;

struct Order {
  std::uint64_t ref;
  std::uint32_t price;
  std::uint32_t shares;
  std::uint32_t prev;  // pool slots of the neighbours in the queue of the order's level
  std::uint32_t next;
  std::uint16_t locate;
  char side;  // 'B' or 'S'
};
static_assert(sizeof(Order) == 32);

// A fixed array of orders with a free list; slots never move, so queues link them by slot. Its
// memory is taken in 2 MiB pages and touched in the constructor.
class OrderPool {
 public:
  explicit OrderPool(std::uint32_t capacity)
      : memory_(std::size_t{capacity} * sizeof(Order), true),
        orders_(reinterpret_cast<Order*>(memory_.data())),
        capacity_(capacity) {}

  std::uint32_t allocate() {
    std::uint32_t slot = kNil;
    if (free_ != kNil) {
      slot = free_;
      free_ = orders_[slot].next;
    } else if (fresh_ < capacity_) {
      slot = fresh_++;  // slots never used before are taken in order
    } else {
      throw CapacityError("order pool of " + std::to_string(capacity_) + " orders is full");
    }
    if (++live_ > peak_) peak_ = live_;
    return slot;
  }

  void release(std::uint32_t slot) noexcept {
    orders_[slot].next = free_;
    free_ = slot;
    --live_;
  }

  // After releasing a slot taken by mistake: the peak goes back to what it was before.
  void restore_peak(std::uint32_t peak) noexcept { peak_ = peak; }

  void reset() noexcept {
    free_ = kNil;
    fresh_ = 0;
    live_ = 0;
    peak_ = 0;
  }

  Order& operator[](std::uint32_t slot) noexcept { return orders_[slot]; }
  const Order& operator[](std::uint32_t slot) const noexcept { return orders_[slot]; }
  std::uint32_t live() const noexcept { return live_; }
  std::uint32_t peak() const noexcept { return peak_; }
  std::uint32_t capacity() const noexcept { return capacity_; }

 private:
  HugeMemory memory_;
  Order* orders_;
  std::uint32_t capacity_;
  std::uint32_t fresh_ = 0;
  std::uint32_t free_ = kNil;
  std::uint32_t live_ = 0;
  std::uint32_t peak_ = 0;
};

// Order reference to pool slot: linear probing, Fibonacci hashing, backward-shift deletion. Its
// memory is taken in 2 MiB pages and touched in the constructor.
class OrderIndex {
 public:
  // slots must be a power of two of at least 8; the index holds at most 7/8 of them, so every probe
  // run ends at an empty slot.
  explicit OrderIndex(std::uint32_t slots)
      : memory_(std::size_t{slots} * sizeof(Slot), true),
        slots_(reinterpret_cast<Slot*>(memory_.data())),
        mask_(slots - 1),
        shift_(64 - static_cast<unsigned>(std::countr_zero(slots))),
        limit_(slots - slots / 8) {
    if (slots < 8 || (slots & (slots - 1)) != 0) {
      throw std::invalid_argument("index slots must be a power of two of at least 8");
    }
  }

  // Where a reference is, or would go: the position of its entry, or of the empty slot that ends
  // its probe run, and the pool slot it maps to, kNil if it is absent.
  struct Probe {
    std::uint32_t pos;
    std::uint32_t value;
  };

  // One search, whose answer insert_at and erase_at use as long as the index does not change.
  Probe find_slot(std::uint64_t ref) const noexcept {
    for (std::uint32_t i = home(ref);; i = (i + 1) & mask_) {
      const Slot& s = slots_[i];
      if (s.value_plus1 == 0) return {i, kNil};
      if (s.key == ref) return {i, s.value_plus1 - 1};
    }
  }

  // The slot of the live order with this reference, or kNil.
  std::uint32_t find(std::uint64_t ref) const noexcept { return find_slot(ref).value; }

  // Starts loading the slot where a search for this reference begins.
  void prefetch(std::uint64_t ref) const noexcept { __builtin_prefetch(&slots_[home(ref)]); }

  // Throws CapacityError unless one more reference fits.
  void ensure_room() const {
    if (size_ + 1 > limit_) {
      throw CapacityError("order index of " + std::to_string(mask_ + 1u) + " slots is full");
    }
  }

  // Adds an absent reference where find_slot found room for it; ensure_room must have passed.
  void insert_at(Probe at, std::uint64_t ref, std::uint32_t value) noexcept {
    slots_[at.pos] = {ref, value + 1, 0};
    ++size_;
  }

  // The reference must not be in the index.
  void insert(std::uint64_t ref, std::uint32_t value) {
    ensure_room();
    insert_at(find_slot(ref), ref, value);
  }

  // Removes the entry where find_slot found a present reference.
  void erase_at(Probe at) noexcept {
    std::uint32_t i = at.pos;
    // Move later entries of the probe run back into the hole while that keeps them reachable.
    for (std::uint32_t j = (i + 1) & mask_; slots_[j].value_plus1 != 0; j = (j + 1) & mask_) {
      const std::uint32_t k = home(slots_[j].key);
      if (((j - k) & mask_) >= ((j - i) & mask_)) {
        slots_[i] = slots_[j];
        i = j;
      }
    }
    slots_[i] = {};
    --size_;
  }

  // The reference must be in the index.
  void erase(std::uint64_t ref) noexcept { erase_at(find_slot(ref)); }

  void clear() noexcept {
    std::fill(slots_, slots_ + mask_ + 1, Slot{});
    size_ = 0;
  }

  std::uint32_t size() const noexcept { return size_; }
  std::uint32_t slots() const noexcept { return mask_ + 1; }
  static constexpr std::size_t bytes_per_slot() noexcept { return sizeof(Slot); }

 private:
  struct Slot {
    std::uint64_t key;
    std::uint32_t value_plus1;  // 0 marks an empty slot; mapped memory starts empty
    std::uint32_t pad;
  };

  std::uint32_t home(std::uint64_t ref) const noexcept {
    return static_cast<std::uint32_t>((ref * 0x9E3779B97F4A7C15u) >> shift_);
  }

  HugeMemory memory_;
  Slot* slots_;
  std::uint32_t mask_;
  unsigned shift_;
  std::uint32_t limit_;
  std::uint32_t size_ = 0;
};

}  // namespace itchl3
