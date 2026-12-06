// Fuzz target: arbitrary bytes as a decompressed stream through framer, decoder, checks and the
// books of all three level structures (run_books.hpp). Seeds: fuzz_corpus; dictionary: itch.dict.
#include <cstddef>
#include <cstdint>

#include "run_books.hpp"

namespace {

// The paged index gets as many pages as the pool has orders, so only its cap can stop it first.
const itchl3::StudyConfig kConfig = [] {
  itchl3::StudyConfig c{4096, 8192, 8 << 20, 16, 'Q', true};
  c.index_pages = 4096;
  return c;
}();

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  itchl3::fuzz::run_all(kConfig, data, size);
  return 0;
}
