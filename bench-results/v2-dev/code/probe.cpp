// Counts on one file the price-level lookups that ArrayLevels serves from its window and from its
// sorted array, how often its windows were placed or moved, and the level arena it used (PLAN.md,
// `window`). Built by probe.sh against a clone's headers and libraries.
// Usage: probe FILE
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include "itchl3/book.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"

namespace {

using namespace itchl3;

struct Counts {
  std::uint64_t window = 0;
  std::uint64_t sorted = 0;
  const Arena* arena = nullptr;
};
Counts counts;

// ArrayLevels with every lookup counted by where its price lives.
template <class Side>
class Counted : public ArrayLevels<Side> {
 public:
  Counted(Arena& arena, const LevelsConfig& config) : ArrayLevels<Side>(arena, config) {
    counts.arena = &arena;
  }
  Level* find(std::uint32_t price) noexcept {
    ++(this->in_window(price) ? counts.window : counts.sorted);
    return ArrayLevels<Side>::find(price);
  }
};

// The placements and moves of every window, or null where ArrayLevels does not count them.
template <class B>
std::string recentrings(const B& book) {
  if constexpr (requires { book.sides(0).bids.recentrings(); }) {
    std::uint64_t n = 0;
    for (std::size_t l = 0; l < kLocates; ++l) {
      const auto& s = book.sides(static_cast<std::uint16_t>(l));
      n += s.bids.recentrings() + s.asks.recentrings();
    }
    return std::to_string(n);
  } else {
    return "null";
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: probe FILE\n");
    return 2;
  }
  // Pool and index for 1,048,576 live orders, above the peaks of both development files.
  auto book = std::make_unique<Book<Counted>>(BookConfig{1 << 20, 1 << 21, std::size_t{512} << 20});
  GzipReader gz(argv[1]);
  FrameReader<GzipReader> frames(gz);
  std::uint64_t messages = 0;
  while (frames.next_block([&](std::uint64_t offset, Payload p) {
    if (p.empty()) return;  // an end frame
    ++messages;
    book->on_payload(offset, p);
  })) {
  }
  const std::uint64_t lookups = counts.window + counts.sorted;
  std::printf(
      "{\"messages\": %llu, \"lookups\": %llu, \"window\": %llu, \"sorted\": %llu, "
      "\"sorted_per_mille\": %llu, \"recentrings\": %s, \"arena_bytes\": %llu}\n",
      static_cast<unsigned long long>(messages), static_cast<unsigned long long>(lookups),
      static_cast<unsigned long long>(counts.window),
      static_cast<unsigned long long>(counts.sorted),
      static_cast<unsigned long long>(counts.sorted * 1000 / lookups), recentrings(*book).c_str(),
      static_cast<unsigned long long>(counts.arena->used()));
  return 0;
}
