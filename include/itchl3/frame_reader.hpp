#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "itchl3/endian.hpp"

namespace itchl3 {

// The decompressed stream ends inside a frame (check C2).
class TruncatedStream : public std::runtime_error {
 public:
  TruncatedStream(std::uint64_t at, std::size_t pending)
      : std::runtime_error("stream ends inside the frame at offset " + std::to_string(at) +
                           " with " + std::to_string(pending) + " bytes of it"),
        offset(at) {}
  std::uint64_t offset;
};

// Splits a byte stream into BinaryFILE frames: a two-byte big-endian length, then the payload.
// Reads the source one block at a time; a frame cut by a block boundary is carried into the next
// block. Source needs `std::size_t read(std::uint8_t* out, std::size_t cap)` that returns fewer
// than cap bytes only at the end of the stream.
template <class Source>
class FrameReader {
 public:
  static constexpr std::size_t kMaxFrame = 2 + 0xFFFF;

  explicit FrameReader(Source& source, std::size_t block = std::size_t{1} << 20)
      : source_(source), block_(block), buf_(block + kMaxFrame) {}

  // Reads the next block and calls on_frame(offset, payload) for every complete frame in it, the
  // payload a span of the frame's bytes after its length field and offset that field's position
  // in the stream. Returns false once the stream
  // is exhausted; throws TruncatedStream if it ends inside a frame.
  template <class OnFrame>
  bool next_block(OnFrame&& on_frame) {
    if (fill() == 0) return false;
    parse(on_frame);
    return true;
  }

  // next_block in two steps, so that a benchmark can time parse alone. fill reads the next block
  // behind the bytes carried from the last one and returns its size, 0 once the stream is
  // exhausted; it throws TruncatedStream if the stream ends inside a frame.
  std::size_t fill() {
    const std::size_t n = source_.read(buf_.data() + carry_, block_);
    if (n == 0 && carry_ > 0) throw TruncatedStream(offset_, carry_);
    read_ = n;
    return n;
  }

  // Calls on_frame for every complete frame of the block that fill read, and carries the rest.
  template <class OnFrame>
  void parse(OnFrame&& on_frame) {
    const std::size_t end = carry_ + read_;
    std::size_t pos = 0;
    while (end - pos >= 2) {
      const std::size_t len = load_be<std::uint16_t>(buf_.data() + pos);
      if (end - pos - 2 < len) break;
      on_frame(offset_ + pos, Payload(buf_.data() + pos + 2, len));
      pos += 2 + len;
    }
    carry_ = end - pos;
    std::memmove(buf_.data(), buf_.data() + pos, carry_);
    offset_ += pos;
    stream_bytes_ += read_;
    read_ = 0;
  }

  // parse, and before each frame calls ahead(payload) for every frame up to kAhead frames later in
  // the block not passed to it yet, so that a reader can prefetch what those frames will touch.
  // Each frame of the block goes to ahead once, in order, and before it goes to on_frame.
  template <std::size_t kAhead, class OnFrame, class Ahead>
  void parse_ahead(OnFrame&& on_frame, Ahead&& ahead) {
    const std::size_t end = carry_ + read_;
    std::size_t pos = 0;
    std::size_t next = 0;  // the first frame not yet passed to ahead
    std::size_t lead = 0;  // frames passed to ahead and not yet to on_frame
    while (end - pos >= 2) {
      const std::size_t len = load_be<std::uint16_t>(buf_.data() + pos);
      if (end - pos - 2 < len) break;
      while (lead <= kAhead && end - next >= 2) {
        const std::size_t n = load_be<std::uint16_t>(buf_.data() + next);
        if (end - next - 2 < n) break;
        ahead(Payload(buf_.data() + next + 2, n));
        next += 2 + n;
        ++lead;
      }
      on_frame(offset_ + pos, Payload(buf_.data() + pos + 2, len));
      --lead;
      pos += 2 + len;
    }
    carry_ = end - pos;
    std::memmove(buf_.data(), buf_.data() + pos, carry_);
    offset_ += pos;
    stream_bytes_ += read_;
    read_ = 0;
  }

  std::uint64_t stream_bytes() const noexcept { return stream_bytes_; }

 private:
  Source& source_;
  std::size_t block_;
  std::vector<std::uint8_t> buf_;
  std::size_t carry_ = 0;
  std::size_t read_ = 0;  // bytes of the last fill not yet parsed
  std::uint64_t offset_ = 0;
  std::uint64_t stream_bytes_ = 0;
};

// Splits bytes that arrive in pieces of any size, as from a network, into the frames FrameReader
// gives for the same stream. A frame inside one piece is passed on in place; a frame cut by the end
// of a piece is copied, at most 65,537 bytes, and completed from the next. Memory is taken in the
// constructor only.
class FrameParser {
 public:
  static constexpr std::size_t kMaxFrame = 2 + 0xFFFF;

  FrameParser() : carry_(kMaxFrame) {}

  // Calls on_frame(offset, payload) for every frame that the bytes fed so far complete.
  template <class OnFrame>
  void feed(Payload bytes, OnFrame&& on_frame) {
    stream_bytes_ += bytes.size();
    std::size_t pos = 0;
    if (pending_ > 0) {
      if (pending_ < 2) pos += take(bytes, pos, 2);
      if (pending_ < 2) return;
      const std::size_t total = std::size_t{2} + load_be<std::uint16_t>(carry_.data());
      pos += take(bytes, pos, total);
      if (pending_ < total) return;
      pending_ = 0;
      on_frame(offset_, Payload(carry_.data() + 2, total - 2));
      offset_ += total;
    }
    while (bytes.size() - pos >= 2) {
      const std::size_t len = load_be<std::uint16_t>(bytes.data() + pos);
      if (bytes.size() - pos - 2 < len) break;
      on_frame(offset_, bytes.subspan(pos + 2, len));
      offset_ += 2 + len;
      pos += 2 + len;
    }
    pending_ = 0;
    take(bytes, pos, bytes.size() - pos);
  }

  // Throws TruncatedStream if the bytes fed so far end inside a frame.
  void finish() const {
    if (pending_ > 0) throw TruncatedStream(offset_, pending_);
  }

  std::uint64_t stream_bytes() const noexcept { return stream_bytes_; }

 private:
  // Copies bytes from pos into the carried frame until it holds up to `upto` bytes; returns how
  // many it copied.
  std::size_t take(Payload bytes, std::size_t pos, std::size_t upto) {
    const std::size_t n = std::min(upto - pending_, bytes.size() - pos);
    if (n > 0) std::memcpy(carry_.data() + pending_, bytes.data() + pos, n);
    pending_ += n;
    return n;
  }

  std::vector<std::uint8_t> carry_;
  std::size_t pending_ = 0;  // bytes of the carried frame, its length field included
  std::uint64_t offset_ = 0;
  std::uint64_t stream_bytes_ = 0;
};

// A source over bytes in memory, for tests, fuzzing and the in-memory benchmark mode.
class MemorySource {
 public:
  MemorySource(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
  std::size_t read(std::uint8_t* out, std::size_t cap) noexcept {
    const std::size_t n = cap < size_ - pos_ ? cap : size_ - pos_;
    if (n > 0) std::memcpy(out, data_ + pos_, n);
    pos_ += n;
    return n;
  }

 private:
  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t pos_ = 0;
};

}  // namespace itchl3
