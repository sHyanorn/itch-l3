// Structure-aware fuzz target over the book. The input steers the choices of a generator that
// writes a valid session: adds (A, F), executions (E, C), cancels (X), deletes (D) and replaces (U)
// of the orders it has added, over four symbols whose prices drift, so that inputs reach books with
// many live orders, replace chains, sorted arrays that grow and windows that move. About one
// message in sixteen names a reference that is not live, or another symbol's, or too many shares,
// on purpose (A1). The session then runs as in fuzz_stream.cpp (run_books.hpp), and each structure
// must count exactly the A1 failures the generator wrote.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "../tests/synth.hpp"
#include "run_books.hpp"

namespace {

using itchl3::test::Stream;

// The paged index gets as many pages as the pool has orders, so it never fills first.
const itchl3::StudyConfig kConfig = [] {
  itchl3::StudyConfig c{8192, 16384, 16 << 20, 16, 'Q', true};
  c.index_pages = 8192;
  return c;
}();
constexpr std::uint16_t kSymbols = 4;
constexpr std::size_t kMaxMessages = 4096;
constexpr std::uint32_t kMaxPrice = 2'000'000'000;  // 200,000.0000, the largest Price (4)

// The input read as a sequence of choices; 0 once it is used up.
class Choices {
 public:
  Choices(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
  bool done() const noexcept { return pos_ >= size_; }
  // A value below bound, from one byte, or two if bound exceeds 256.
  std::uint32_t below(std::uint32_t bound) noexcept {
    std::uint32_t v = next();
    if (bound > 256) v = v << 8 | next();
    return bound == 0 ? 0 : v % bound;
  }

 private:
  std::uint32_t next() noexcept { return pos_ < size_ ? data_[pos_++] : 0; }
  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t pos_ = 0;
};

struct LiveOrder {
  std::uint64_t ref;
  std::uint16_t locate;
  char side;
  std::uint32_t price;
  std::uint32_t shares;
};

class Session {
 public:
  explicit Session(Choices& c) : c_(c) {
    s_.system_event('O');
    for (std::uint16_t l = 1; l <= kSymbols; ++l) s_.directory(l, "F" + std::to_string(l));
    s_.system_event('S');
    for (std::uint16_t l = 1; l <= kSymbols; ++l) s_.trading_action(l, 'T');
    s_.system_event('Q');
    mid_.fill(1'000'000);  // 100.0000
  }

  std::uint64_t a1_failures() const noexcept { return wrong_; }

  const Stream& write() {
    for (std::size_t n = 0; n < kMaxMessages && !c_.done(); ++n) step();
    s_.system_event('M', ts_).system_event('E', ts_).system_event('C', ts_).end_frame();
    return s_;
  }

 private:
  void step() {
    ++ts_;
    const std::uint32_t op = c_.below(16);
    if (op < 6 || live_.empty()) {
      add();
    } else if (op < 8) {
      reduce(c_.below(2) == 0 ? 'E' : 'C');
    } else if (op < 9) {
      reduce('X');
    } else if (op < 11) {
      remove();
    } else if (op < 14) {
      replace();
    } else if (op < 15) {
      wrong();
    } else {
      drift();
    }
  }

  // A price around the side's moving mid: mostly near it, some far, some below 1.0000 (a tick per
  // unit) and some between whole cents (no tick).
  std::uint32_t price(std::uint16_t locate, char side) {
    const std::int64_t mid = mid_[index(locate, side)];
    std::int64_t p = 0;
    switch (c_.below(8)) {
      case 5:
        p = mid + 100 * (static_cast<std::int64_t>(c_.below(8000)) - 4000);
        break;
      case 6:
        p = c_.below(10'000);
        break;
      case 7:
        p = mid + c_.below(100);
        break;
      default:
        p = mid + 100 * (static_cast<std::int64_t>(c_.below(48)) - 24);
        break;
    }
    return static_cast<std::uint32_t>(std::clamp<std::int64_t>(p, 1, kMaxPrice));
  }

  static std::size_t index(std::uint16_t locate, char side) {
    return 2 * static_cast<std::size_t>(locate - 1) + (side == 'B' ? 0 : 1);
  }

  std::size_t pick() { return c_.below(static_cast<std::uint32_t>(live_.size())); }

  void add() {
    const auto locate = static_cast<std::uint16_t>(1 + c_.below(kSymbols));
    const char side = c_.below(2) == 0 ? 'B' : 'S';
    const std::uint32_t shares = c_.below(32) == 0 ? 0 : 1 + c_.below(1000);
    const std::uint32_t p = price(locate, side);
    const std::uint64_t ref = next_ref_++;
    if (c_.below(2) == 0) {
      s_.add(locate, ref, side, shares, p, ts_);
    } else {
      s_.add_mpid(locate, ref, side, shares, p, ts_);
    }
    live_.push_back({ref, locate, side, p, shares});
  }

  // E, C or X of part or all of a live order's shares.
  void reduce(char type) {
    const std::size_t i = pick();
    LiveOrder& o = live_[i];
    if (o.shares == 0) {
      remove();
      return;
    }
    const std::uint32_t n = c_.below(4) == 0 ? o.shares : 1 + c_.below(o.shares);
    if (type == 'E') {
      s_.executed(o.locate, o.ref, n, ts_);
    } else if (type == 'C') {
      s_.executed_with_price(o.locate, o.ref, n, c_.below(2) == 0 ? 'Y' : 'N', o.price, ts_);
    } else {
      s_.cancel(o.locate, o.ref, n, ts_);
    }
    o.shares -= n;
    if (o.shares == 0) erase(i);
  }

  void remove() {
    const std::size_t i = pick();
    s_.del(live_[i].locate, live_[i].ref, ts_);
    erase(i);
  }

  // U: the new order keeps the side and symbol; its price moves a little or jumps.
  void replace() {
    LiveOrder& o = live_[pick()];
    const std::uint64_t ref = next_ref_++;
    const std::uint32_t p = c_.below(2) == 0
                                ? price(o.locate, o.side)
                                : std::clamp<std::uint32_t>(o.price + 100, 1, kMaxPrice);
    const std::uint32_t shares = 1 + c_.below(1000);
    s_.replace(o.locate, o.ref, ref, shares, p, ts_);
    o = {ref, o.locate, o.side, p, shares};
  }

  // A message that fails A1 and leaves the book unchanged.
  void wrong() {
    ++wrong_;
    const LiveOrder& o = live_[pick()];
    switch (c_.below(5)) {
      case 0:  // unknown reference
        s_.executed(o.locate, next_ref_ + 1'000'000, 1, ts_);
        break;
      case 1:  // another symbol's order
        s_.del(static_cast<std::uint16_t>(o.locate % kSymbols + 1), o.ref, ts_);
        break;
      case 2:  // more shares than the order has
        s_.cancel(o.locate, o.ref, o.shares + 1, ts_);
        break;
      case 3:  // an add under a live reference
        s_.add(o.locate, o.ref, o.side, 100, o.price, ts_);
        break;
      default:  // a replace whose new reference is live
        s_.replace(o.locate, o.ref, live_[pick()].ref, 100, o.price, ts_);
        break;
    }
  }

  // Moves one side's mid, so new orders land away from the levels already there.
  void drift() {
    const auto locate = static_cast<std::uint16_t>(1 + c_.below(kSymbols));
    std::uint32_t& mid = mid_[index(locate, c_.below(2) == 0 ? 'B' : 'S')];
    const std::int64_t moved = mid + 100 * (static_cast<std::int64_t>(c_.below(2000)) - 1000);
    mid = static_cast<std::uint32_t>(std::clamp<std::int64_t>(moved, 100, kMaxPrice));
  }

  void erase(std::size_t i) {
    live_[i] = live_.back();
    live_.pop_back();
  }

  Choices& c_;
  Stream s_;
  std::vector<LiveOrder> live_;
  std::array<std::uint32_t, std::size_t{2} * kSymbols> mid_{};
  std::uint64_t next_ref_ = 1;
  std::uint64_t ts_ = 0;
  std::uint64_t wrong_ = 0;
};

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  Choices choices(data, size);
  Session session(choices);
  const Stream& s = session.write();
  itchl3::fuzz::run_all(kConfig, s.bytes.data(), s.bytes.size(), session.a1_failures());
  return 0;
}
