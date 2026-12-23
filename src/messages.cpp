#include "itchl3/messages.hpp"

namespace itchl3 {

namespace {

std::string describe(std::uint64_t offset, unsigned char type, std::size_t expected,
                     std::size_t actual) {
  if (actual == 0) return "frame at offset " + std::to_string(offset) + " is empty, not a message";
  std::string s = "frame at offset " + std::to_string(offset) + ": type 0x";
  constexpr char kHex[] = "0123456789abcdef";
  s += kHex[type >> 4];
  s += kHex[type & 0xF];
  if (type >= 0x20 && type < 0x7F) {
    s += " '";
    s += static_cast<char>(type);
    s += "'";
  }
  if (expected == 0)
    return s + " is not in SPEC.md section 4 (length " + std::to_string(actual) + ")";
  s += " has length " + std::to_string(actual) + ", expected " + std::to_string(expected);
  // The first message of a day, so a day of another version stops here.
  if (type == 'S') s += "; the file may be of an older version of ITCH, and this reads 5.0";
  return s;
}

}  // namespace

FrameError::FrameError(std::uint64_t offset_, unsigned char type_, std::size_t expected_,
                       std::size_t actual_)
    : std::runtime_error(describe(offset_, type_, expected_, actual_)),
      offset(offset_),
      type(type_),
      expected(expected_),
      actual(actual_) {}

}  // namespace itchl3
