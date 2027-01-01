#pragma once

// Orders in a pool, found through an open-addressing index (D007) or a paged one (D026, D074).

#include <algorithm>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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
// memory is taken in 2 MiB pages and, prefaulted, written in the constructor (HugeMemory).
class OrderPool {
 public:
  explicit OrderPool(std::uint32_t capacity, bool prefault = true)
      : memory_("order pool", std::size_t{capacity} * sizeof(Order), prefault),
        orders_(memory_.objects<Order>(capacity)),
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

// Order reference to pool slot: linear probing, Fibonacci hashing, backward-shift deletion.
// Prefaulted, it takes all its slots in the constructor, in 2 MiB pages it writes there, and no
// message pays for a move. Otherwise it starts small and doubles when half full, so its memory
// follows the live orders (D051).
class OrderIndex {
 public:
  static constexpr std::uint32_t kFirstSlots = std::uint32_t{1} << 12;

  // slots, the most the index takes, must be a power of two of at least 8; it holds at most 7/8 of
  // them, so every probe run ends at an empty slot.
  explicit OrderIndex(std::uint32_t slots, bool prefault = true)
      : max_slots_(checked(slots)), prefault_(prefault), memory_(table(first_slots())) {
    use(first_slots());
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

  // Makes room for one more reference, which find_slot found absent at `at`, and returns where it
  // goes: `at`, or its new position if the index doubled. Throws CapacityError, with nothing
  // changed, if the index is full or the memory for twice its slots cannot be mapped.
  [[nodiscard]] Probe ensure_room(Probe at, std::uint64_t ref) {
    if (size_ + 1 > limit_) [[unlikely]]
      return grow(ref);
    return at;
  }

  // Adds an absent reference where ensure_room found room for it.
  void insert_at(Probe at, std::uint64_t ref, std::uint32_t value) noexcept {
    slots_[at.pos] = {ref, value + 1, 0};
    ++size_;
  }

  // The reference must not be in the index.
  void insert(std::uint64_t ref, std::uint32_t value) {
    insert_at(ensure_room(find_slot(ref), ref), ref, value);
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

  // Empties the index, which keeps the slots it has grown to.
  void clear() noexcept {
    std::fill(slots_, slots_ + mask_ + 1, Slot{});
    size_ = 0;
  }

  std::uint32_t size() const noexcept { return size_; }
  std::uint32_t slots() const noexcept { return mask_ + 1; }
  static constexpr std::size_t bytes_per_slot() noexcept { return sizeof(Slot); }
  // Of the slots it has now; while it doubles, the smaller table stands beside the larger.
  std::uint64_t bytes() const noexcept { return std::uint64_t{mask_ + 1u} * sizeof(Slot); }

 private:
  struct Slot {
    std::uint64_t key;
    std::uint32_t value_plus1;  // 0 marks an empty slot; value-initialised slots are empty
    std::uint32_t pad;
  };

  static std::uint32_t checked(std::uint32_t slots) {
    if (slots < 8 || (slots & (slots - 1)) != 0) {
      throw std::invalid_argument("index slots must be a power of two of at least 8, not " +
                                  std::to_string(slots));
    }
    return slots;
  }

  std::uint32_t first_slots() const noexcept {
    return prefault_ ? max_slots_ : (std::min)(max_slots_, kFirstSlots);
  }

  HugeMemory table(std::uint32_t slots) const {
    return {"order index", std::size_t{slots} * sizeof(Slot), prefault_};
  }

  // Starts an empty table of this many slots in memory_.
  void use(std::uint32_t slots) {
    slots_ = memory_.objects<Slot>(slots);
    mask_ = slots - 1;
    shift_ = 64 - static_cast<unsigned>(std::countr_zero(slots));
    limit_ = slots == max_slots_ ? slots - slots / 8 : slots / 2;
  }

  // Moves every entry to a table of twice the slots and returns where ref goes in it. In
  // src/orders.cpp, so that the path of a message holds no more than the call.
  Probe grow(std::uint64_t ref);

  std::uint32_t home(std::uint64_t ref) const noexcept {
    return static_cast<std::uint32_t>((ref * 0x9E3779B97F4A7C15u) >> shift_);
  }

  std::uint32_t max_slots_;
  bool prefault_;
  HugeMemory memory_;
  Slot* slots_ = nullptr;
  std::uint32_t mask_ = 0;
  unsigned shift_ = 0;
  std::uint32_t limit_ = 0;
  std::uint32_t size_ = 0;
};

// Order reference to pool slot, read directly from pages of 512 references (D026): a page table
// for the references below a cap, pages taken from a pool fixed at start, and a count of live
// entries per page. A page goes back to the pool when its last entry is erased, so a page taken
// from the pool is already empty. Its memory is taken in 2 MiB pages and, prefaulted, written in
// the constructor (HugeMemory).
class PagedOrderIndex {
 public:
  // The page size that took the fewest peak bytes on the main file of 2019-12-30
  // (bench-results/v3-dev/RESULTS.md, step 1).
  static constexpr unsigned kPageShift = 9;
  static constexpr std::uint64_t kPageRefs = std::uint64_t{1} << kPageShift;
  // Page table entries and page numbers fit 32 bits.
  static constexpr std::uint64_t kMaxCap = std::uint64_t{1} << (32 + kPageShift);
  static constexpr std::uint32_t kMaxPages = UINT32_MAX - 1;

  // References from 0 to max_ref - 1; at most pages pages hold a live entry at once.
  PagedOrderIndex(std::uint64_t max_ref, std::uint32_t pages, bool prefault = true)
      : max_ref_(checked(max_ref, pages)),
        table_memory_("order index page table", table_entries(max_ref) * sizeof(std::uint32_t),
                      prefault),
        table_(table_memory_.objects<std::uint32_t>(table_entries(max_ref))),
        page_memory_("order index pages", std::size_t{pages} * kPageRefs * sizeof(std::uint32_t),
                     prefault),
        entries_(page_memory_.objects<std::uint32_t>(std::size_t{pages} * kPageRefs)),
        page_info_memory_("order index page counts", std::size_t{pages} * sizeof(PageInfo),
                          prefault),
        info_(page_info_memory_.objects<PageInfo>(pages)),
        pages_(pages) {}

  // Where a reference is: the reference itself, and the pool slot it maps to, kNil if it is
  // absent. A reference at or above the cap is absent.
  struct Probe {
    std::uint64_t ref;
    std::uint32_t value;
  };

  Probe find_slot(std::uint64_t ref) const noexcept {
    if (ref >= max_ref_) return {ref, kNil};
    const std::uint32_t page = table_[ref >> kPageShift];
    if (page == 0) return {ref, kNil};
    return {ref, entries_[entry(page - 1, ref)] - 1};  // 0, an empty entry, gives kNil
  }

  // The slot of the live order with this reference, or kNil.
  std::uint32_t find(std::uint64_t ref) const noexcept { return find_slot(ref).value; }

  // Returns `at` if this reference can be added: it is below the cap, and its page is in use or a
  // page is free. Throws CapacityError otherwise.
  [[nodiscard]] Probe ensure_room(Probe at, std::uint64_t ref) const {
    if (ref >= max_ref_) {
      throw CapacityError("order reference " + std::to_string(ref) +
                          " is at or above the order index's cap of " + std::to_string(max_ref_));
    }
    if (table_[ref >> kPageShift] == 0 && free_count_ == 0 && fresh_ == pages_) {
      throw CapacityError("order index of " + std::to_string(pages_) + " pages is full");
    }
    return at;
  }

  // Adds an absent reference; ensure_room must have passed for it.
  void insert_at(Probe, std::uint64_t ref, std::uint32_t value) noexcept {
    std::uint32_t& t = table_[ref >> kPageShift];
    if (t == 0) {
      const std::uint32_t page = free_count_ > 0 ? info_[--free_count_].free : fresh_++;
      info_[page].owner = static_cast<std::uint32_t>(ref >> kPageShift);
      t = page + 1;
      if (++live_pages_ > peak_pages_) peak_pages_ = live_pages_;
    }
    entries_[entry(t - 1, ref)] = value + 1;
    ++info_[t - 1].live;
    ++size_;
  }

  // The reference must not be in the index.
  void insert(std::uint64_t ref, std::uint32_t value) {
    insert_at(ensure_room(find_slot(ref), ref), ref, value);
  }

  // Removes the entry of a present reference.
  void erase_at(Probe at) noexcept {
    std::uint32_t& t = table_[at.ref >> kPageShift];
    const std::uint32_t page = t - 1;
    entries_[entry(page, at.ref)] = 0;
    if (--info_[page].live == 0) {  // every entry of the page is empty again
      t = 0;
      info_[free_count_++].free = page;
      --live_pages_;
    }
    --size_;
  }

  // The reference must be in the index.
  void erase(std::uint64_t ref) noexcept { erase_at(find_slot(ref)); }

  // Empties the pages in use and their table entries.
  void clear() noexcept {
    for (std::uint32_t page = 0; page < fresh_; ++page) {
      if (table_[info_[page].owner] != page + 1) continue;  // free, or taken for another range
      std::fill_n(entries_ + entry(page, 0), kPageRefs, std::uint32_t{0});
      table_[info_[page].owner] = 0;
    }
    for (std::uint32_t page = 0; page < fresh_; ++page) info_[page] = {};
    fresh_ = free_count_ = live_pages_ = peak_pages_ = size_ = 0;
  }

  std::uint32_t size() const noexcept { return size_; }
  std::uint32_t live_pages() const noexcept { return live_pages_; }
  std::uint32_t peak_pages() const noexcept { return peak_pages_; }
  std::uint32_t pages() const noexcept { return pages_; }
  std::uint64_t max_ref() const noexcept { return max_ref_; }
  // The bytes of the page table, the pages and their counts.
  std::uint64_t bytes() const noexcept {
    return table_entries(max_ref_) * sizeof(std::uint32_t) +
           std::uint64_t{pages_} * (kPageRefs * sizeof(std::uint32_t) + sizeof(PageInfo));
  }

 private:
  struct PageInfo {
    std::uint32_t live;   // entries in use
    std::uint32_t owner;  // the table entry that last took the page
    std::uint32_t free;   // as a stack of free pages: the page at this position
  };

  static std::uint64_t checked(std::uint64_t max_ref, std::uint32_t pages) {
    if (max_ref < 1 || max_ref > kMaxCap) {
      throw std::invalid_argument("the order index's reference cap must be from 1 to 2^41, not " +
                                  std::to_string(max_ref));
    }
    if (pages < 1 || pages > kMaxPages) {
      throw std::invalid_argument("the order index needs 1 to 2^32 - 2 pages, not " +
                                  std::to_string(pages));
    }
    return max_ref;
  }
  static std::uint64_t table_entries(std::uint64_t max_ref) noexcept {
    return (max_ref + kPageRefs - 1) >> kPageShift;
  }
  static std::size_t entry(std::uint32_t page, std::uint64_t ref) noexcept {
    return (std::size_t{page} << kPageShift) | (ref & (kPageRefs - 1));
  }

  std::uint64_t max_ref_;
  HugeMemory table_memory_;
  std::uint32_t* table_;  // page + 1 for each range of 512 references; 0 for none
  HugeMemory page_memory_;
  std::uint32_t* entries_;  // pool slot + 1; 0 for an empty entry
  HugeMemory page_info_memory_;
  PageInfo* info_;
  std::uint32_t pages_;
  std::uint32_t fresh_ = 0;  // pages never taken before are taken in order
  std::uint32_t free_count_ = 0;
  std::uint32_t live_pages_ = 0;
  std::uint32_t peak_pages_ = 0;
  std::uint32_t size_ = 0;
};

// Order reference to pool slot where memory follows the file, read directly from pages of 64
// neighbouring references (D074). A table holds the page of each range of 64 references and doubles
// for a reference behind its end. Pages are mapped 2 MiB at a time as orders need them, and one
// whose last entry is erased is used again. References from 2^32 on, whose table would be larger
// than the orders are worth, go to an open index.
class GrowingPagedOrderIndex {
 public:
  static constexpr unsigned kPageShift = 6;
  static constexpr std::uint64_t kPageRefs = std::uint64_t{1} << kPageShift;
  static constexpr std::uint64_t kFirstRanges = std::uint64_t{1} << 14;  // a table of 64 KiB
  static constexpr std::uint64_t kFar = std::uint64_t{1} << 32;

  // orders: the most that will be live, which sizes the list of chunks and nothing else.
  explicit GrowingPagedOrderIndex(std::uint32_t orders)
      : orders_(orders),
        table_memory_(table(kFirstRanges)),
        table_(table_memory_.objects<std::uint32_t>(kFirstRanges)),
        far_(std::uint32_t{1} << 31, false) {
    chunks_.reserve(std::size_t{orders} / kPagesUsed + 2);  // were each order alone in its page
    chunks_.push_back(chunk(kChunkBytes));
  }

  // Where a reference is: the reference itself, and the pool slot it maps to, kNil if it is absent.
  struct Probe {
    std::uint64_t ref;
    std::uint32_t value;
  };

  Probe find_slot(std::uint64_t ref) const noexcept {
    const std::uint64_t range = ref >> kPageShift;
    if (range >= ranges_) [[unlikely]]
      return {ref, ref < kFar ? kNil : far_.find(ref)};
    return {ref, entry(table_[range], ref) - 1};  // 0, an empty entry, gives kNil
  }

  // The slot of the live order with this reference, or kNil.
  std::uint32_t find(std::uint64_t ref) const noexcept { return find_slot(ref).value; }

  // Makes room for one more reference, which find_slot found absent. Throws CapacityError, with
  // every entry as it was, if the memory for it cannot be mapped.
  [[nodiscard]] Probe ensure_room(Probe at, std::uint64_t ref) {
    if (ref >> kPageShift >= ranges_ || (free_ == 0 && fresh_ == kPages * chunks_.size()))
        [[unlikely]]
      make_room(ref);
    return at;
  }

  // Adds an absent reference for which ensure_room made room.
  void insert_at(Probe, std::uint64_t ref, std::uint32_t value) noexcept {
    ++size_;
    if (ref >= kFar) [[unlikely]] {
      far_.insert_at(far_.find_slot(ref), ref, value);
      return;
    }
    std::uint32_t& page = table_[ref >> kPageShift];
    if (page == 0) page = take_page();
    entry(page, ref) = value + 1;
    ++live(page);
  }

  // The reference must not be in the index.
  void insert(std::uint64_t ref, std::uint32_t value) {
    insert_at(ensure_room(find_slot(ref), ref), ref, value);
  }

  // Removes the entry of a present reference.
  void erase_at(Probe at) noexcept {
    --size_;
    if (at.ref >= kFar) [[unlikely]] {
      far_.erase(at.ref);
      return;
    }
    std::uint32_t& page = table_[at.ref >> kPageShift];
    entry(page, at.ref) = 0;
    if (--live(page) == 0) {  // every entry is empty again, so the first can hold the list's link
      entry(page, 0) = free_;
      free_ = std::exchange(page, 0);
    }
  }

  // The reference must be in the index.
  void erase(std::uint64_t ref) noexcept { erase_at(find_slot(ref)); }

  // Empties the index and gives back what it has grown to.
  void clear() { *this = GrowingPagedOrderIndex(orders_); }

  std::uint32_t size() const noexcept { return size_; }
  // The bytes mapped for the table and the pages, without those of the open index.
  std::uint64_t bytes() const noexcept {
    return ranges_ * sizeof(std::uint32_t) + chunks_.size() * kChunkBytes;
  }

 private:
  // A chunk is 2 MiB of pages. The last of them hold a byte for each page, its live entries.
  static constexpr std::size_t kChunkBytes = std::size_t{2} << 20;
  static constexpr std::size_t kPageBytes = kPageRefs * sizeof(std::uint32_t);
  static constexpr std::uint32_t kPages = kChunkBytes / kPageBytes;
  static constexpr std::uint32_t kPagesUsed = kPages - kPages / kPageBytes;

  // The table asks for no huge pages, since references far apart would each take 2 MiB of it, and
  // neither does the first chunk, for a file of few orders (D075).
  static HugeMemory table(std::uint64_t ranges) {
    return {"order index", ranges * sizeof(std::uint32_t), false, SIZE_MAX};
  }
  static HugeMemory chunk(std::size_t small_pages = 0) {
    return {"order index", kChunkBytes, false, small_pages};
  }

  std::uint32_t& entry(std::uint32_t page, std::uint64_t ref) const noexcept {
    return reinterpret_cast<std::uint32_t*>(
        chunks_[page / kPages].data())[page % kPages * kPageRefs + ref % kPageRefs];
  }
  std::uint8_t& live(std::uint32_t page) const noexcept {
    return reinterpret_cast<std::uint8_t*>(
        chunks_[page / kPages].data())[kPagesUsed * kPageBytes + page % kPages];
  }

  std::uint32_t take_page() noexcept {
    if (free_ != 0) return std::exchange(free_, std::exchange(entry(free_, 0), 0u));
    const std::uint32_t page = fresh_++;
    if (fresh_ % kPages == kPagesUsed) fresh_ += kPages - kPagesUsed;  // to the next chunk
    return page;
  }

  // In src/orders.cpp, so that the path of a message holds no more than the call.
  void make_room(std::uint64_t ref);

  std::uint32_t orders_;
  HugeMemory table_memory_;
  std::uint32_t* table_;  // the page of each range of 64 references; 0 for none
  std::uint64_t ranges_ = kFirstRanges;
  std::vector<HugeMemory> chunks_;
  std::uint32_t fresh_ = 1;  // pages never used are taken in order; page 0 stays empty, for 0 above
  std::uint32_t free_ =
      0;  // the page emptied last, whose first entry is the one before; 0 for none
  std::uint32_t size_ = 0;
  OrderIndex far_;  // from kFar on
};

}  // namespace itchl3
