// Microbenchmarks on synthetic data (PROTOCOL.md 6.8): decoding by message type and in the
// development file's mix (D005), the order index (D007), and the three level structures by
// distance from the best price (D009). Reported beside the slot; they choose nothing.
#include <benchmark/benchmark.h>

#include <array>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "itchl3/endian.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/messages.hpp"
#include "itchl3/orders.hpp"

namespace {

using namespace itchl3;

struct XorShift {
  std::uint64_t x = 88172645463325252u;
  std::uint64_t next() noexcept {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
  }
};

template <class T>
void keep(const T& m) noexcept {
  asm volatile("" : : "r"(&m) : "memory");
}

void BM_LoadBe64(benchmark::State& state) {
  std::array<std::uint8_t, 64> buf{};
  for (std::size_t i = 0; i < buf.size(); ++i) buf[i] = static_cast<std::uint8_t>(i * 7);
  std::size_t off = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(load_be<std::uint64_t>(&buf[off]));
    off = (off + 1) & 31;
  }
}
BENCHMARK(BM_LoadBe64);

// Messages of the development file by type: messages_by_type of `itchl3 check` on
// 20191230.BX_ITCH_50.gz, in the order of kMessageTypes.
constexpr std::array<std::uint64_t, kMessageTypes.size()> kDevelopmentMix = {
    6,      8906, 8961,   9013,     6171,    1,      0, 0, 0, 0,       12210139, 45058,
    578839, 2686, 348198, 11821540, 1741672, 134385, 0, 0, 0, 2241182, 0};

constexpr std::size_t kFrames = 4096;

// kFrames frames whose types follow the weights; the fields are pseudo-random, which decoding
// does not check.
std::vector<std::uint8_t> frames(const std::array<std::uint64_t, kMessageTypes.size()>& weights) {
  std::uint64_t total = 0;
  for (const std::uint64_t w : weights) total += w;
  XorShift rng;
  std::vector<std::uint8_t> out;
  for (std::size_t f = 0; f < kFrames; ++f) {
    std::uint64_t pick = rng.next() % total;
    std::size_t t = 0;
    while (pick >= weights[t]) pick -= weights[t++];
    const std::size_t len = kMessageLength[static_cast<unsigned char>(kMessageTypes[t])];
    out.push_back(static_cast<std::uint8_t>(len >> 8));
    out.push_back(static_cast<std::uint8_t>(len));
    out.push_back(static_cast<std::uint8_t>(kMessageTypes[t]));
    for (std::size_t i = 1; i < len; ++i) out.push_back(static_cast<std::uint8_t>(rng.next()));
  }
  return out;
}

void decode_frames(benchmark::State& state, const std::vector<std::uint8_t>& buf) {
  const auto visit = [](const auto& m) { keep(m); };
  for (auto _ : state) {
    for (std::size_t pos = 0; pos < buf.size();) {
      const std::size_t len = load_be<std::uint16_t>(buf.data() + pos);
      dispatch(Payload(buf.data() + pos + 2, len), pos, visit);
      pos += 2 + len;
    }
  }
  state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(kFrames));
}

void BM_Decode(benchmark::State& state, char type) {
  std::array<std::uint64_t, kMessageTypes.size()> weights{};
  for (std::size_t t = 0; t < weights.size(); ++t) weights[t] = kMessageTypes[t] == type ? 1 : 0;
  decode_frames(state, frames(weights));
}
BENCHMARK_CAPTURE(BM_Decode, A, 'A');
BENCHMARK_CAPTURE(BM_Decode, F, 'F');
BENCHMARK_CAPTURE(BM_Decode, E, 'E');
BENCHMARK_CAPTURE(BM_Decode, C, 'C');
BENCHMARK_CAPTURE(BM_Decode, X, 'X');
BENCHMARK_CAPTURE(BM_Decode, D, 'D');
BENCHMARK_CAPTURE(BM_Decode, U, 'U');
BENCHMARK_CAPTURE(BM_Decode, P, 'P');

void BM_DecodeDevelopmentMix(benchmark::State& state) {
  decode_frames(state, frames(kDevelopmentMix));
}
BENCHMARK(BM_DecodeDevelopmentMix);

// The index of 2^17 slots, the size a timed run takes for the development file's peak of 76,126
// live orders (D007), filled to range(0) percent with pseudo-random references.
constexpr std::uint32_t kIndexSlots = std::uint32_t{1} << 17;

std::vector<std::uint64_t> fill(OrderIndex& index, std::int64_t percent) {
  XorShift rng;
  std::vector<std::uint64_t> refs(kIndexSlots * static_cast<std::uint64_t>(percent) / 100);
  for (std::uint32_t i = 0; i < refs.size(); ++i) {
    refs[i] = rng.next();
    index.insert(refs[i], i);
  }
  return refs;
}

void BM_IndexFind(benchmark::State& state) {
  OrderIndex index(kIndexSlots);
  const std::vector<std::uint64_t> refs = fill(index, state.range(0));
  std::size_t i = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(index.find(refs[i]));
    if (++i == refs.size()) i = 0;
  }
  state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_IndexFind)->Arg(25)->Arg(50);

void BM_IndexInsertErase(benchmark::State& state) {
  OrderIndex index(kIndexSlots);
  fill(index, state.range(0));
  XorShift rng;
  rng.x = 0x9E3779B97F4A7C15u;  // other references than those in the index
  for (auto _ : state) {
    const std::uint64_t ref = rng.next();
    index.insert(ref, 0);
    index.erase(ref);
  }
  state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_IndexInsertErase)->Arg(25)->Arg(50);

// One bid side with range(0) levels two ticks (0.0200) apart from 100.0000 down, so a new price
// fits between any two. range(1) is the distance from the best price: find looks up the level
// there, and insert-erase adds and removes a price that lands at that distance.
constexpr std::uint32_t kBest = 1'000'000;
constexpr std::uint32_t kTick = 100;

template <class L>
L make_side(Arena& arena) {
  return L(arena, LevelsConfig{256});
}

template <class L>
void BM_LevelsFind(benchmark::State& state) {
  Arena arena(std::size_t{16} << 20);
  L side = make_side<L>(arena);
  const auto levels = static_cast<std::uint32_t>(state.range(0));
  for (std::uint32_t k = 0; k < levels; ++k) side.insert(kBest - 2 * kTick * k);
  const std::uint32_t price = kBest - 2 * kTick * static_cast<std::uint32_t>(state.range(1));
  for (auto _ : state) benchmark::DoNotOptimize(side.find(price));
  state.SetItemsProcessed(state.iterations());
}

template <class L>
void BM_LevelsInsertErase(benchmark::State& state) {
  Arena arena(std::size_t{16} << 20);
  L side = make_side<L>(arena);
  const auto levels = static_cast<std::uint32_t>(state.range(0));
  for (std::uint32_t k = 0; k < levels; ++k) side.insert(kBest - 2 * kTick * k);
  const auto d = static_cast<std::uint32_t>(state.range(1));
  const std::uint32_t price = d == 0 ? kBest + kTick : kBest - (2 * d - 1) * kTick;
  for (auto _ : state) {
    Level& level = side.insert(price);
    benchmark::DoNotOptimize(level);
    side.erase(level);
  }
  state.SetItemsProcessed(state.iterations());
}

void distances(benchmark::Benchmark* b) {
  for (const std::int64_t levels : {8, 64}) {
    for (const std::int64_t d : {0, 1, 4, 16, 63}) {
      if (d < levels) b->Args({levels, d});
    }
  }
}

BENCHMARK(BM_LevelsFind<MapLevels<BidSide>>)->Apply(distances);
BENCHMARK(BM_LevelsFind<SortedLevels<BidSide>>)->Apply(distances);
BENCHMARK(BM_LevelsFind<ArrayLevels<BidSide>>)->Apply(distances);
BENCHMARK(BM_LevelsInsertErase<MapLevels<BidSide>>)->Apply(distances);
BENCHMARK(BM_LevelsInsertErase<SortedLevels<BidSide>>)->Apply(distances);
BENCHMARK(BM_LevelsInsertErase<ArrayLevels<BidSide>>)->Apply(distances);

}  // namespace

BENCHMARK_MAIN();
