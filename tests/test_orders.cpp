#include <gtest/gtest.h>
#ifndef _WIN32
#include <sys/mman.h>
#include <sys/resource.h>
#endif

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "itchl3/book.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/orders.hpp"
#include "itchl3/study.hpp"

namespace {

using namespace itchl3;

TEST(OrderPool, ReusesFreedSlotsAndStopsWhenFull) {
  OrderPool pool(3);
  const auto a = pool.allocate(), b = pool.allocate(), c = pool.allocate();
  EXPECT_EQ(pool.live(), 3u);
  EXPECT_THROW(pool.allocate(), CapacityError);
  pool.release(b);
  EXPECT_EQ(pool.allocate(), b);
  pool.release(a);
  pool.release(c);
  EXPECT_EQ(pool.live(), 1u);
  EXPECT_EQ(pool.peak(), 3u);
}

TEST(OrderIndex, MatchesAHashMapUnderRandomInsertsAndErases) {
  // 1,024 slots and keys drawn from a small range, so probe runs are long and wrap around.
  OrderIndex index(1024);
  std::unordered_map<std::uint64_t, std::uint32_t> model;
  std::mt19937_64 rng(7);
  for (int step = 0; step < 200'000; ++step) {
    const std::uint64_t key = rng() % 2000;
    if (model.contains(key)) {
      if (rng() % 2 == 0) {
        index.erase(key);
        model.erase(key);
      }
    } else if (model.size() < 800) {
      const auto value = static_cast<std::uint32_t>(rng() % 1'000'000);
      index.insert(key, value);
      model[key] = value;
    }
    if (step % 97 == 0) {
      for (std::uint64_t k = 0; k < 2000; ++k) {
        const auto it = model.find(k);
        ASSERT_EQ(index.find(k), it == model.end() ? kNil : it->second) << "step " << step;
      }
    }
  }
  EXPECT_EQ(index.size(), model.size());
}

TEST(OrderIndex, StopsAtSevenEighthsFull) {
  OrderIndex index(16);
  for (std::uint64_t k = 0; k < 14; ++k) index.insert(k * 1'000'003, 1);
  EXPECT_THROW(index.insert(99, 1), CapacityError);
  index.erase(0);
  EXPECT_NO_THROW(index.insert(99, 1));
}

// A reference whose hash starts with these 16 bits, so that its home position in an index of 2^k
// slots is their first k: `low` tells apart references that share it.
std::uint64_t ref_with_hash(std::uint64_t top, std::uint64_t low) {
  std::uint64_t inverse = 1;  // of the index's odd multiplier, modulo 2^64
  for (int i = 0; i < 6; ++i) inverse *= 2 - 0x9E3779B97F4A7C15u * inverse;
  return ((top << 48) | low) * inverse;
}

// Every reference ever used against a hash map while the index grows from its first size to
// 2^17 slots. A fifth of the references share a few home positions, the last two and the first
// of every size among them, so probe runs are long and wrap around the table's end.
void check_growth_against_a_hash_map(bool prefault) {
  constexpr std::uint32_t kSlots = 1 << 17;
  constexpr std::uint64_t kHomes[] = {0xFFFF, 0xFFFE, 0x0000, 0x8000, 0x7FFF};
  OrderIndex index(kSlots, prefault);
  ASSERT_EQ(index.slots(), prefault ? kSlots : OrderIndex::kFirstSlots);
  std::unordered_map<std::uint64_t, std::uint32_t> model;
  std::vector<std::uint64_t> used;
  std::mt19937_64 rng(17);
  const auto matches = [&] {
    for (const std::uint64_t ref : used) {
      const auto it = model.find(ref);
      if (index.find(ref) != (it == model.end() ? kNil : it->second)) return false;
    }
    return index.size() == model.size();
  };
  int doublings = 0;
  for (int step = 0; step < 300'000; ++step) {
    const std::uint32_t slots = index.slots();
    if (!used.empty() && rng() % 3 == 0) {
      const std::uint64_t ref = used[rng() % used.size()];
      if (model.erase(ref) == 1) index.erase(ref);
    } else {
      const std::uint64_t ref =
          rng() % 5 == 0 && step < 10'000 ? ref_with_hash(kHomes[rng() % 5], rng() >> 16) : rng();
      const auto value = static_cast<std::uint32_t>(step);
      if (model.emplace(ref, value).second) {
        index.insert(ref, value);
        used.push_back(ref);
      }
    }
    if (index.slots() != slots) {
      ++doublings;
      ASSERT_EQ(index.slots(), 2 * slots);
      ASSERT_TRUE(matches()) << "after doubling to " << index.slots() << " at step " << step;
    }
    if (step % 10'007 == 0) {
      ASSERT_TRUE(matches()) << "step " << step;
    }
    if (model.size() == std::size_t{kSlots} / 8 * 7) break;
  }
  ASSERT_TRUE(matches());
  EXPECT_EQ(index.slots(), kSlots);
  EXPECT_EQ(doublings, prefault ? 0 : 5);
  EXPECT_EQ(index.bytes(), std::uint64_t{kSlots} * OrderIndex::bytes_per_slot());
}

TEST(OrderIndex, MatchesAHashMapWhileItGrows) { check_growth_against_a_hash_map(false); }
TEST(OrderIndex, MatchesAHashMapAtItsFullSize) { check_growth_against_a_hash_map(true); }

// Not prefaulted, the index doubles when an insert would fill more than half of its slots, and
// at the slots it was given it holds 7/8 of them and stops, as a prefaulted one does.
TEST(OrderIndex, DoublesAtHalfFullUpToItsSlots) {
  constexpr std::uint32_t kFirst = OrderIndex::kFirstSlots;
  OrderIndex index(4 * kFirst, false);
  std::uint64_t ref = 0;
  const auto fill_to = [&](std::uint32_t size) {
    while (index.size() < size) index.insert(++ref, 1);
  };
  EXPECT_EQ(index.slots(), kFirst);
  fill_to(kFirst / 2);
  EXPECT_EQ(index.slots(), kFirst);
  fill_to(kFirst / 2 + 1);
  EXPECT_EQ(index.slots(), 2 * kFirst);
  fill_to(kFirst);
  EXPECT_EQ(index.slots(), 2 * kFirst);
  fill_to(kFirst + 1);
  EXPECT_EQ(index.slots(), 4 * kFirst);
  fill_to(4 * kFirst / 8 * 7);
  EXPECT_THROW(index.insert(++ref, 1), CapacityError);
  EXPECT_EQ(index.slots(), 4 * kFirst);
  EXPECT_EQ(index.size(), 4 * kFirst / 8 * 7);
  EXPECT_EQ(index.find(ref), kNil);
  index.clear();  // keeps the slots
  EXPECT_EQ(index.slots(), 4 * kFirst);
  EXPECT_EQ(index.size(), 0u);
  EXPECT_EQ(index.find(1), kNil);
  EXPECT_EQ(OrderIndex(8, false).slots(), 8u);  // fewer slots than the first size
}

// The paged index against a hash map of references and a model of its pages: live entries per
// range of 512 references. Two patterns: references near a rising base, as an exchange numbers
// its orders, and references scattered over 2^20.
void check_paged_against_models(bool scattered) {
  constexpr std::uint64_t kCap = std::uint64_t{1} << 20;
  constexpr std::uint64_t kPage = PagedOrderIndex::kPageRefs;
  PagedOrderIndex index(kCap, 2048);
  std::unordered_map<std::uint64_t, std::uint32_t> model;
  std::map<std::uint64_t, std::uint32_t> pages;  // page -> live entries
  std::uint32_t peak = 0;
  std::mt19937_64 rng(scattered ? 11 : 13);
  std::uint64_t base = 0;
  for (int step = 0; step < 200'000; ++step) {
    if (!scattered && step % 8 == 0) base = std::min(base + 37, kCap - 4096);
    const std::uint64_t ref = scattered ? rng() % kCap : base + rng() % 4096;
    if (model.contains(ref)) {
      if (rng() % 2 == 0) {
        index.erase(ref);
        model.erase(ref);
        if (--pages[ref / kPage] == 0) pages.erase(ref / kPage);
      }
    } else if (model.size() < 3000) {
      const auto value = static_cast<std::uint32_t>(rng() % 1'000'000);
      index.insert(ref, value);
      model[ref] = value;
      ++pages[ref / kPage];
      peak = std::max(peak, static_cast<std::uint32_t>(pages.size()));
    }
    ASSERT_EQ(index.live_pages(), pages.size()) << "step " << step;
    if (step % 1009 == 0) {
      // Every reference of every live page, so an entry left behind in a reused page shows.
      for (const auto& [page, live] : pages) {
        for (std::uint64_t r = page * kPage; r < (page + 1) * kPage; ++r) {
          const auto it = model.find(r);
          ASSERT_EQ(index.find(r), it == model.end() ? kNil : it->second) << "step " << step;
        }
      }
    }
  }
  EXPECT_EQ(index.size(), model.size());
  EXPECT_EQ(index.peak_pages(), peak);
  for (const auto& [ref, value] : model) index.erase(ref);
  EXPECT_EQ(index.live_pages(), 0u);
  EXPECT_EQ(index.size(), 0u);
}

TEST(PagedOrderIndex, MatchesAHashMapOnRisingReferences) { check_paged_against_models(false); }
TEST(PagedOrderIndex, MatchesAHashMapOnScatteredReferences) { check_paged_against_models(true); }

// A reference at or above the cap, or in a new page when none is free, is refused before any
// change; a page freed by its last erase is taken again.
TEST(PagedOrderIndex, RefusesAReferenceAtTheCapOrWithNoFreePage) {
  PagedOrderIndex index(4096, 2);
  index.insert(1, 10);
  index.insert(600, 20);  // pages 0 and 1: the pool is in use
  EXPECT_NO_THROW(static_cast<void>(index.ensure_room(index.find_slot(511), 511)));
  EXPECT_THROW(index.insert(1100, 30), CapacityError);
  EXPECT_THROW(index.insert(4096, 50), CapacityError);
  EXPECT_EQ(index.find(4096), kNil);
  EXPECT_EQ(index.find(1100), kNil);
  EXPECT_EQ(index.size(), 2u);
  EXPECT_EQ(index.live_pages(), 2u);
  index.erase(600);
  EXPECT_EQ(index.live_pages(), 1u);
  EXPECT_THROW(index.insert(4096, 50), CapacityError);  // a page is free: only the cap refuses it
  EXPECT_EQ(index.live_pages(), 1u);
  index.insert(1100, 30);
  EXPECT_EQ(index.find(1100), 30u);
  EXPECT_EQ(index.find(600), kNil);
  EXPECT_EQ(index.find(1), 10u);
  EXPECT_EQ(index.peak_pages(), 2u);
  index.clear();
  EXPECT_EQ(index.find(1), kNil);
  EXPECT_EQ(index.find(1100), kNil);
  EXPECT_EQ(index.size(), 0u);
  index.insert(1100, 40);
  EXPECT_EQ(index.find(1100), 40u);
  EXPECT_THROW(PagedOrderIndex(0, 1), std::invalid_argument);
  EXPECT_THROW(PagedOrderIndex(4096, 0), std::invalid_argument);
}

// The growing paged index against the open index and a hash map. References come near a base that
// rises from `first`, as an exchange numbers its orders, or, with a wide spread, scattered; one in
// eight comes with the same lower 32 bits on the other side of 2^32. Most are live already or were
// before, so entries, pages and the table's ranges are used again and again.
// At the end the table covers the first `covered` references, and the pages fill one chunk at most.
void check_growing_against_models(std::uint64_t first, std::uint64_t spread,
                                  std::uint64_t covered) {
  constexpr std::uint64_t kPage = GrowingPagedOrderIndex::kPageRefs;
  constexpr std::uint64_t kFar = GrowingPagedOrderIndex::kFar;
  GrowingPagedOrderIndex index(4096);
  OrderIndex open(1 << 14, false);
  std::map<std::uint64_t, std::uint32_t> model;
  std::mt19937_64 rng(first + spread);
  // Every reference of every page with a live entry, and the one on the other side of 2^32, so that
  // an entry left behind in a page that is used again shows, and one on the wrong side too.
  const auto matches = [&] {
    for (const auto& live : model) {
      const std::uint64_t page = live.first / kPage * kPage;
      for (std::uint64_t r = page; r < page + kPage; ++r) {
        for (const std::uint64_t ref : {r, r ^ kFar}) {
          const auto it = model.find(ref);
          const std::uint32_t expected = it == model.end() ? kNil : it->second;
          if (index.find(ref) != expected || open.find(ref) != expected) return false;
        }
      }
    }
    return index.size() == model.size();
  };
  std::uint64_t base = first, bytes = index.bytes();
  for (std::uint32_t step = 0; step < 300'000; ++step) {
    if (step % 2 == 0) base += 25;
    std::uint64_t ref = base + rng() % spread;
    if (rng() % 8 == 0) ref ^= kFar;
    if (model.contains(ref)) {
      index.erase(ref);
      open.erase(ref);
      model.erase(ref);
    } else {
      if (model.size() == 2000) {  // the lowest on one side of 2^32 ends, and with it its page
        auto oldest = model.lower_bound(rng() % 2 * kFar);
        if (oldest == model.end()) oldest = model.begin();
        index.erase(oldest->first);
        open.erase(oldest->first);
        model.erase(oldest);
      }
      index.insert(ref, step);
      open.insert(ref, step);
      model[ref] = step;
    }
    if (index.bytes() != bytes) {
      bytes = index.bytes();
      ASSERT_TRUE(matches()) << "after growing to " << bytes << " bytes at step " << step;
    }
    if (step % 20'011 == 0) {
      ASSERT_TRUE(matches()) << "step " << step;
    }
  }
  ASSERT_TRUE(matches());
  EXPECT_EQ(index.bytes(), covered / kPage * sizeof(std::uint32_t) + (std::uint64_t{2} << 20));
  for (const auto& live : model) index.erase(live.first);
  EXPECT_EQ(index.size(), 0u);
  index.clear();
  EXPECT_EQ(index.find(base), kNil);
}

// From 0 the references pass 2^20, where the first table ends, and 2^21.
TEST(GrowingPagedOrderIndex, MatchesTheOpenIndexOnRisingReferences) {
  check_growing_against_models(0, 2048, std::uint64_t{1} << 22);
}
// From below 2^32, so the first reference takes the largest table, to 1,750,000 behind it.
TEST(GrowingPagedOrderIndex, MatchesTheOpenIndexAcross32Bits) {
  check_growing_against_models((std::uint64_t{1} << 32) - 2'000'000, 2048, std::uint64_t{1} << 32);
}
TEST(GrowingPagedOrderIndex, MatchesTheOpenIndexOnScatteredReferences) {
  check_growing_against_models(0, std::uint64_t{1} << 30, std::uint64_t{1} << 31);
}

// An order behind the table's end that also finds no page left makes both grow.
TEST(GrowingPagedOrderIndex, GrowsItsTableAndItsPagesForOneOrder) {
  constexpr std::uint64_t kPage = GrowingPagedOrderIndex::kPageRefs;
  constexpr std::uint64_t kBehind = GrowingPagedOrderIndex::kFirstRanges * kPage;
  constexpr std::uint32_t kFull = 8'159;  // the pages of the first chunk, without page 0
  GrowingPagedOrderIndex index(4096);
  const std::uint64_t first = index.bytes();
  for (std::uint32_t k = 0; k < kFull; ++k) index.insert(5 + k * kPage, k);
  EXPECT_EQ(index.bytes(), first);
  const auto at = index.ensure_room(index.find_slot(kBehind), kBehind);
  ASSERT_EQ(index.bytes(), first + (std::uint64_t{64} << 10) + (std::uint64_t{2} << 20));
  index.insert_at(at, kBehind, kFull);
  for (std::uint32_t k = 0; k < kFull; ++k) ASSERT_EQ(index.find(5 + k * kPage), k);
  EXPECT_EQ(index.find(kBehind), kFull);
}

// Orders that lie each in a page of its own take 256 bytes each, in chunks of 2 MiB, and the pages
// of those that end serve the next ones.
TEST(GrowingPagedOrderIndex, TakesAPageForEachLoneOrderAndUsesItAgain) {
  constexpr std::uint64_t kPage = GrowingPagedOrderIndex::kPageRefs;
  constexpr std::uint32_t kOrders = 20'000;
  GrowingPagedOrderIndex index(kOrders);
  const std::uint64_t empty = index.bytes();
  std::uint64_t full = 0;
  for (std::uint64_t round = 0; round < 3; ++round) {
    const std::uint64_t first = round * 7;  // another place in the page each time
    for (std::uint32_t k = 0; k < kOrders; ++k) index.insert(first + k * kPage, k);
    if (round == 0) full = index.bytes();
    EXPECT_EQ(index.bytes(), full);
    for (std::uint32_t k = 0; k < kOrders; ++k) {
      ASSERT_EQ(index.find(first + k * kPage), k);
      ASSERT_EQ(index.find(first + k * kPage + 1), kNil);
    }
    for (std::uint32_t k = 0; k < kOrders; ++k) index.erase(first + k * kPage);
    EXPECT_EQ(index.size(), 0u);
  }
  // Three chunks, and a table for 1,280,000 references, twice the first.
  EXPECT_EQ(full - empty, (std::uint64_t{4} << 20) + (std::uint64_t{64} << 10));
  index.clear();
  EXPECT_EQ(index.bytes(), empty);
}

// Mapped memory starts at a 2 MiB boundary (64 KiB on Windows) and spans whole 2 MiB pages;
// objects() starts zeroed objects over all of it.
TEST(HugeMemory, IsAlignedWholeAndZero) {
  HugeMemory m("test memory", (std::size_t{3} << 20) + 1);
#ifdef _WIN32
  EXPECT_EQ(reinterpret_cast<std::uintptr_t>(m.data()) % (std::size_t{64} << 10), 0u);
#else
  EXPECT_EQ(reinterpret_cast<std::uintptr_t>(m.data()) % HugeMemory::kAlign, 0u);
#endif
  EXPECT_EQ(m.size(), std::size_t{4} << 20);
  const std::size_t n = m.size() / sizeof(std::uint64_t);
  std::uint64_t* words = m.objects<std::uint64_t>(n);
  EXPECT_EQ(words[0], 0u);
  EXPECT_EQ(words[n - 1], 0u);
  words[n - 1] = 1;  // every byte is writable
}

// Memory that cannot be mapped raises CapacityError with the system's reason: strerror's text, or
// on Windows GetLastError's code.
TEST(HugeMemory, SaysWhyItCannotBeMapped) {
  constexpr std::string_view kFor = "for the test memory: ";
  try {
    const HugeMemory m("test memory", std::size_t{1} << 62);
    FAIL() << "4 EiB were mapped";
  } catch (const CapacityError& e) {
    const std::string_view what = e.what();
    const std::size_t at = what.find(kFor);
    ASSERT_NE(at, std::string_view::npos) << what;
    const std::string_view reason = what.substr(at + kFor.size());
#ifdef _WIN32
    EXPECT_TRUE(reason.starts_with("error ") && reason.size() > 6 &&
                reason.find_first_not_of("0123456789", 6) == std::string_view::npos)
        << what;
#else
    EXPECT_FALSE(reason.empty()) << what;
#endif
  }
}

// An index that grows assigns the larger table over the smaller. The size goes with the memory:
// with the other table's size, the destructor would leave a part of it mapped.
TEST(HugeMemory, MovesItsSizeWithItsMemory) {
  HugeMemory m("test memory", std::size_t{2} << 20);
  HugeMemory larger("test memory", std::size_t{4} << 20);
  const std::byte* data = larger.data();
  m = std::move(larger);
  EXPECT_EQ(m.data(), data);
  EXPECT_EQ(m.size(), std::size_t{4} << 20);
}

// The defaults that `dump`, `bench` and the benchmarks take are prefaulted, so that no timed
// message takes a page fault in the pool or the index (D012, D047).
TEST(HugeMemory, BookAndStudyArePrefaultedByDefault) {
  EXPECT_TRUE(BookConfig{}.prefault);
  EXPECT_TRUE(StudyConfig{}.prefault);
}

// Page faults and residency are read through POSIX; the memory is allocated otherwise on Windows
// (arena.hpp), where IsAlignedWholeAndZero alone checks it.
#ifndef _WIN32
long minor_faults() {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access): glibc declares ru_minflt in a union
  return u.ru_minflt;
}

#if defined(__SANITIZE_ADDRESS__)
constexpr bool kAddressSanitizer = true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
constexpr bool kAddressSanitizer = true;
#else
constexpr bool kAddressSanitizer = false;
#endif
#else
constexpr bool kAddressSanitizer = false;
#endif

// Prefaulted, as by default and in the benchmarks, pool and index are written whole in their
// constructors, so writing every 4 KiB page of them afterwards takes no page fault.
TEST(HugeMemory, PoolAndIndexTakeNoFaultAfterConstruction) {
  // Under AddressSanitizer these writes also fault in the sanitizer's shadow memory, and getrusage
  // counts those faults with the process's own (Clang's debug-asan build), so the count says
  // nothing about pool and index there; every other build runs the test.
  if (kAddressSanitizer) GTEST_SKIP() << "AddressSanitizer's shadow memory takes its own faults";
  OrderPool pool(1 << 17);    // 4 MiB
  OrderIndex index(1 << 18);  // 4 MiB
  const long before = minor_faults();
  for (std::uint32_t s = 0; s < pool.capacity(); s += 4096 / sizeof(Order)) pool[s].shares = 1;
  index.clear();  // writes every slot
  EXPECT_EQ(minor_faults() - before, 0);
}

// Not prefaulted, objects() writes nothing: no page of the memory is resident until it is used,
// and the objects read as zeros (residency by mincore, as below).
TEST(HugeMemory, NotPrefaultedTakesEachPageAtFirstUse) {
  HugeMemory m("test memory", std::size_t{4} << 20, false);
  const std::size_t n = m.size() / sizeof(std::uint64_t);
  const std::uint64_t* words = m.objects<std::uint64_t>(n);
  std::vector<unsigned char> resident(m.size() / 4096);
  ASSERT_EQ(mincore(m.data(), m.size(), resident.data()), 0);
  EXPECT_EQ(std::count_if(resident.begin(), resident.end(), [](unsigned char r) { return r & 1; }),
            0);
  EXPECT_EQ(words[0], 0u);
  EXPECT_EQ(words[n - 1], 0u);
}

#ifdef __linux__
// The kernel's flags for the mapping that holds p, the VmFlags line of /proc/self/smaps.
std::string vm_flags(const void* p) {
  const auto at = reinterpret_cast<std::uintptr_t>(p);
  std::ifstream smaps("/proc/self/smaps");
  bool here = false;
  for (std::string line; std::getline(smaps, line);) {
    const std::size_t dash = line.find('-');
    if (dash != std::string::npos && dash < line.find(' ') && line.find(':') > dash) {
      const auto lo = std::stoull(line.substr(0, dash), nullptr, 16);
      const auto hi = std::stoull(line.substr(dash + 1), nullptr, 16);
      here = lo <= at && at < hi;
    } else if (here && line.starts_with("VmFlags:")) {
      return line + ' ';
    }
  }
  return {};
}

// Prefaulted, the memory asks for transparent huge pages (VmFlags hg). Not prefaulted, its first
// bytes ask for none (nh), since a kernel set to give them to every mapping ("always") would
// otherwise back the little that a small file touches with a huge page each (D047, D075).
TEST(HugeMemory, AsksForHugePagesButForItsFirstBytes) {
  if (!std::filesystem::exists("/sys/kernel/mm/transparent_hugepage")) {
    GTEST_SKIP() << "this kernel has no transparent huge pages";
  }
  const HugeMemory prefaulted("test memory", std::size_t{4} << 20);
  const HugeMemory first_use("test memory", std::size_t{4} << 20, false);
  const HugeMemory all("test memory", std::size_t{4} << 20, false, 0);
  const HugeMemory none("test memory", std::size_t{4} << 20, false, SIZE_MAX);
  const auto asks = [](const HugeMemory& m, std::size_t at) {
    const std::string flags = vm_flags(m.data() + at);
    EXPECT_NE(flags.find(" hg ") == std::string::npos, flags.find(" nh ") == std::string::npos);
    return flags.find(" hg ") != std::string::npos;
  };
  constexpr std::size_t kSecond = HugeMemory::kAlign;
  EXPECT_TRUE(asks(prefaulted, 0));
  EXPECT_TRUE(asks(prefaulted, kSecond));
  EXPECT_FALSE(asks(first_use, 0));
  EXPECT_TRUE(asks(first_use, kSecond));
  EXPECT_TRUE(asks(all, 0));
  EXPECT_FALSE(asks(none, kSecond));
}
#endif

// An arena's first touch_bytes are touched in its constructor: those pages are resident before
// anything is allocated there, and the rest are not (residency by mincore, which a sanitizer's own
// page faults cannot disturb).
TEST(Arena, TouchesWhatItIsAskedTo) {
  constexpr std::size_t kMiB = std::size_t{1} << 20;
  Arena arena(8 * kMiB, 4 * kMiB);
  void* all = arena.allocate(8 * kMiB);  // the whole arena; allocating touches nothing
  std::vector<unsigned char> resident(8 * kMiB / 4096);
  ASSERT_EQ(mincore(all, 8 * kMiB, resident.data()), 0);
  const auto half = static_cast<std::ptrdiff_t>(resident.size() / 2);
  const auto in = [](unsigned char r) { return (r & 1) != 0; };
  EXPECT_EQ(std::count_if(resident.begin(), resident.begin() + half, in), half);
  EXPECT_EQ(std::count_if(resident.begin() + half, resident.end(), in), 0);
}
#endif

TEST(Arena, ReusesBlocksBySizeAndStopsWhenFull) {
  Arena arena(256);
  void* a = arena.allocate(24);   // 32-byte class
  void* b = arena.allocate(100);  // 128-byte class
  EXPECT_EQ(arena.used(), 160u);
  arena.deallocate(a, 24);
  EXPECT_EQ(arena.allocate(30), a);
  EXPECT_THROW(arena.allocate(128), CapacityError);
  arena.deallocate(b, 100);
  EXPECT_EQ(arena.allocate(128), b);
}

// The concept rejects a structure that lacks an operation or returns another type.
template <bool kErase, class Best>
struct FakeLevels {
  FakeLevels(Arena&, const LevelsConfig&) {}
  Level* find(std::uint32_t) { return nullptr; }
  Level& insert(std::uint32_t);
  void erase(const Level&)
    requires kErase
  {}
  Best best() const { return nullptr; }
  template <class F>
  void for_each(F&&) const {}
  std::size_t size() const { return 0; }
  void clear() {}
};
static_assert(PriceLevels<FakeLevels<true, const Level*>>);
static_assert(!PriceLevels<FakeLevels<false, const Level*>>);
static_assert(!PriceLevels<FakeLevels<true, Level*>>);

// The three level structures against an ordered map of prices.
template <class T>
class LevelsTest : public ::testing::Test {};
template <template <class> class L, class Side>
struct Pick {
  using Levels = L<Side>;
  using S = Side;
};
using Structures = ::testing::Types<Pick<MapLevels, BidSide>, Pick<MapLevels, AskSide>,
                                    Pick<SortedLevels, BidSide>, Pick<SortedLevels, AskSide>,
                                    Pick<ArrayLevels, BidSide>, Pick<ArrayLevels, AskSide>>;
TYPED_TEST_SUITE(LevelsTest, Structures);

// A narrow window, so ArrayLevels moves prices between its window and its sorted array.
template <class Levels>
Levels make(Arena& arena) {
  return Levels(arena, LevelsConfig{8});
}

TYPED_TEST(LevelsTest, MatchesAnOrderedMap) {
  using Levels = typename TypeParam::Levels;
  using Side = typename TypeParam::S;
  Arena arena(1 << 20);
  Levels levels = make<Levels>(arena);
  std::map<std::uint32_t, std::uint32_t> model;  // price -> count marker
  std::mt19937 rng(11);
  // Sub-dollar prices, whole cents and prices with no tick, around a level that drifts.
  const std::uint32_t centres[] = {50, 9'990, 10'000, 1'500'000, 2'000'000'000};
  for (int step = 0; step < 20'000; ++step) {
    const std::uint32_t centre = centres[(step / 2000) % 5];
    if (step % 4000 == 0) {
      // Every other new centre starts on an empty side; at the others the last centre's levels
      // stay, so ArrayLevels moves levels both ways when its window recentres.
      for (const auto& [p, c] : model) {
        const Level* level = levels.find(p);
        ASSERT_TRUE(level != nullptr);
        levels.erase(*level);
      }
      model.clear();
    }
    const auto offset = static_cast<std::uint32_t>(rng() % 40);
    const std::uint32_t step_size = rng() % 3 == 0 ? 1 : 100;
    std::uint32_t price = centre + offset * step_size;
    if (price > 2'000'000'000) price = 2'000'000'000 - (price - 2'000'000'000);
    if (model.contains(price)) {
      const Level* found = levels.find(price);
      ASSERT_TRUE(found != nullptr);
      ASSERT_EQ(found->count, model[price]);
      if (rng() % 2 == 0) {
        levels.erase(*found);
        model.erase(price);
      }
    } else {
      ASSERT_EQ(levels.find(price), nullptr);
      Level& l = levels.insert(price);
      l.count = static_cast<std::uint32_t>(step + 1);
      model[price] = l.count;
    }
    ASSERT_EQ(levels.size(), model.size());
    std::vector<std::uint32_t> got, expected;
    levels.for_each([&](const Level& l) {
      got.push_back(l.price);
      return true;
    });
    for (const auto& [p, c] : model) expected.push_back(p);
    if (!Side::better(2, 1)) {
      // asks: lowest first, as the map already is
    } else {
      std::reverse(expected.begin(), expected.end());
    }
    ASSERT_EQ(got, expected) << "step " << step;
    if (model.empty()) {
      ASSERT_EQ(levels.best(), nullptr);
    } else {
      const Level* best = levels.best();
      ASSERT_TRUE(best != nullptr);
      ASSERT_EQ(best->price, expected.front());
    }
  }
}

// A side with levels at every depth up to 24 finds each, and finds none between them or at either
// end of the prices, where the levels that SortedLevels keeps ahead of its first have theirs.
TYPED_TEST(LevelsTest, FindsEachLevelAndNoOther) {
  using Levels = typename TypeParam::Levels;
  Arena arena(1 << 16);
  Levels levels = make<Levels>(arena);
  std::vector<std::uint32_t> in;
  const auto check = [&] {
    for (const std::uint32_t price : {0u, 20'150u, 20'250u, 22'450u, 40'000u, UINT32_MAX}) {
      const bool there = std::find(in.begin(), in.end(), price) != in.end();
      ASSERT_EQ(levels.find(price) != nullptr, there) << price << " of " << in.size();
    }
    for (const std::uint32_t price : in) {
      const Level* level = levels.find(price);
      ASSERT_TRUE(level != nullptr) << price << " of " << in.size();
      ASSERT_EQ(level->price, price);
    }
  };
  check();
  for (std::uint32_t k = 0; k < 24; ++k) {
    in.push_back(20'100 + 100 * (k * 7 % 24));
    levels.insert(in.back());
    check();
  }
  for (const std::uint32_t end : {0u, UINT32_MAX}) {
    in.push_back(end);
    levels.insert(end);
    check();
  }
  while (!in.empty()) {
    const Level* last = levels.find(in.back());
    ASSERT_TRUE(last != nullptr);
    levels.erase(*last);
    in.pop_back();
    check();
  }
}

// A book makes two level structures for each of 65,536 locates before any order arrives.
TYPED_TEST(LevelsTest, TakeNothingFromTheArenaUntilTheFirstInsert) {
  using Levels = typename TypeParam::Levels;
  Arena arena(1 << 16);
  Levels levels = make<Levels>(arena);
  EXPECT_EQ(arena.used(), 0u);
  levels.insert(10'000);
  EXPECT_GT(arena.used(), 0u);
}

TYPED_TEST(LevelsTest, ForEachStopsWhenAsked) {
  using Levels = typename TypeParam::Levels;
  Arena arena(1 << 16);
  Levels levels = make<Levels>(arena);
  for (std::uint32_t p = 10'000; p < 11'000; p += 100) levels.insert(p).count = 1;
  int seen = 0;
  levels.for_each([&](const Level&) { return ++seen < 3; });
  EXPECT_EQ(seen, 3);
}

}  // namespace
