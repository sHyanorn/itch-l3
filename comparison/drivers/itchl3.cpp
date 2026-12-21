// This repository's book on the same harness as the other implementations, to check that the
// harness and `itchl3 bench --mode book` agree: Book<SortedLevels> with no listener, sized from the
// correctness run's peak as itchl3 bench sizes it (src/app.cpp), every frame passed to on_payload.

#include <algorithm>
#include <bit>
#include <cstdint>
#include <memory>

#include "harness.hpp"
#include "itchl3/book.hpp"
#include "itchl3/levels.hpp"

namespace {

using BookType = itchl3::Book<itchl3::SortedLevels>;
std::unique_ptr<BookType> book;

std::string setup(const compare::Input& in) {
  if (in.peak == 0 || in.peak > (std::uint64_t{1} << 30)) return "--peak must be 1 to 2^30";
  itchl3::BookConfig config;
  config.orders = std::bit_ceil(static_cast<std::uint32_t>(in.peak));
  config.index_slots = std::max<std::uint32_t>(8, 2 * config.orders);
  config.arena_touch_bytes = static_cast<std::size_t>(in.arena_touch_mib) << 20;
  book = std::make_unique<BookType>(config);
  return {};
}

std::uint64_t process(const compare::Input& in) {
  std::uint64_t messages = 0;
  std::size_t pos = 0;
  while (in.size - pos >= 2) {
    const std::size_t len = std::size_t{in.data[pos]} << 8 | in.data[pos + 1];
    if (len == 0) break;  // end frame
    // A frame of a type outside SPEC.md section 4 is skipped, as the book's readers skip it (D048).
    if (itchl3::kMessageLength[in.data[pos + 2]] != 0) {
      book->on_payload(pos, itchl3::Payload(in.data + pos + 2, len));
      ++messages;
    }
    pos += 2 + len;
  }
  return messages;
}

}  // namespace

int main(int argc, char** argv) {
  return compare::run(argc, argv, {"itchl3-harness", setup, process});
}
