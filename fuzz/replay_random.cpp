// Without libFuzzer (GCC builds): feeds a structure-aware fuzz target a fixed number of random
// inputs from a seeded generator; the target turns any bytes into a valid session.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

int main(int argc, char** argv) {
  const long iterations = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 1000;
  std::uint64_t x = 0x2545F4914F6CDD1Du;
  std::vector<std::uint8_t> input;
  try {
    for (long it = 0; it < iterations; ++it) {
      x ^= x << 13;
      x ^= x >> 7;
      x ^= x << 17;
      input.resize(x % 8192);
      for (auto& b : input) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        b = static_cast<std::uint8_t>(x);
      }
      LLVMFuzzerTestOneInput(input.data(), input.size());
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
  std::printf("%ld inputs\n", iterations);
  return 0;
}
