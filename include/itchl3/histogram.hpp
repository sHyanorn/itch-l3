#pragma once

// Counts of timer readings in cycles, for the per-message latency of PROTOCOL.md 6.4. Values below
// 128 have a bucket each; above, each power of two is cut into 128 buckets of equal width, so a
// bucket is at most 1/128 of its lower bound wide. Buckets reach 2^48 cycles (about a day at
// 3 GHz); larger values are counted in the last one. Memory is taken in the constructor (D012).

#include <bit>
#include <cstdint>
#include <vector>

namespace itchl3 {

class CycleHistogram {
 public:
  static constexpr unsigned kSubBits = 7;  // 128 buckets per power of two
  static constexpr unsigned kTopBits = 48;
  static constexpr std::size_t kBuckets = (kTopBits - kSubBits + 1) << kSubBits;

  CycleHistogram() : counts_(kBuckets) {}

  static std::size_t bucket_of(std::uint64_t v) noexcept {
    if (v >> kTopBits != 0) return kBuckets - 1;
    if (v < (std::uint64_t{1} << kSubBits)) return static_cast<std::size_t>(v);
    const unsigned shift = static_cast<unsigned>(std::bit_width(v)) - 1 - kSubBits;
    return (std::size_t{shift + 1} << kSubBits) + static_cast<std::size_t>((v >> shift) & 127);
  }

  static std::uint64_t lower_bound(std::size_t bucket) noexcept {
    if (bucket < (std::size_t{1} << kSubBits)) return bucket;
    const unsigned shift = static_cast<unsigned>(bucket >> kSubBits) - 1;
    return (std::uint64_t{128} + (bucket & 127)) << shift;
  }

  void add(std::uint64_t v) noexcept {
    ++counts_[bucket_of(v)];
    ++count_;
    if (v > max_) max_ = v;
  }

  std::uint64_t count() const noexcept { return count_; }
  std::uint64_t(max)() const noexcept { return max_; }  // parenthesised: windows.h may define max

  // The lower bound of the bucket that holds the value of rank ceil(count * per_million / 10^6),
  // ranks counted from 1 in ascending order; 0 if nothing was added.
  std::uint64_t percentile(std::uint32_t per_million) const noexcept {
    if (count_ == 0) return 0;
    std::uint64_t rank = (count_ * per_million + 999'999) / 1'000'000;
    if (rank == 0) rank = 1;
    std::uint64_t seen = 0;
    for (std::size_t i = 0; i < kBuckets; ++i) {
      seen += counts_[i];
      if (seen >= rank) return lower_bound(i);
    }
    return lower_bound(kBuckets - 1);
  }

 private:
  std::vector<std::uint64_t> counts_;
  std::uint64_t count_ = 0;
  std::uint64_t max_ = 0;
};

}  // namespace itchl3
