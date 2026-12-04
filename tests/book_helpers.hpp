#pragma once

// Runs synthetic streams through a Handler and reads its books back, for the book tests.

#include <memory>
#include <tuple>
#include <utility>
#include <vector>

#include "itchl3/frame_reader.hpp"
#include "itchl3/handler.hpp"
#include "synth.hpp"

namespace itchl3::test {

// The three level structures as types, for typed tests.
struct UseMap {
  template <class S>
  using L = MapLevels<S>;
};
struct UseSorted {
  template <class S>
  using L = SortedLevels<S>;
};
struct UseArray {
  template <class S>
  using L = ArrayLevels<S>;
};

// Small capacities; a window of 16 ticks, so ArrayLevels also uses its sorted array.
inline HandlerConfig small_config(char market = 'Q') {
  return HandlerConfig{1 << 14, 1 << 15, 8 << 20, 16, market, true};
}

template <class Use>
using HandlerOf = Handler<Use::template L>;

template <class Use>
std::unique_ptr<HandlerOf<Use>> make_handler(char market = 'Q') {
  return std::make_unique<HandlerOf<Use>>(small_config(market));
}

template <class H>
void feed(H& h, const Stream& s) {
  MemorySource src(s.bytes.data(), s.bytes.size());
  FrameReader<MemorySource> frames(src, 4096);
  while (frames.next_block([&](std::uint64_t off, const std::uint8_t* p, std::size_t len) {
    if (len > 0) h.on_payload(off, p, len);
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
      for (std::uint32_t s = l.head; s != kNil; s = h.pool()[s].next) {
        q.emplace_back(h.pool()[s].ref, h.pool()[s].shares);
      }
      out.emplace_back(LevelRow{l.price, l.total, l.count}, std::move(q));
      return true;
    });
  };
  if (side == 'B') {
    collect(h.book(locate).bids);
  } else {
    collect(h.book(locate).asks);
  }
  return out;
}

}  // namespace itchl3::test
