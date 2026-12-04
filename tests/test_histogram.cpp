#include <gtest/gtest.h>

#include <cstdint>

#include "itchl3/histogram.hpp"

namespace {

using itchl3::CycleHistogram;

TEST(CycleHistogram, KeepsValuesBelow128Exactly) {
  for (std::uint64_t v = 0; v < 128; ++v) {
    EXPECT_EQ(CycleHistogram::bucket_of(v), v);
    EXPECT_EQ(CycleHistogram::lower_bound(v), v);
  }
}

TEST(CycleHistogram, BucketsAreContiguousAndAtMostAOneIn128ShareOfTheirLowerBound) {
  for (std::size_t i = 0; i + 1 < CycleHistogram::kBuckets; ++i) {
    const std::uint64_t lo = CycleHistogram::lower_bound(i);
    const std::uint64_t next = CycleHistogram::lower_bound(i + 1);
    ASSERT_LT(lo, next) << "bucket " << i;
    if (i >= 128) {
      ASSERT_LE((next - lo) * 128, lo) << "bucket " << i;
    }
    ASSERT_EQ(CycleHistogram::bucket_of(lo), i);
    ASSERT_EQ(CycleHistogram::bucket_of(next - 1), i);
  }
  const std::uint64_t top = std::uint64_t{1} << 48;
  EXPECT_EQ(CycleHistogram::bucket_of(top - 1), CycleHistogram::kBuckets - 1);
  EXPECT_EQ(CycleHistogram::bucket_of(top), CycleHistogram::kBuckets - 1);
  EXPECT_EQ(CycleHistogram::bucket_of(UINT64_MAX), CycleHistogram::kBuckets - 1);
}

TEST(CycleHistogram, GivesPercentilesAsBucketLowerBounds) {
  CycleHistogram h;
  for (std::uint64_t v = 1000; v >= 1; --v) h.add(v);
  EXPECT_EQ(h.count(), 1000u);
  EXPECT_EQ(h.percentile(0), 1u);           // rank 1
  EXPECT_EQ(h.percentile(500'000), 500u);   // rank 500, a bucket of width 2 from 500
  EXPECT_EQ(h.percentile(990'000), 988u);   // rank 990, in the bucket of width 4 from 988
  EXPECT_EQ(h.percentile(999'001), 1000u);  // rank ceil(999.001) = 1000
  EXPECT_EQ(h.percentile(1'000'000), 1000u);
  EXPECT_EQ(h.max(), 1000u);
}

TEST(CycleHistogram, KeepsTheMaximumExactly) {
  CycleHistogram h;
  h.add(123'456'789);
  h.add(5);
  h.add(std::uint64_t{1} << 50);  // beyond the last bucket: counted there, kept as the maximum
  EXPECT_EQ(h.max(), std::uint64_t{1} << 50);
  EXPECT_EQ(h.count(), 3u);
  EXPECT_EQ(h.percentile(1'000'000), CycleHistogram::lower_bound(CycleHistogram::kBuckets - 1));
  EXPECT_LE(h.percentile(500'000), 123'456'789u);
  EXPECT_GT(h.percentile(500'000) * 129 / 128, 123'456'789u);
}

TEST(CycleHistogram, IsEmptyAtFirst) {
  const CycleHistogram h;
  EXPECT_EQ(h.count(), 0u);
  EXPECT_EQ(h.max(), 0u);
  EXPECT_EQ(h.percentile(990'000), 0u);
}

}  // namespace
