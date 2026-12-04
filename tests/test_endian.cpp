#include <gtest/gtest.h>

#include <array>
#include <cstdint>

#include "itchl3/endian.hpp"

namespace {

using itchl3::load_be;
using itchl3::load_be48;

TEST(Endian, ReadsBigEndianAtEveryAlignment) {
  // Bytes 01 02 ... 0f; each read starts one byte later, so most are unaligned.
  std::array<std::uint8_t, 16> b{};
  for (std::size_t i = 0; i < b.size(); ++i) b[i] = static_cast<std::uint8_t>(i + 1);
  for (std::size_t off = 0; off < 8; ++off) {
    const auto x = static_cast<std::uint64_t>(off + 1);
    EXPECT_EQ(load_be<std::uint8_t>(&b[off]), x);
    EXPECT_EQ(load_be<std::uint16_t>(&b[off]), (x << 8) | (x + 1));
    EXPECT_EQ(load_be<std::uint32_t>(&b[off]),
              (x << 24) | ((x + 1) << 16) | ((x + 2) << 8) | (x + 3));
    std::uint64_t expect64 = 0;
    for (std::uint64_t k = 0; k < 8; ++k) expect64 = (expect64 << 8) | (x + k);
    EXPECT_EQ(load_be<std::uint64_t>(&b[off]), expect64);
  }
}

TEST(Endian, ReadsSixByteTimestamp) {
  // 23:59:59.999999999 after midnight is 86,399,999,999,999 ns = 0x4E94914EFFFF.
  const std::array<std::uint8_t, 6> b{0x4E, 0x94, 0x91, 0x4E, 0xFF, 0xFF};
  EXPECT_EQ(load_be48(b.data()), 86'399'999'999'999u);
}

}  // namespace
