// Writes the seed corpora of the fuzz targets from the synthetic sessions of tests/synth.hpp:
// DIR/stream/ holds whole sessions for fuzz_stream, DIR/book/ choice bytes for fuzz_book.
// Usage: fuzz_corpus DIR
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "../tests/synth.hpp"

namespace {

using itchl3::test::Bytes;
using itchl3::test::message;
using itchl3::test::Stream;

void write(const std::filesystem::path& path, const Bytes& bytes) {
  std::ofstream f(path, std::ios::binary);
  f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (!f) throw std::runtime_error("cannot write " + path.string());
}

// Every type of SPEC.md section 4 once, in a session.
Stream every_type() {
  Stream b;
  const std::pair<char, std::size_t> counted[] = {{'Y', 20}, {'L', 26}, {'V', 35}, {'W', 12},
                                                  {'K', 28}, {'J', 35}, {'P', 44}, {'Q', 40},
                                                  {'B', 19}, {'I', 50}, {'N', 20}, {'O', 48}};
  for (const auto& [type, len] : counted) b.frame(message(type, len, 1, 1));
  b.trading_action(1, 'T').operational_halt(1, 'Q', 'H').operational_halt(1, 'Q', 'T');
  b.add(1, 1, 'B', 100, 1'000'000).add_mpid(1, 2, 'S', 200, 1'010'000);
  b.executed(1, 1, 10).executed_with_price(1, 1, 10, 'Y', 1'000'000).cancel(1, 2, 50);
  b.replace(1, 2, 3, 300, 1'020'000).del(1, 3);
  return b;
}

// Many levels on both sides of two symbols, with replace chains that walk the price.
Stream deep_books() {
  Stream b;
  std::uint64_t ref = 1;
  for (std::uint32_t i = 0; i < 300; ++i) {
    const auto locate = static_cast<std::uint16_t>(1 + i % 2);
    b.add(locate, ref++, 'B', 100 + i, 1'000'000 - 100 * i);
    b.add(locate, ref++, 'S', 100 + i, 1'010'000 + 100 * i);
  }
  const auto locate_of = [](std::uint64_t r) {
    return static_cast<std::uint16_t>(1 + (r - 1) / 2 % 2);
  };
  for (std::uint64_t r = 1; r < 200; r += 2) b.replace(locate_of(r), r, 10'000 + r, 50, 990'000);
  for (std::uint64_t r = 2; r < 200; r += 4) b.executed(locate_of(r), r, 1);
  return b;
}

// Prices below 1.0000, between whole cents and far apart, which move ArrayLevels' window.
Stream scattered_prices() {
  Stream b;
  const std::uint32_t prices[] = {50,        9'999,     10'000,     10'050,
                                  1'500'000, 1'500'001, 20'000'000, 2'000'000'000};
  std::uint64_t ref = 1;
  for (int round = 0; round < 4; ++round) {
    for (const std::uint32_t p : prices) b.add(1, ref++, round % 2 ? 'S' : 'B', 100, p);
    for (std::uint64_t r = ref - 8; r < ref; r += 3) b.del(1, r);
  }
  return b;
}

int run(const std::filesystem::path& dir) {
  std::filesystem::create_directories(dir / "stream");
  std::filesystem::create_directories(dir / "book");
  write(dir / "stream" / "every_type", Stream::session(every_type()).bytes);
  write(dir / "stream" / "deep_books", Stream::session(deep_books(), 2).bytes);
  write(dir / "stream" / "scattered_prices", Stream::session(scattered_prices()).bytes);
  write(dir / "stream" / "empty_session", Stream::session(Stream{}).bytes);
  // For fuzz_book: each byte pattern drives a different mix of operations.
  for (unsigned seed = 0; seed < 8; ++seed) {
    Bytes b(2048);
    std::uint32_t x = 2463534242u + seed;
    for (auto& v : b) {
      x ^= x << 13;
      x ^= x >> 17;
      x ^= x << 5;
      v = static_cast<std::uint8_t>(x >> (seed % 4 * 8));
    }
    write(dir / "book" / ("random_" + std::to_string(seed)), b);
  }
  write(dir / "book" / "adds_only", Bytes(1024, 0));
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fputs("usage: fuzz_corpus DIR\n", stderr);
    return 2;
  }
  try {
    return run(argv[1]);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "fuzz_corpus: %s\n", e.what());
    return 1;
  }
}
