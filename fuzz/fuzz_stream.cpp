// Fuzz target: arbitrary bytes as a decompressed stream through framer, decoder, checks and the
// books of all three level structures (run_books.hpp). Seeds: fuzz_corpus; dictionary: itch.dict.
#include <cstddef>
#include <cstdint>

#include "run_books.hpp"

namespace {

const itchl3::HandlerConfig kConfig{4096, 8192, 8 << 20, 16, 'Q', true};

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  itchl3::fuzz::run_all(kConfig, data, size);
  return 0;
}
