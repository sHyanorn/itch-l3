#pragma once

// PagedTcIndex, for experiment X2 of ../PLAN.md: PagedOrderIndex of include/itchl3/orders.hpp as
// measured (commit 024fd7b) with one change. Each page's count of live entries sits in the page
// table, in the 8 bytes that hold the page's number, and no longer in a separate array. An erase
// that leaves its page in use then writes only the two cache lines its find has read: the table
// entry and the page's entry. The stack of free pages and each page's owner are arrays of their
// own, written only when a page is taken or freed.
//
// Two things differ besides, and PLAN.md names both as limits: a table entry is 8 bytes, not 4, so
// one cache line of the table covers 4,096 references, not 8,192, and the table for references
// below 2^32 takes 64 MiB, not 32. Probe only: nothing in include/ or src/ uses this type.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "itchl3/arena.hpp"
#include "itchl3/orders.hpp"

namespace itchl3 {

class PagedTcIndex {
 public:
  static constexpr unsigned kPageShift = PagedOrderIndex::kPageShift;
  static constexpr std::uint64_t kPageRefs = std::uint64_t{1} << kPageShift;
  static constexpr std::uint64_t kDefaultCap = std::uint64_t{1} << 32;  // BookConfig's max_ref

  // The book builds every index type but PagedOrderIndex from BookConfig::index_slots
  // (make_index in include/itchl3/book.hpp); the probe passes the count of pages there.
  explicit PagedTcIndex(std::uint32_t pages) : PagedTcIndex(kDefaultCap, pages) {}

  // References from 0 to max_ref - 1; at most pages pages hold a live entry at once.
  PagedTcIndex(std::uint64_t max_ref, std::uint32_t pages)
      : max_ref_(checked(max_ref, pages)),
        table_memory_("order index page table", table_entries(max_ref) * sizeof(Entry)),
        table_(table_memory_.objects<Entry>(table_entries(max_ref))),
        page_memory_("order index pages", std::size_t{pages} * kPageRefs * sizeof(std::uint32_t)),
        entries_(page_memory_.objects<std::uint32_t>(std::size_t{pages} * kPageRefs)),
        free_memory_("order index free pages", std::size_t{pages} * sizeof(std::uint32_t)),
        free_(free_memory_.objects<std::uint32_t>(pages)),
        owner_memory_("order index page owners", std::size_t{pages} * sizeof(std::uint32_t)),
        owner_(owner_memory_.objects<std::uint32_t>(pages)),
        pages_(pages) {}

  struct Probe {
    std::uint64_t ref;
    std::uint32_t value;
  };

  Probe find_slot(std::uint64_t ref) const noexcept {
    if (ref >= max_ref_) return {ref, kNil};
    const std::uint32_t page = table_[ref >> kPageShift].page;
    if (page == 0) return {ref, kNil};
    return {ref, entries_[entry(page - 1, ref)] - 1};  // 0, an empty entry, gives kNil
  }

  std::uint32_t find(std::uint64_t ref) const noexcept { return find_slot(ref).value; }

  void ensure_room(std::uint64_t ref) const {
    if (ref >= max_ref_) {
      throw CapacityError("order reference " + std::to_string(ref) +
                          " is at or above the order index's cap of " + std::to_string(max_ref_));
    }
    if (table_[ref >> kPageShift].page == 0 && free_count_ == 0 && fresh_ == pages_) {
      throw CapacityError("order index of " + std::to_string(pages_) + " pages is full");
    }
  }

  void insert_at(Probe, std::uint64_t ref, std::uint32_t value) noexcept {
    Entry& t = table_[ref >> kPageShift];
    if (t.page == 0) {
      const std::uint32_t page = free_count_ > 0 ? free_[--free_count_] : fresh_++;
      owner_[page] = static_cast<std::uint32_t>(ref >> kPageShift);
      t.page = page + 1;
      if (++live_pages_ > peak_pages_) peak_pages_ = live_pages_;
    }
    entries_[entry(t.page - 1, ref)] = value + 1;
    ++t.live;
    ++size_;
  }

  void insert(std::uint64_t ref, std::uint32_t value) {
    ensure_room(ref);
    insert_at(find_slot(ref), ref, value);
  }

  void erase_at(Probe at) noexcept {
    Entry& t = table_[at.ref >> kPageShift];
    const std::uint32_t page = t.page - 1;
    entries_[entry(page, at.ref)] = 0;
    if (--t.live == 0) {  // every entry of the page is empty again
      t.page = 0;
      free_[free_count_++] = page;
      --live_pages_;
    }
    --size_;
  }

  void erase(std::uint64_t ref) noexcept { erase_at(find_slot(ref)); }

  void clear() noexcept {
    for (std::uint32_t page = 0; page < fresh_; ++page) {
      Entry& t = table_[owner_[page]];
      if (t.page != page + 1) continue;  // free, or taken for another range
      std::fill_n(entries_ + entry(page, 0), kPageRefs, std::uint32_t{0});
      t = {};
    }
    fresh_ = free_count_ = live_pages_ = peak_pages_ = size_ = 0;
  }

  std::uint32_t size() const noexcept { return size_; }
  std::uint32_t live_pages() const noexcept { return live_pages_; }
  std::uint32_t peak_pages() const noexcept { return peak_pages_; }
  std::uint32_t pages() const noexcept { return pages_; }
  std::uint64_t max_ref() const noexcept { return max_ref_; }
  std::uint64_t bytes() const noexcept {
    return table_entries(max_ref_) * sizeof(Entry) +
           std::uint64_t{pages_} * (kPageRefs * sizeof(std::uint32_t) + 2 * sizeof(std::uint32_t));
  }

 private:
  struct Entry {
    std::uint32_t page;  // page + 1 for a range of 512 references; 0 for none
    std::uint32_t live;  // entries of that page in use
  };
  static_assert(sizeof(Entry) == 8);

  static std::uint64_t checked(std::uint64_t max_ref, std::uint32_t pages) {
    if (max_ref < 1 || max_ref > PagedOrderIndex::kMaxCap) {
      throw std::invalid_argument("the order index's reference cap must be from 1 to 2^41, not " +
                                  std::to_string(max_ref));
    }
    if (pages < 1 || pages > PagedOrderIndex::kMaxPages) {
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
  Entry* table_;
  HugeMemory page_memory_;
  std::uint32_t* entries_;  // pool slot + 1; 0 for an empty entry
  HugeMemory free_memory_;
  std::uint32_t* free_;  // a stack of free pages
  HugeMemory owner_memory_;
  std::uint32_t* owner_;  // the table entry that last took each page
  std::uint32_t pages_;
  std::uint32_t fresh_ = 0;  // pages never taken before are taken in order
  std::uint32_t free_count_ = 0;
  std::uint32_t live_pages_ = 0;
  std::uint32_t peak_pages_ = 0;
  std::uint32_t size_ = 0;
};

}  // namespace itchl3
