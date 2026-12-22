#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace itchl3 {

// The compressed input is damaged or ends inside a gzip member, or the input is empty (check C2).
class GzipError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Streams the decompressed bytes of a gzip file through zlib's API (D006). A file may hold several
// gzip members (RFC 1952, section 2.2); when one ends and input remains, the next one is started.
// zlib checks each member's CRC-32 and length field and reports a mismatch as an error. A file that
// does not start with the gzip magic bytes 1f 8b is plain: its bytes are the stream (D040).
class GzipReader {
 public:
  static constexpr std::size_t kInputBlock = 1 << 20;

  explicit GzipReader(const std::string& path);  // path in UTF-8 on Windows too
  ~GzipReader();
  GzipReader(const GzipReader&) = delete;
  GzipReader& operator=(const GzipReader&) = delete;
  GzipReader(GzipReader&&) = delete;
  GzipReader& operator=(GzipReader&&) = delete;

  // Writes up to cap bytes to out and returns how many. Fewer than cap only at the end of the
  // input, after the last member's trailer was checked, or when damaged input follows: then the
  // bytes before the damage are returned and the next call throws GzipError. An empty file throws
  // GzipError at the first call.
  std::size_t read(std::uint8_t* out, std::size_t cap);

  // Throws GzipError, before the first read, unless the input is gzip: for an input that has to be
  // decompressed, such as that of `itchl3 inflate`. The message names the input's first bytes.
  void expect_gzip() const;

  bool gzip() const noexcept { return gzip_; }
  std::uint64_t members() const noexcept { return members_; }  // 0 for a plain file
  std::uint64_t compressed_bytes() const noexcept { return compressed_bytes_; }  // the file's bytes

 private:
  friend class ThreadedGzipReader;  // for the file's descriptor after a fork
  void fill();  // decompresses into the stream's output window until it is full or input ends
  std::size_t read_plain(std::uint8_t* out, std::size_t cap);
  struct Stream;
  std::FILE* file_;
  std::unique_ptr<Stream> stream_;
  std::vector<std::uint8_t> input_;
  bool gzip_ = false;
  std::size_t head_ = 0;  // a plain file's first bytes, read to tell it from gzip, still in input_
  bool eof_ = false;
  bool in_member_ = false;
  std::string pending_error_;
  std::uint64_t members_ = 0;
  std::uint64_t compressed_bytes_ = 0;
};

// A GzipReader that unpacks on a thread of its own, up to kBlocks blocks ahead of read, for callers
// that are not timed (D053). The thread makes the calls of GzipReader::read that the caller would
// make, so every block, error, members() and compressed_bytes() is the same. It starts once the
// caller has read kFirst full blocks, so that a small file does not pay for it, and ends with the
// input or at an error; the destructor stops it within a block. Input that is plain or not a
// regular file, such as a pipe, is read without it, and so is any file where the process may use
// one CPU only or can start no thread. After a fork, open the file in each process: only a reader
// whose thread ran at the fork opens it again by itself, at its next read, and any other shares its
// place in the file with the parent's.
class ThreadedGzipReader {
 public:
  static constexpr std::size_t kFirst = 4;   // full blocks read before the thread starts
  static constexpr std::size_t kBlocks = 4;  // blocks the thread reads ahead

  explicit ThreadedGzipReader(const std::string& path);
  ~ThreadedGzipReader();
  ThreadedGzipReader(const ThreadedGzipReader&) = delete;
  ThreadedGzipReader& operator=(const ThreadedGzipReader&) = delete;
  ThreadedGzipReader(ThreadedGzipReader&&) = delete;
  ThreadedGzipReader& operator=(ThreadedGzipReader&&) = delete;

  // As GzipReader::read. Every call takes the same cap, the size of a block.
  std::size_t read(std::uint8_t* out, std::size_t cap);

  bool gzip() const noexcept;
  std::uint64_t members() const noexcept;           // as of the last read
  std::uint64_t compressed_bytes() const noexcept;  // as of the last read

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace itchl3
