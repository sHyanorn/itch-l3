// Fuzz target: arbitrary bytes as a decompressed stream through framer, decoder, checks and the
// books of all three level structures. A frame that breaks C1, a stream that ends inside a frame,
// an invalid Buy/Sell Indicator or a full pool is an expected way to stop; a crash, a sanitizer
// report, a broken invariant (SPEC.md section 8) or books that differ between the three structures
// after the same input is a defect.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "itchl3/check.hpp"
#include "itchl3/completeness.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/handler.hpp"
#include "itchl3/messages.hpp"

namespace {

const itchl3::HandlerConfig kConfig{4096, 8192, 8 << 20, 16, 'Q', true};

// Runs the input through one structure's books; returns false if a capacity ran out, in which case
// the structures may stop at different messages and are not compared.
template <template <class> class L>
bool run(const std::uint8_t* data, std::size_t size, std::uint64_t& digest) {
  // One instance per structure, reset per input: building 65,536 books for every input is too slow.
  static itchl3::Completeness* completeness = new itchl3::Completeness();
  static itchl3::Handler<L>* handler = new itchl3::Handler<L>(kConfig);
  completeness->reset();
  handler->reset();
  itchl3::MemorySource src(data, size);
  itchl3::FrameReader<itchl3::MemorySource> frames(src, 64);
  bool comparable = true;
  try {
    while (frames.next_block([&](std::uint64_t off, const std::uint8_t* p, std::size_t len) {
      completeness->on_frame(off, p, len);
      if (len > 0) handler->on_payload(off, p, len);
    })) {
    }
  } catch (const itchl3::InvariantError&) {
    throw;  // a defect: ends the fuzz run as a crash
  } catch (const itchl3::CapacityError&) {
    comparable = false;
  } catch (...) {
    // C1, C2 or an invalid field: an expected way to stop. current_stop rethrows anything else.
    static_cast<void>(itchl3::current_stop());
  }
  handler->check_invariants();  // throws InvariantError, which ends the fuzz run as a crash
  digest = handler->digest();
  return comparable;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  std::uint64_t map = 0, sorted = 0, array = 0;
  const bool a = run<itchl3::MapLevels>(data, size, map);
  const bool b = run<itchl3::SortedLevels>(data, size, sorted);
  const bool c = run<itchl3::ArrayLevels>(data, size, array);
  if (a && b && c && (map != sorted || map != array)) {
    std::fprintf(stderr, "level structures disagree: %016llx %016llx %016llx\n",
                 static_cast<unsigned long long>(map), static_cast<unsigned long long>(sorted),
                 static_cast<unsigned long long>(array));
    std::abort();
  }
  return 0;
}
