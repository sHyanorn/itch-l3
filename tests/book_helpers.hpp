#pragma once

// Runs synthetic streams through a Study and reads its books back, for the book tests.

#include <gtest/gtest.h>

#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "itchl3/frame_reader.hpp"
#include "itchl3/study.hpp"
#include "synth.hpp"

namespace itchl3::test {

// The three level structures, each with the open and the paged order index, and the structure of
// the Python package with its index, as types for typed tests.
template <template <class> class Levels, class OrderIndexType>
struct Use {
  template <class S>
  using L = Levels<S>;
  using Index = OrderIndexType;
};
using UseMap = Use<MapLevels, OrderIndex>;
using UseSorted = Use<SortedLevels, OrderIndex>;
using UseArray = Use<ArrayLevels, OrderIndex>;
using UseMapPaged = Use<MapLevels, PagedOrderIndex>;
using UseSortedPaged = Use<SortedLevels, PagedOrderIndex>;
using UseArrayPaged = Use<ArrayLevels, PagedOrderIndex>;
using UseSortedGrowing = Use<SortedLevels, GrowingPagedOrderIndex>;
using Structures = ::testing::Types<UseMap, UseSorted, UseArray, UseMapPaged, UseSortedPaged,
                                    UseArrayPaged, UseSortedGrowing>;

// A paged index for references below 2^24 in 1,024 pages, 2 MiB, in place of the defaults' 1 GiB.
inline StudyConfig with_small_pages(StudyConfig c) {
  c.max_ref = std::uint64_t{1} << 24;
  c.index_pages = 1024;
  return c;
}

// Small capacities; a window of 16 ticks, so ArrayLevels also uses its sorted array.
inline StudyConfig small_config(char market = 'Q') {
  return with_small_pages(StudyConfig{1 << 14, 1 << 15, 8 << 20, 16, market, true});
}

template <class U>
using StudyOf = Study<U::template L, typename U::Index>;

template <class U>
std::unique_ptr<StudyOf<U>> make_study(char market = 'Q') {
  return std::make_unique<StudyOf<U>>(small_config(market));
}

template <class H>
void feed(H& h, const Stream& s) {
  MemorySource src(s.bytes.data(), s.bytes.size());
  FrameReader<MemorySource> frames(src, 4096);
  while (frames.next_block([&](std::uint64_t off, Payload p) {
    if (!p.empty()) h.on_payload(off, p);
  })) {
  }
}

using LevelRow = std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>;  // price, total, count
using QueueRow = std::pair<std::uint64_t, std::uint32_t>;                  // reference, shares

// One side's levels from the best price, each with its queue from the head.
template <class H>
std::vector<std::pair<LevelRow, std::vector<QueueRow>>> side_of(const H& h, std::uint16_t locate,
                                                                char side) {
  std::vector<std::pair<LevelRow, std::vector<QueueRow>>> out;
  const auto collect = [&](const auto& levels) {
    levels.for_each([&](const Level& l) {
      std::vector<QueueRow> q;
      for (std::uint32_t s = l.head; s != kNil; s = h.book().pool()[s].next) {
        q.emplace_back(h.book().pool()[s].ref, h.book().pool()[s].shares);
      }
      out.emplace_back(LevelRow{l.price, l.total, l.count}, std::move(q));
      return true;
    });
  };
  if (side == 'B') {
    collect(h.book().sides(locate).bids);
  } else {
    collect(h.book().sides(locate).asks);
  }
  return out;
}

}  // namespace itchl3::test
