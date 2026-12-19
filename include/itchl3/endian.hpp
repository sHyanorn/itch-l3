#pragma once

#ifdef _MSC_VER
#include <stdlib.h>  // _byteswap_*
#endif

#include <bit>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <span>

namespace itchl3 {

static_assert(std::endian::native == std::endian::little,
              "the decoder assumes a little-endian host");

// A frame's payload: one message, its first byte the type.
using Payload = std::span<const std::uint8_t>;

// Reads a big-endian unsigned integer at an unaligned address. The default reads through memcpy,
// which is defined for any alignment; ITCHL3_DECODE_PACKED reads through a packed struct, a
// compiler extension kept for the comparison of D005.
template <std::unsigned_integral T>
inline T load_be(const std::uint8_t* p) noexcept {
#ifdef ITCHL3_DECODE_PACKED
  struct [[gnu::packed, gnu::may_alias]] Packed {
    T value;
  };
  T v = reinterpret_cast<const Packed*>(p)->value;
#else
  T v;
  std::memcpy(&v, p, sizeof v);
#endif
  if constexpr (sizeof(T) == 1) {
    return v;
#ifdef _MSC_VER
  } else if constexpr (sizeof(T) == 2) {
    return _byteswap_ushort(v);
  } else if constexpr (sizeof(T) == 4) {
    return static_cast<T>(_byteswap_ulong(v));
  } else {
    static_assert(sizeof(T) == 8);
    return _byteswap_uint64(v);
  }
#else
  } else if constexpr (sizeof(T) == 2) {
    return __builtin_bswap16(v);
  } else if constexpr (sizeof(T) == 4) {
    return __builtin_bswap32(v);
  } else {
    static_assert(sizeof(T) == 8);
    return __builtin_bswap64(v);
  }
#endif
}

// ITCH timestamps are 6-byte big-endian integers.
inline std::uint64_t load_be48(const std::uint8_t* p) noexcept {
  return (std::uint64_t{load_be<std::uint16_t>(p)} << 32) | load_be<std::uint32_t>(p + 2);
}

}  // namespace itchl3
