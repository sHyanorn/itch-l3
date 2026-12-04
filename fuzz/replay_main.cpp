// Without libFuzzer (GCC builds): feeds the fuzz target a fixed number of inputs from a seeded
// generator, half random bytes and half mutations of a valid synthetic session.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>

#include "../tests/synth.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): the generator's state
std::uint64_t g_state = 0x9E3779B97F4A7C15u;

std::uint64_t next() {
  g_state ^= g_state << 13;
  g_state ^= g_state >> 7;
  g_state ^= g_state << 17;
  return g_state;
}

std::size_t below(std::size_t n) { return n == 0 ? 0 : static_cast<std::size_t>(next() % n); }

}  // namespace

int run(int argc, char** argv) {
  const long iterations = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 10000;
  using itchl3::test::Stream;
  Stream body;
  for (std::uint32_t i = 1; i <= 50; ++i) {
    body.add(1 + static_cast<std::uint16_t>(i % 3), i, i % 2 ? 'B' : 'S', 100 * i, 10'000 * i, i);
    if (i % 4 == 0) body.executed(1 + static_cast<std::uint16_t>(i % 3), i, 50, i);
    if (i % 5 == 0) body.replace(1 + static_cast<std::uint16_t>(i % 3), i, 1000 + i, 10, 20'000, i);
    if (i % 7 == 0) body.del(1 + static_cast<std::uint16_t>(i % 3), i - 1, i);
  }
  const itchl3::test::Bytes valid = Stream::session(body, 3).bytes;

  for (long it = 0; it < iterations; ++it) {
    std::vector<std::uint8_t> input;
    if (it % 2 == 0) {
      input.resize(below(512));
      for (auto& b : input) b = static_cast<std::uint8_t>(next());
    } else {
      input = valid;
      const std::size_t edits = 1 + below(8);
      for (std::size_t e = 0; e < edits; ++e) {
        const std::size_t pos = below(input.size());
        switch (below(3)) {
          case 0:
            input[pos] = static_cast<std::uint8_t>(next());
            break;
          case 1:
            input.insert(input.begin() + static_cast<std::ptrdiff_t>(pos),
                         static_cast<std::uint8_t>(next()));
            break;
          default:
            input.erase(input.begin() + static_cast<std::ptrdiff_t>(pos));
            break;
        }
      }
    }
    LLVMFuzzerTestOneInput(input.data(), input.size());
  }
  std::printf("%ld inputs\n", iterations);
  return 0;
}

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
