#pragma once

// Builds synthetic BinaryFILE streams and gzip files for tests. The encoders write the fields at
// the offsets of SPEC.md section 4; the golden tests in test_messages.cpp check the decoder against
// literal bytes independently of this file.

#include <zlib.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace itchl3::test {

using Bytes = std::vector<std::uint8_t>;

inline void put(Bytes& b, std::size_t off, std::uint64_t v, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i)
    b[off + i] = static_cast<std::uint8_t>(v >> (8 * (n - 1 - i)));
}

inline void put_symbol(Bytes& b, std::size_t off, const std::string& s) {
  for (std::size_t i = 0; i < 8; ++i)
    b[off + i] = i < s.size() ? static_cast<std::uint8_t>(s[i]) : ' ';
}

inline Bytes message(char type, std::size_t len, std::uint16_t locate, std::uint64_t ts) {
  if (len < 11) throw std::invalid_argument("a message has at least its 11-byte header");
  Bytes b(len);
  b[0] = static_cast<std::uint8_t>(type);
  put(b, 1, locate, 2);
  put(b, 5, ts, 6);
  return b;
}

class Stream {
 public:
  Stream& frame(const Bytes& payload) {
    bytes.push_back(static_cast<std::uint8_t>(payload.size() >> 8));
    bytes.push_back(static_cast<std::uint8_t>(payload.size()));
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    return *this;
  }
  Stream& end_frame() { return frame({}); }

  Stream& system_event(char code, std::uint64_t ts = 0) {
    Bytes b = message('S', 12, 0, ts);
    b[11] = static_cast<std::uint8_t>(code);
    return frame(b);
  }
  Stream& directory(std::uint16_t locate, const std::string& symbol, std::uint64_t ts = 0) {
    Bytes b = message('R', 39, locate, ts);
    put_symbol(b, 11, symbol);
    return frame(b);
  }
  Stream& trading_action(std::uint16_t locate, char state, std::uint64_t ts = 0) {
    Bytes b = message('H', 25, locate, ts);
    b[19] = static_cast<std::uint8_t>(state);
    return frame(b);
  }
  Stream& operational_halt(std::uint16_t locate, char market, char action, std::uint64_t ts = 0) {
    Bytes b = message('h', 21, locate, ts);
    b[19] = static_cast<std::uint8_t>(market);
    b[20] = static_cast<std::uint8_t>(action);
    return frame(b);
  }
  Stream& add(std::uint16_t locate, std::uint64_t ref, char side, std::uint32_t shares,
              std::uint32_t price, std::uint64_t ts = 0) {
    Bytes b = message('A', 36, locate, ts);
    put(b, 11, ref, 8);
    b[19] = static_cast<std::uint8_t>(side);
    put(b, 20, shares, 4);
    put_symbol(b, 24, "SYM");
    put(b, 32, price, 4);
    return frame(b);
  }
  Stream& add_mpid(std::uint16_t locate, std::uint64_t ref, char side, std::uint32_t shares,
                   std::uint32_t price, std::uint64_t ts = 0) {
    Bytes b = message('F', 40, locate, ts);
    put(b, 11, ref, 8);
    b[19] = static_cast<std::uint8_t>(side);
    put(b, 20, shares, 4);
    put_symbol(b, 24, "SYM");
    put(b, 32, price, 4);
    for (std::size_t i = 0; i < 4; ++i)
      b[36 + i] = static_cast<std::uint8_t>("MPID"[i]);  // Attribution
    return frame(b);
  }
  Stream& executed(std::uint16_t locate, std::uint64_t ref, std::uint32_t shares,
                   std::uint64_t ts = 0) {
    Bytes b = message('E', 31, locate, ts);
    put(b, 11, ref, 8);
    put(b, 19, shares, 4);
    return frame(b);
  }
  Stream& executed_with_price(std::uint16_t locate, std::uint64_t ref, std::uint32_t shares,
                              char printable, std::uint32_t price, std::uint64_t ts = 0) {
    Bytes b = message('C', 36, locate, ts);
    put(b, 11, ref, 8);
    put(b, 19, shares, 4);
    b[31] = static_cast<std::uint8_t>(printable);
    put(b, 32, price, 4);
    return frame(b);
  }
  Stream& cancel(std::uint16_t locate, std::uint64_t ref, std::uint32_t shares,
                 std::uint64_t ts = 0) {
    Bytes b = message('X', 23, locate, ts);
    put(b, 11, ref, 8);
    put(b, 19, shares, 4);
    return frame(b);
  }
  Stream& del(std::uint16_t locate, std::uint64_t ref, std::uint64_t ts = 0) {
    Bytes b = message('D', 19, locate, ts);
    put(b, 11, ref, 8);
    return frame(b);
  }
  Stream& replace(std::uint16_t locate, std::uint64_t old_ref, std::uint64_t new_ref,
                  std::uint32_t shares, std::uint32_t price, std::uint64_t ts = 0) {
    Bytes b = message('U', 35, locate, ts);
    put(b, 11, old_ref, 8);
    put(b, 19, new_ref, 8);
    put(b, 27, shares, 4);
    put(b, 31, price, 4);
    return frame(b);
  }
  Stream& trade(std::uint16_t locate, std::uint64_t ts = 0) {
    return frame(message('P', 44, locate, ts));
  }

  // A whole session around the given body: O, S, Q before it; M, E, C and the end frame after.
  static Stream session(const Stream& body, std::uint16_t locates = 1) {
    Stream s;
    s.system_event('O');
    for (std::uint16_t l = 1; l <= locates; ++l) s.directory(l, "S" + std::to_string(l));
    s.system_event('S').system_event('Q');
    s.bytes.insert(s.bytes.end(), body.bytes.begin(), body.bytes.end());
    s.system_event('M').system_event('E').system_event('C').end_frame();
    return s;
  }

  Bytes bytes;
};

// Compresses data as `members` gzip members of about equal size.
inline Bytes gzip(const Bytes& data, std::size_t members = 1) {
  Bytes out;
  const std::size_t step = members == 0 ? data.size() : (data.size() + members - 1) / members;
  for (std::size_t start = 0, m = 0; m < members; ++m, start += step) {
    const std::size_t end = start + step < data.size() ? start + step : data.size();
    z_stream z{};
    if (deflateInit2(&z, 6, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
      throw std::runtime_error("deflateInit2");
    }
    Bytes buf(deflateBound(&z, static_cast<uLong>(end > start ? end - start : 0)) + 64);
    // zlib's input pointer is not const unless ZLIB_CONST is defined; deflate only reads it.
    z.next_in = const_cast<Bytef*>(  // NOLINT(cppcoreguidelines-pro-type-const-cast)
        data.data() + (start < data.size() ? start : data.size()));
    z.avail_in = static_cast<uInt>(end > start ? end - start : 0);
    z.next_out = buf.data();
    z.avail_out = static_cast<uInt>(buf.size());
    if (deflate(&z, Z_FINISH) != Z_STREAM_END) throw std::runtime_error("deflate");
    out.insert(out.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(z.total_out));
    deflateEnd(&z);
  }
  return out;
}

// A file in the temporary directory, removed when the object goes.
class TempFile {
 public:
  explicit TempFile(const Bytes& content, const std::string& name = "itchl3-test") {
    static int counter = 0;
    static const unsigned process = std::random_device{}();  // apart from other test processes
    path_ = (std::filesystem::temp_directory_path() /
             (name + "-" + std::to_string(process) + "-" + std::to_string(counter++)))
                .string();
    std::ofstream f(path_, std::ios::binary);
    f.write(reinterpret_cast<const char*>(content.data()),
            static_cast<std::streamsize>(content.size()));
    if (!f) throw std::runtime_error("cannot write " + path_);
  }
  ~TempFile() { std::filesystem::remove(path_); }
  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;
  TempFile(TempFile&&) = delete;
  TempFile& operator=(TempFile&&) = delete;
  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

}  // namespace itchl3::test
