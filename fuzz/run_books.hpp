#pragma once

// Runs a decompressed stream through framer, decoder, checks and seven books, for the fuzz targets:
// those of all three level structures with the open and the paged order index, and of the sorted
// levels with the growing paged one. A frame that breaks C1, a stream that ends inside a frame, an
// invalid Buy/Sell Indicator or a full capacity is an expected way to stop; a crash, a sanitizer
// report, a broken invariant (SPEC.md section 8) or books that differ between the seven after the
// same input is a defect, and aborts.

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

template <template <class> class L, class Index>
Outcome run(const StudyConfig& config, const std::uint8_t* data, std::size_t size) {
  // One instance per structure and index, reset per input: building 65,536 books for every input
  // is too slow.
  static Completeness* completeness = new Completeness();
  static Study<L, Index>* study = new Study<L, Index>(config);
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

// Runs the seven books and aborts if two that ran to the same end differ, or, when the caller knows
// how many messages fail A1, if one counted another number. A capacity can run out in the paged
// index and not in the others (a reference at its cap), so its three books and the other four are
// compared among themselves, and all with each other when all seven ran.
inline void run_all(const StudyConfig& config, const std::uint8_t* data, std::size_t size,
                    std::optional<std::uint64_t> expected_a1 = std::nullopt) {
  const Outcome all[] = {
      run<MapLevels, OrderIndex>(config, data, size),
      run<SortedLevels, OrderIndex>(config, data, size),
      run<ArrayLevels, OrderIndex>(config, data, size),
      run<SortedLevels, GrowingPagedOrderIndex>(config, data, size),
      run<MapLevels, PagedOrderIndex>(config, data, size),
      run<SortedLevels, PagedOrderIndex>(config, data, size),
      run<ArrayLevels, PagedOrderIndex>(config, data, size),
  };
  const auto comparable = [&](std::size_t first, std::size_t n) {
    for (std::size_t i = first; i < first + n; ++i) {
      if (!all[i].comparable) return false;
    }
    return true;
  };
  const auto same = [&](std::size_t first, std::size_t n) {
    for (std::size_t i = first; i < first + n; ++i) {
      if (all[i].digest != all[first].digest) {
        std::fprintf(stderr, "books disagree: book %zu %016llx, book %zu %016llx\n", first,
                     static_cast<unsigned long long>(all[first].digest), i,
                     static_cast<unsigned long long>(all[i].digest));
        std::abort();
      }
      if (expected_a1 && all[i].a1_failures != *expected_a1) {
        std::fprintf(stderr, "%llu A1 failures, expected %llu\n",
                     static_cast<unsigned long long>(all[i].a1_failures),
                     static_cast<unsigned long long>(*expected_a1));
        std::abort();
      }
    }
  };
  if (comparable(0, 7)) {
    same(0, 7);
  } else {
    if (comparable(0, 4)) same(0, 4);
    if (comparable(4, 3)) same(4, 3);
  }
}

}  // namespace itchl3::fuzz
