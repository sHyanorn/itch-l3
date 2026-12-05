// A program that uses the installed package: writes a gzip file of four frames (a System Event, an
// Add Order, an Order Executed and the end frame), reads it back through GzipReader and FrameReader
// into a Book, then runs run_check of the study over the same file.
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "itchl3/book.hpp"
#include "itchl3/check.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"

namespace {

using Bytes = std::vector<std::uint8_t>;

void put_be(Bytes& b, std::size_t at, std::uint64_t v, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) {
    b[at + i] = static_cast<std::uint8_t>(v >> (8 * (n - 1 - i)));
  }
}

void put_le(Bytes& b, std::uint64_t v, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

// A message of the given type and length, stock locate 7, as a frame: the length, then the bytes.
Bytes frame(char type, std::size_t length) {
  Bytes f(2 + length);
  put_be(f, 0, length, 2);
  f[2] = static_cast<std::uint8_t>(type);
  put_be(f, 3, 7, 2);
  return f;
}

std::uint32_t crc32(const Bytes& data) {
  std::uint32_t c = 0xFFFFFFFFu;
  for (const std::uint8_t byte : data) {
    c ^= byte;
    for (int k = 0; k < 8; ++k) c = (c & 1u) != 0 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
  }
  return ~c;
}

// One gzip member holding the data in a single stored (uncompressed) deflate block (RFC 1951 and
// 1952), so that the file is written without a compressor and inflated by the installed one.
Bytes gzip_stored(const Bytes& data) {
  Bytes g = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff, 1};
  put_le(g, data.size(), 2);
  put_le(g, ~data.size() & 0xFFFFu, 2);
  g.insert(g.end(), data.begin(), data.end());
  put_le(g, crc32(data), 4);
  put_le(g, data.size(), 4);
  return g;
}

int fail(const char* what) {
  std::fprintf(stderr, "installed_consumer: %s\n", what);
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string path = argc > 1 ? argv[1] : "installed_consumer.itch.gz";

  Bytes stream;
  Bytes event = frame('S', itchl3::SystemEvent::kLength);
  event[2 + 11] = 'O';
  Bytes add = frame('A', itchl3::AddOrder::kLength);
  put_be(add, 2 + 11, 1, 8);  // reference 1
  add[2 + 19] = 'B';
  put_be(add, 2 + 20, 100, 4);  // 100 shares
  for (std::size_t i = 0; i < 8; ++i) add[2 + 24 + i] = static_cast<std::uint8_t>("TEST    "[i]);
  put_be(add, 2 + 32, 10'000, 4);  // 1.0000
  Bytes executed = frame('E', itchl3::OrderExecuted::kLength);
  put_be(executed, 2 + 11, 1, 8);
  put_be(executed, 2 + 19, 40, 4);  // 40 shares
  put_be(executed, 2 + 23, 1, 8);   // match number
  for (const Bytes* f : {&event, &add, &executed}) {
    stream.insert(stream.end(), f->begin(), f->end());
  }
  stream.insert(stream.end(), {0, 0});  // the end frame

  const Bytes file = gzip_stored(stream);
  std::FILE* out = std::fopen(path.c_str(), "wb");
  if (out == nullptr) return fail("cannot write the file");
  const bool written = std::fwrite(file.data(), 1, file.size(), out) == file.size();
  if (std::fclose(out) != 0 || !written) return fail("cannot write the file");

  auto book = std::make_unique<itchl3::Book<itchl3::SortedLevels>>(
      itchl3::BookConfig{16, 32, std::size_t{1} << 20, {}, 0});
  itchl3::GzipReader gz(path);
  itchl3::FrameReader<itchl3::GzipReader> frames(gz);
  std::uint64_t messages = 0;
  while (frames.next_block([&](std::uint64_t offset, itchl3::Payload payload) {
    if (payload.empty()) return;  // the end frame
    book->on_payload(offset, payload);
    ++messages;
  })) {
  }
  const auto best = book->best(7, 'B');
  if (messages != 3 || !best || best->price != 10'000 || best->shares != 60 || best->orders != 1) {
    return fail("the book differs from the messages");
  }

  itchl3::CheckOptions options;
  options.study.orders = 16;
  options.study.index_slots = 32;
  options.study.arena_bytes = std::size_t{1} << 20;
  const itchl3::CheckResult r = itchl3::run_check(path, options);
  if (!r.completed() || r.c1 != itchl3::Status::kMet || r.c2 != itchl3::Status::kMet ||
      r.completeness.messages != 3 || r.book.peak_live != 1 || r.book.live_at_end != 1) {
    return fail("run_check differs from the messages");
  }
  std::printf("3 messages; best bid %u for %llu shares\n", best->price,
              static_cast<unsigned long long>(best->shares));
  return 0;
}
