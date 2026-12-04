#pragma once

// Runs a decompressed stream through framer, decoder, checks and the books of all three level
// structures, for the fuzz targets. A frame that breaks C1, a stream that ends inside a frame, an
// invalid Buy/Sell Indicator or a full capacity is an expected way to stop; a crash, a sanitizer
// report, a broken invariant (SPEC.md section 8) or books that differ between the three structures
// after the same input is a defect, and aborts.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>

#include "itchl3/check.hpp"
#include "itchl3/completeness.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/messages.hpp"
#include "itchl3/study.hpp"

namespace itchl3::fuzz {

// The outcome of one structure's run: false comparable if a capacity ran out, in which case the
// structures may stop at different messages and are not compared.
struct Outcome {
  bool comparable = true;
  std::uint64_t digest = 0;
  std::uint64_t a1_failures = 0;  // messages of every type and kind that failed A1
};

template <template <class> class L>
Outcome run(const StudyConfig& config, const std::uint8_t* data, std::size_t size) {
  // One instance per structure, reset per input: building 65,536 books for every input is too slow.
  static Completeness* completeness = new Completeness();
  static Study<L>* study = new Study<L>(config);
  completeness->reset();
  study->reset();
  MemorySource src(data, size);
  FrameReader<MemorySource> frames(src, 64);
  Outcome out;
  try {
    const auto none = [](const auto&, const Completeness&, const auto&) {};
    while (frames.next_block(
        [&](std::uint64_t off, Payload p) { read_frame(*completeness, *study, off, p, none); })) {
    }
  } catch (const InvariantError&) {
    throw;  // a defect: ends the fuzz run as a crash
  } catch (const CapacityError&) {
    out.comparable = false;
  } catch (...) {
    // C1, C2 or an invalid field: an expected way to stop. current_stop rethrows anything else.
    static_cast<void>(current_stop());
  }
  study->book().check_invariants();  // throws InvariantError, which ends the fuzz run as a crash
  out.digest = digest(study->book());
  for (const auto& kinds : study->counts().a1) {
    for (const std::uint64_t n : kinds) out.a1_failures += n;
  }
  return out;
}

// Runs all three structures and aborts if their books differ, or, when the caller knows how many
// messages fail A1, if a structure counted another number.
inline void run_all(const StudyConfig& config, const std::uint8_t* data, std::size_t size,
                    std::optional<std::uint64_t> expected_a1 = std::nullopt) {
  const Outcome map = run<MapLevels>(config, data, size);
  const Outcome sorted = run<SortedLevels>(config, data, size);
  const Outcome array = run<ArrayLevels>(config, data, size);
  if (!map.comparable || !sorted.comparable || !array.comparable) return;
  if (map.digest != sorted.digest || map.digest != array.digest) {
    std::fprintf(stderr, "level structures disagree: %016llx %016llx %016llx\n",
                 static_cast<unsigned long long>(map.digest),
                 static_cast<unsigned long long>(sorted.digest),
                 static_cast<unsigned long long>(array.digest));
    std::abort();
  }
  for (const Outcome* o : {&map, &sorted, &array}) {
    if (expected_a1 && o->a1_failures != *expected_a1) {
      std::fprintf(stderr, "%llu A1 failures, expected %llu\n",
                   static_cast<unsigned long long>(o->a1_failures),
                   static_cast<unsigned long long>(*expected_a1));
      std::abort();
    }
  }
}

}  // namespace itchl3::fuzz
