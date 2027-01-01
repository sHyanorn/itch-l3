// The time of the thread that keeps the books, alone: the package's own headers over an unpacked
// day, with the reading of the file left out. One build of this file for each set of switches of
// bench-results/python/r8/rough.patch; book_cost.py builds and runs them.
//
// Usage: book_cost prepare DAY.gz OUT       (writes OUT, the day unpacked, and OUT.slots)
//        book_cost pages OUT                (the pages of 2^3 to 2^13 neighbouring references that
//                                            hold a live order, at their most)
//        book_cost JOB OUT [MESSAGES]       (JOB: decode, book, trades or best_trades)
//
// prepare writes into the tracking number of each book message, which nothing here reads otherwise,
// how many levels of its side are better than its level: for a replace the old order's in the high
// byte and the new one's in the low byte, at most 255 each. OUT.slots holds the pool slot of each
// reference of a book message, four bytes each, in the order of the stream. A build with X_SLOTS
// puts them in place of the references before the timed part, so that its index has nothing to look
// up.
//
// The time is that of FrameReader::parse, block by block. digest is a hash of every book at the end
// of market hours, taken outside the time: the levels from the best price with their shares and
// their number of orders, and each order's shares in the order of its queue. It leaves the
// references out, since X_SLOTS changes them.
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "itchl3/book.hpp"
#include "itchl3/dump.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/study.hpp"

namespace {

using namespace itchl3;
using Clock = std::chrono::steady_clock;

#ifdef X_LINES
using Index = LineIndex;
#elif defined(X_PAGED)
using Index = PagedOrderIndex;
#else
using Index = OrderIndex;
#endif
#ifdef X_PLACED
template <class Side>
using Levels = PlacedLevels<Side>;
#else
template <class Side>
using Levels = SortedLevels<Side>;
#endif
using PlainBook = Book<Levels, RefusalCounts, Index>;
using TopStudy = Study<Levels, Index>;

void store_be(std::uint8_t* to, std::uint64_t value, int bytes) {
  for (int i = bytes; i-- > 0; value >>= 8) to[i] = static_cast<std::uint8_t>(value);
}

// The unpacked day, read ahead of the caller in pieces; with slots, every reference of a book
// message is replaced by its pool slot, which is done before the caller sees the bytes.
class Source {
 public:
  Source(const std::string& path, bool slots) : fd_(open(path.c_str(), O_RDONLY)) {
    if (fd_ < 0) throw std::runtime_error("cannot open " + path);
    if (!slots) return;
    slots_ = std::fopen((path + ".slots").c_str(), "rb");
    if (slots_ == nullptr) throw std::runtime_error("cannot open the slots of " + path);
    std::setvbuf(slots_, nullptr, _IOFBF, 1 << 16);
  }

  std::size_t read(std::uint8_t* out, std::size_t cap) {
    std::size_t n = 0;
    while (n < cap) {
      if (at_ == ready_ && !fill()) break;
      const std::size_t take = std::min(cap - n, ready_ - at_);
      std::memcpy(out + n, buf_.data() + at_, take);
      at_ += take;
      n += take;
    }
    return n;
  }

 private:
  static constexpr std::size_t kPiece = std::size_t{1} << 19;

  bool fill() {
    std::memmove(buf_.data(), buf_.data() + ready_, end_ - ready_);
    end_ -= ready_;
    at_ = ready_ = 0;
    const ssize_t n = ::read(fd_, buf_.data() + end_, kPiece);
    if (n < 0) throw std::runtime_error("read failed");
    end_ += static_cast<std::size_t>(n);
    if (n == 0 || slots_ == nullptr) {
      ready_ = end_;
      return ready_ > 0;
    }
    while (end_ - ready_ >= 2) {
      const std::size_t len = load_be<std::uint16_t>(buf_.data() + ready_);
      if (end_ - ready_ - 2 < len) break;
      if (len > 0) renumber(buf_.data() + ready_ + 2);
      ready_ += 2 + len;
    }
    return ready_ > 0;
  }

  void renumber(std::uint8_t* p) {
    const char type = static_cast<char>(p[0]);
    if (!is_book_message(type)) return;
    std::uint32_t slot[2];
    const std::size_t n = type == 'U' ? 2 : 1;
    if (std::fread(slot, 4, n, slots_) != n) throw std::runtime_error("the slots end early");
    for (std::size_t i = 0; i < n; ++i) store_be(p + 11 + 8 * i, slot[i], 8);
  }

  int fd_;
  std::FILE* slots_ = nullptr;
  std::vector<std::uint8_t> buf_ = std::vector<std::uint8_t>(2 * kPiece + (1 << 17));
  std::size_t at_ = 0, ready_ = 0, end_ = 0;
};

// How many levels of the side are better than the price.
std::uint32_t better(const PlainBook& book, std::uint16_t locate, char side, std::uint32_t price) {
  std::uint32_t n = 0;
  const auto count = [&](const Level& l) {
    if (side == 'B' ? l.price <= price : l.price >= price) return false;
    return ++n < 255;
  };
  if (side == 'B') {
    book.sides(locate).bids.for_each(count);
  } else {
    book.sides(locate).asks.for_each(count);
  }
  return n;
}

int prepare(const char* day, const std::string& out) {
  GzipReader gz(day);
  FrameReader<GzipReader> frames(gz);
  BookConfig config;
  config.prefault = false;
  auto book = std::make_unique<PlainBook>(config);
  std::FILE* plain = std::fopen(out.c_str(), "wb");
  std::FILE* slots = std::fopen((out + ".slots").c_str(), "wb");
  if (plain == nullptr || slots == nullptr) throw std::runtime_error("cannot write " + out);
  std::vector<std::uint8_t> copy;
  std::uint64_t adds = 0, removes = 0, far_adds = 0, far_removes = 0;
  std::uint64_t messages = 0;
  const auto level_of = [&](std::uint32_t slot) {
    const Order& o = book->pool()[slot];
    const std::uint32_t d = better(*book, o.locate, o.side, o.price);
    ++removes;
    far_removes += d;
    return d;
  };
  const auto level_added = [&](std::uint32_t slot) {
    const Order& o = book->pool()[slot];
    const std::uint32_t d = better(*book, o.locate, o.side, o.price);
    ++adds;
    far_adds += d;
    return d;
  };
  while (frames.next_block([&](std::uint64_t offset, Payload p) {
    copy.resize(2 + p.size());
    store_be(copy.data(), p.size(), 2);
    if (!p.empty()) {
      ++messages;
      std::memcpy(copy.data() + 2, p.data(), p.size());
      dispatch(p, offset, [&]<class M>(const M& m) {
        if constexpr (is_book_message(M::kType)) {
          std::uint32_t slot[2] = {kNil, kNil}, hint = 0;
          std::size_t n = 1;
          if constexpr (std::is_same_v<M, AddOrder> || std::is_same_v<M, AddOrderMpid>) {
            book->apply(offset, m);
            slot[0] = book->slot_of(m.ref);
            hint = level_added(slot[0]);
          } else if constexpr (std::is_same_v<M, OrderReplace>) {
            slot[0] = book->slot_of(m.old_ref);
            hint = level_of(slot[0]) << 8;
            book->apply(offset, m);
            slot[1] = book->slot_of(m.new_ref);
            hint |= level_added(slot[1]);
            n = 2;
          } else {
            slot[0] = book->slot_of(m.ref);
            hint = level_of(slot[0]);
            book->apply(offset, m);
          }
          store_be(copy.data() + 2 + 3, hint, 2);
          std::fwrite(slot, 4, n, slots);
        } else {
          book->apply(offset, m);
        }
      });
    }
    std::fwrite(copy.data(), 1, copy.size(), plain);
  })) {
  }
  if (std::fclose(plain) != 0 || std::fclose(slots) != 0) throw std::runtime_error("write failed");
  for (const std::uint64_t n : book->listener().counts) {
    if (n != 0) throw std::runtime_error("the book refused messages, which have no slot");
  }
  std::printf(
      "{\"messages\": %llu, \"peak_orders\": %u, \"index_slots\": %u, \"adds\": %llu, "
      "\"better_levels_at_adds\": %llu, \"removes\": %llu, \"better_levels_at_removes\": %llu}\n",
      static_cast<unsigned long long>(messages), book->pool().peak(),
      static_cast<unsigned>(book->index().bytes() / 16), static_cast<unsigned long long>(adds),
      static_cast<unsigned long long>(far_adds), static_cast<unsigned long long>(removes),
      static_cast<unsigned long long>(far_removes));
  return 0;
}

// The rows of a table as the package keeps them until a block is full (D067), 256 of them.
template <class Row>
struct Block {
  std::array<Row, 256> rows{};
  std::uint64_t n = 0;
  Row& next() { return rows[n++ & 255]; }
};

struct TradeValues {
  std::uint64_t index, timestamp, match;
  std::int64_t price, shares, bid_price, bid_shares, ask_price, ask_shares;
  std::uint16_t locate;
  char type, side, cross_type;
};
struct TopValues {
  std::uint64_t index, timestamp, ref;
  std::int64_t level[4];
  std::uint16_t locate;
  char type;
  bool a2_crossed;
  std::uint8_t a1, bids, asks;
};

std::int64_t price_of(const Level* l) { return l != nullptr ? l->price : 0; }
std::int64_t shares_of(const Level* l) {
  return l != nullptr ? static_cast<std::int64_t>(l->total) : 0;
}

template <class B>
std::uint64_t digest_of(const B& book) {
  std::uint64_t h = 0;
  const auto mix = [&h](std::uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15u, h ^= h >> 32; };
  for (std::uint32_t locate = 0; locate < kLocates; ++locate) {
    const auto side = [&](const auto& levels, std::uint64_t which) {
      levels.for_each([&](const Level& level) {
        mix(std::uint64_t{locate} << 1 | which);
        mix(level.price);
        mix(level.total);
        mix(level.count);
        for (std::uint32_t s = level.head; s != kNil; s = book.pool()[s].next) {
          mix(book.pool()[s].shares);
        }
        return true;
      });
    };
    side(book.sides(static_cast<std::uint16_t>(locate)).bids, 0);
    side(book.sides(static_cast<std::uint16_t>(locate)).asks, 1);
  }
  return h;
}

struct Decode {
  template <class M>
  void take(std::uint64_t, std::uint64_t, const M& m) {
    asm volatile("" : : "r"(&m) : "memory");
  }
  std::uint64_t books() const { return 0; }
  std::uint64_t rows() const { return 0; }
};

struct Bare {
  std::unique_ptr<PlainBook> book;
  Bare() {
    BookConfig config;
    config.prefault = false;
    book = std::make_unique<PlainBook>(config);
  }
  template <class M>
  void take(std::uint64_t offset, std::uint64_t, const M& m) {
    book->apply(offset, m);
  }
  const PlainBook& book_of() const { return *book; }
  std::uint64_t books() const { return digest_of(*book); }
  std::uint64_t rows() const { return 0; }
};

int pages(const std::string& path) {
  Source source(path, false);
  FrameReader<Source> frames(source);
  Bare bare;
  constexpr unsigned kFirst = 3, kLast = 13;
  struct Of {
    std::vector<std::uint16_t> live;
    std::uint64_t now = 0, peak = 0, taken = 0;
  };
  std::array<Of, kLast - kFirst + 1> of;
  std::uint64_t highest = 0;
  const auto change = [&](std::uint64_t ref, bool add) {
    highest = std::max(highest, ref);
    for (unsigned k = 0; k < of.size(); ++k) {
      Of& o = of[k];
      const std::uint64_t page = ref >> (k + kFirst);
      if (page >= o.live.size()) o.live.resize(page + page / 2 + 1);
      if (add && o.live[page]++ == 0) o.peak = std::max(o.peak, ++o.now), ++o.taken;
      if (!add && --o.live[page] == 0) --o.now;
    }
  };
  while (frames.next_block([&](std::uint64_t offset, Payload p) {
    if (p.empty()) return;
    dispatch(p, offset, [&]<class M>(const M& m) {
      bare.book->apply(offset, m);
      if constexpr (std::is_same_v<M, AddOrder> || std::is_same_v<M, AddOrderMpid>) {
        change(m.ref, true);
      } else if constexpr (std::is_same_v<M, OrderReplace>) {
        change(m.old_ref, false);
        change(m.new_ref, true);
      } else if constexpr (is_book_message(M::kType)) {
        if (bare.book->slot_of(m.ref) == kNil) change(m.ref, false);
      }
    });
  })) {
  }
  std::printf("{\"highest_reference\": %llu, \"peak_orders\": %u, \"pages\": {",
              static_cast<unsigned long long>(highest), bare.book->pool().peak());
  for (unsigned k = 0; k < of.size(); ++k) {
    std::printf("%s\"%u\": {\"peak\": %llu, \"taken\": %llu}", k == 0 ? "" : ", ",
                1u << (k + kFirst), static_cast<unsigned long long>(of[k].peak),
                static_cast<unsigned long long>(of[k].taken));
  }
  std::printf("}}\n");
  return 0;
}

template <class B, class M>
void take_trade(TradeRows& trades, Block<TradeValues>& out, const B& book, std::uint64_t index,
                const M& m) {
  trades(book, m, [&](const TradeRow& r) {
    out.next() = {index,
                  r.timestamp,
                  r.match,
                  r.price,
                  static_cast<std::int64_t>(r.shares),
                  price_of(r.bid),
                  shares_of(r.bid),
                  price_of(r.ask),
                  shares_of(r.ask),
                  m.h.locate,
                  r.type,
                  r.side,
                  r.cross_type};
  });
}

struct TradesJob : Bare {
  TradeRows trades;
  Block<TradeValues> out;
  template <class M>
  void take(std::uint64_t offset, std::uint64_t index, const M& m) {
    take_trade(trades, out, *book, index, m);
    book->apply(offset, m);
  }
  std::uint64_t rows() const { return out.n; }
};

struct BestTrades {
  std::unique_ptr<TopStudy> study;
  TopRows tops{1};
  TradeRows trades;
  Block<TradeValues> trades_out;
  Block<TopValues> tops_out;
  BestTrades() {
    StudyConfig config;
    config.prefault = false;
    study = std::make_unique<TopStudy>(config);
  }
  template <class M>
  void take(std::uint64_t offset, std::uint64_t index, const M& m) {
    take_trade(trades, trades_out, study->book(), index, m);
    study->apply(offset, m);
    tops(*study, m, [&](std::size_t, const TopRow& r) {
      tops_out.next() = {
          index,
          r.timestamp,
          r.ref,
          {price_of(r.bid[0]), shares_of(r.bid[0]), price_of(r.ask[0]), shares_of(r.ask[0])},
          m.h.locate,
          r.type,
          r.a2_crossed,
          r.a1,
          static_cast<std::uint8_t>(r.bids),
          static_cast<std::uint8_t>(r.asks)};
    });
  }
  const auto& book_of() const { return study->book(); }
  std::uint64_t books() const { return digest_of(study->book()); }
  std::uint64_t rows() const { return trades_out.n + tops_out.n; }
};

// With X_AHEAD, AHEAD=24-16-8-4 says how many messages ahead each stage of Book::look runs.
template <class Job>
int run(const char* name, const std::string& path, std::uint64_t limit) {
#ifdef X_SLOTS
  Source source(path, true);
#else
  Source source(path, false);
#endif
  FrameReader<Source> frames(source);
  auto job = std::make_unique<Job>();
#ifdef X_AHEAD
  std::array<unsigned, 4> ahead{};
  if (const char* value = std::getenv("AHEAD")) {
    std::sscanf(value, "%u-%u-%u-%u", &ahead[0], &ahead[1], &ahead[2], &ahead[3]);
  }
#endif
  std::uint64_t messages = 0, digest_at_close = 0;
  Clock::duration timed{};
  rusage before{};
  getrusage(RUSAGE_SELF, &before);
  while (messages < limit && frames.fill() > 0) {
    bool closed = false;
    const auto start = Clock::now();
    const auto on_frame = [&](std::uint64_t offset, Payload p) {
      if (p.empty()) return;
      dispatch(p, offset, [&]<class M>(const M& m) {
        job->take(offset, messages, m);
        ++messages;
        if constexpr (std::is_same_v<M, SystemEvent>) closed = closed || m.event_code == 'M';
      });
    };
#ifdef X_AHEAD
    if constexpr (requires { job->book_of(); }) {
      frames.parse(on_frame, ahead,
                   [&](auto stage, const std::uint8_t* q) { job->book_of().look(stage, q); });
    } else {
      frames.parse(on_frame);
    }
#else
    frames.parse(on_frame);
#endif
    timed += Clock::now() - start;
    if (closed) digest_at_close = job->books();
  }
  rusage after{};
  getrusage(RUSAGE_SELF, &after);
  std::printf(
      "{\"job\": \"%s\", \"seconds\": %.3f, \"ns_per_message\": %.1f, \"messages\": %llu, "
      "\"rows\": %llu, \"digest\": \"%016llx\", \"minor_faults\": %ld, \"peak_rss_kib\": %ld}\n",
      name, std::chrono::duration<double>(timed).count(),
      std::chrono::duration<double, std::nano>(timed).count() / static_cast<double>(messages),
      static_cast<unsigned long long>(messages), static_cast<unsigned long long>(job->rows()),
      static_cast<unsigned long long>(digest_at_close), after.ru_minflt - before.ru_minflt,
      after.ru_maxrss);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string what = argc > 1 ? argv[1] : "";
  if (what == "prepare" && argc == 4) return prepare(argv[2], argv[3]);
  if (argc < 3) return 2;
  if (what == "pages") return pages(argv[2]);
  const std::uint64_t limit = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : UINT64_MAX;
  if (what == "decode") return run<Decode>("decode", argv[2], limit);
  if (what == "book") return run<Bare>("book", argv[2], limit);
  if (what == "trades") return run<TradesJob>("trades", argv[2], limit);
  if (what == "best_trades") return run<BestTrades>("best_trades", argv[2], limit);
  return 2;
}
