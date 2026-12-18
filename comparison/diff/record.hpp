#pragma once

// The record every driver of the all-symbol comparison writes after each order message (A, F, E,
// C, X, D, U), and the hash of the book it carries (PROTOCOL.md version 4, section 2). Shared by
// the three drivers and the comparator, so each is compiled with its implementation's language
// standard; C++17 is the lowest of them.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace diff {

constexpr int kDepth = 5;  // levels per side in the hash

// One level as an implementation reports it: price with four implied decimals, total shares.
struct Level {
  std::uint64_t price = 0;
  std::uint64_t shares = 0;
  std::uint64_t orders = 0;  // in exports only, not hashed
};

// The two sides' best levels, best first; a side with fewer levels has a smaller count.
struct Depth {
  Level bid[kDepth];
  Level ask[kDepth];
  int bids = 0;
  int asks = 0;
};

inline bool is_order_message(unsigned char type) {
  switch (type) {
    case 'A':
    case 'F':
    case 'E':
    case 'C':
    case 'X':
    case 'D':
    case 'U':
      return true;
    default:
      return false;
  }
}

// One multiply-xor step per 64-bit word. Each step is a bijection of the state for a fixed word,
// and two different words give different states from the same state, so two books that differ in
// one word (a price, a share count or a level count) always hash differently.
class Hasher {
 public:
  void word(std::uint64_t w) { h_ = (h_ ^ w) * 0x100000001b3ULL; }
  std::uint64_t done() const {
    std::uint64_t z = h_;  // the splitmix64 finalizer, also a bijection
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }

 private:
  std::uint64_t h_ = 0xcbf29ce484222325ULL;
};

// The words, in order: the bid count shifted left by 8 and or-ed with the ask count, then price and
// shares of each bid level, best first, then of each ask level.
inline std::uint64_t depth_hash(const Depth& d) {
  Hasher h;
  h.word(static_cast<std::uint64_t>(d.bids) << 8 | static_cast<std::uint64_t>(d.asks));
  for (int i = 0; i < d.bids; ++i) {
    h.word(d.bid[i].price);
    h.word(d.bid[i].shares);
  }
  for (int i = 0; i < d.asks; ++i) {
    h.word(d.ask[i].price);
    h.word(d.ask[i].shares);
  }
  return h.done();
}

// 24 bytes, little-endian: frame (8), hash (8), locate (2), type (1), zeros (5). The frame is the
// 0-based index of the frame in the file, the end frame included in the count if it comes earlier.
struct Record {
  std::uint64_t frame = 0;
  std::uint64_t hash = 0;
  std::uint16_t locate = 0;
  unsigned char type = 0;
};

constexpr std::size_t kRecordBytes = 24;

inline void encode(const Record& r, unsigned char* out) {
  for (int i = 0; i < 8; ++i) out[i] = static_cast<unsigned char>(r.frame >> (8 * i));
  for (int i = 0; i < 8; ++i) out[8 + i] = static_cast<unsigned char>(r.hash >> (8 * i));
  out[16] = static_cast<unsigned char>(r.locate);
  out[17] = static_cast<unsigned char>(r.locate >> 8);
  out[18] = r.type;
  for (int i = 19; i < 24; ++i) out[i] = 0;
}

inline Record decode(const unsigned char* in) {
  Record r;
  for (int i = 7; i >= 0; --i) r.frame = r.frame << 8 | in[i];
  for (int i = 7; i >= 0; --i) r.hash = r.hash << 8 | in[8 + i];
  r.locate = static_cast<std::uint16_t>(in[16] | in[17] << 8);
  r.type = in[18];
  return r;
}

// Buffered writer of records to a file or pipe.
class RecordWriter {
 public:
  explicit RecordWriter(const std::string& path) : f_(std::fopen(path.c_str(), "wb")) {
    if (f_ == nullptr) throw std::runtime_error("cannot open " + path);
  }
  ~RecordWriter() {
    if (f_ != nullptr) std::fclose(f_);
  }
  RecordWriter(const RecordWriter&) = delete;
  RecordWriter& operator=(const RecordWriter&) = delete;

  void put(const Record& r) {
    if (used_ + kRecordBytes > sizeof buf_) flush();
    encode(r, buf_ + used_);
    used_ += kRecordBytes;
    ++count_;
  }
  void flush() {
    if (used_ > 0 && std::fwrite(buf_, 1, used_, f_) != used_)
      throw std::runtime_error("record write failed");
    used_ = 0;
  }
  void close() {
    flush();
    if (std::fclose(f_) != 0) throw std::runtime_error("record close failed");
    f_ = nullptr;
  }
  std::uint64_t count() const { return count_; }

 private:
  std::FILE* f_;
  unsigned char buf_[kRecordBytes * 43690] = {};
  std::size_t used_ = 0;
  std::uint64_t count_ = 0;
};

}  // namespace diff
