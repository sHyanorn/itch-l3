#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace itchl3 {

// The compressed input is damaged or ends inside a gzip member (check C2).
class GzipError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Streams the decompressed bytes of a gzip file through zlib's API (D006). A file may hold several
// gzip members (RFC 1952, section 2.2); when one ends and input remains, the next one is started.
// zlib checks each member's CRC-32 and length field and reports a mismatch as an error.
class GzipReader {
 public:
  static constexpr std::size_t kInputBlock = 1 << 20;

  explicit GzipReader(const std::string& path);
  ~GzipReader();
  GzipReader(const GzipReader&) = delete;
  GzipReader& operator=(const GzipReader&) = delete;
  GzipReader(GzipReader&&) = delete;
  GzipReader& operator=(GzipReader&&) = delete;

  // Writes up to cap bytes to out and returns how many. Fewer than cap only at the end of the
  // input, after the last member's trailer was checked, or when damaged input follows: then the
  // bytes before the damage are returned and the next call throws GzipError.
  std::size_t read(std::uint8_t* out, std::size_t cap);

  std::uint64_t members() const noexcept { return members_; }
  std::uint64_t compressed_bytes() const noexcept { return compressed_bytes_; }

 private:
  void fill();  // decompresses into the stream's output window until it is full or input ends
  struct Stream;
  std::FILE* file_;
  std::unique_ptr<Stream> stream_;
  std::vector<std::uint8_t> input_;
  bool eof_ = false;
  bool in_member_ = false;
  std::string pending_error_;
  std::uint64_t members_ = 0;
  std::uint64_t compressed_bytes_ = 0;
};

}  // namespace itchl3
