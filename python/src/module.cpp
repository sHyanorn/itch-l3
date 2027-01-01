// The module itchl3._core: Reader, TopLevels, Trades, Orders, check and the six exceptions. It adds
// no decoding or book logic: decoding is dispatch, the book of the Reader, Trades and Orders is
// Book<SortedLevels> with BookConfig{}, TopLevels is the TopRows of `itchl3 dump` over
// Study<SortedLevels>, both with a GrowingPagedOrderIndex (D074), Trades is TradeRows, Orders is
// OrderRows, and check is read_file followed by check_report, each with prefault off, as
// `itchl3 check` (D047). The glue copies decoded fields and rows into numpy columns, stops a read
// exactly after n messages, counts the messages the book refuses, has the package warn at the end
// of a file that lacks messages, releases the GIL and checks for Ctrl-C.
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/tuple.h>
#include <nanobind/stl/vector.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <exception>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "itchl3/arena.hpp"
#include "itchl3/book.hpp"
#include "itchl3/check.hpp"
#include "itchl3/dump.hpp"
#include "itchl3/endian.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/messages.hpp"

namespace nb = nanobind;
using namespace nb::literals;

namespace itchl3 {
namespace {

// The element of a field's column: an integer as it is, a character as one byte, and a symbol,
// an MPID or another fixed text as an unsigned integer of its width holding its bytes in order,
// which Python views as S1, S2, S4 or S8.
template <class T>
struct CellOf {
  using type = T;
};
template <>
struct CellOf<char> {
  using type = std::uint8_t;
};
template <>
struct CellOf<std::array<char, 2>> {
  using type = std::uint16_t;
};
template <>
struct CellOf<std::array<char, 4>> {
  using type = std::uint32_t;
};
template <>
struct CellOf<std::array<char, 8>> {
  using type = std::uint64_t;
};
template <class T>
using Cell = typename CellOf<T>::type;

// A column: its name, the member of the message it holds and its element, C.
template <class M, class T, class C>
struct Field {
  const char* name;
  T M::* member;
};

template <class M, class T>
constexpr Field<M, T, Cell<T>> field(const char* name, T M::* member) {
  return {name, member};
}

// A price or a number of shares, as int64, so that differences and products do not wrap (D056).
template <class M, class T>
constexpr Field<M, T, std::int64_t> amount(const char* name, T M::* member) {
  return {name, member};
}

#define ITCHL3_COLUMN(member) field(#member, &M::member)
#define ITCHL3_AMOUNT(member) amount(#member, &M::member)

// The columns of each type after index, locate, tracking and timestamp: the struct's fields.
template <class M>
constexpr auto fields() {
  if constexpr (std::is_same_v<M, SystemEvent>) {
    return std::tuple{ITCHL3_COLUMN(event_code)};
  } else if constexpr (std::is_same_v<M, StockDirectory>) {
    return std::tuple{ITCHL3_COLUMN(stock),
                      ITCHL3_COLUMN(market_category),
                      ITCHL3_COLUMN(financial_status),
                      ITCHL3_AMOUNT(round_lot_size),
                      ITCHL3_COLUMN(round_lots_only),
                      ITCHL3_COLUMN(issue_classification),
                      ITCHL3_COLUMN(issue_subtype),
                      ITCHL3_COLUMN(authenticity),
                      ITCHL3_COLUMN(short_sale_threshold),
                      ITCHL3_COLUMN(ipo_flag),
                      ITCHL3_COLUMN(luld_reference_price_tier),
                      ITCHL3_COLUMN(etp_flag),
                      ITCHL3_COLUMN(etp_leverage_factor),
                      ITCHL3_COLUMN(inverse_indicator)};
  } else if constexpr (std::is_same_v<M, StockTradingAction>) {
    return std::tuple{ITCHL3_COLUMN(stock), ITCHL3_COLUMN(trading_state), ITCHL3_COLUMN(reserved),
                      ITCHL3_COLUMN(reason)};
  } else if constexpr (std::is_same_v<M, RegShoRestriction>) {
    return std::tuple{ITCHL3_COLUMN(stock), ITCHL3_COLUMN(reg_sho_action)};
  } else if constexpr (std::is_same_v<M, MarketParticipantPosition>) {
    return std::tuple{ITCHL3_COLUMN(mpid), ITCHL3_COLUMN(stock),
                      ITCHL3_COLUMN(primary_market_maker), ITCHL3_COLUMN(market_maker_mode),
                      ITCHL3_COLUMN(market_participant_state)};
  } else if constexpr (std::is_same_v<M, MwcbDeclineLevel>) {
    return std::tuple{ITCHL3_AMOUNT(level1), ITCHL3_AMOUNT(level2), ITCHL3_AMOUNT(level3)};
  } else if constexpr (std::is_same_v<M, MwcbStatus>) {
    return std::tuple{ITCHL3_COLUMN(breached_level)};
  } else if constexpr (std::is_same_v<M, IpoQuotingPeriodUpdate>) {
    return std::tuple{ITCHL3_COLUMN(stock), ITCHL3_COLUMN(release_time),
                      ITCHL3_COLUMN(release_qualifier), ITCHL3_AMOUNT(ipo_price)};
  } else if constexpr (std::is_same_v<M, LuldAuctionCollar>) {
    return std::tuple{ITCHL3_COLUMN(stock), ITCHL3_AMOUNT(reference_price),
                      ITCHL3_AMOUNT(upper_price), ITCHL3_AMOUNT(lower_price),
                      ITCHL3_COLUMN(extension)};
  } else if constexpr (std::is_same_v<M, OperationalHalt>) {
    return std::tuple{ITCHL3_COLUMN(stock), ITCHL3_COLUMN(market_code), ITCHL3_COLUMN(action)};
  } else if constexpr (std::is_same_v<M, AddOrder>) {
    return std::tuple{ITCHL3_COLUMN(ref), ITCHL3_COLUMN(side), ITCHL3_AMOUNT(shares),
                      ITCHL3_COLUMN(stock), ITCHL3_AMOUNT(price)};
  } else if constexpr (std::is_same_v<M, AddOrderMpid>) {
    return std::tuple{ITCHL3_COLUMN(ref),   ITCHL3_COLUMN(side),  ITCHL3_AMOUNT(shares),
                      ITCHL3_COLUMN(stock), ITCHL3_AMOUNT(price), ITCHL3_COLUMN(attribution)};
  } else if constexpr (std::is_same_v<M, OrderExecuted>) {
    return std::tuple{ITCHL3_COLUMN(ref), ITCHL3_AMOUNT(shares), ITCHL3_COLUMN(match)};
  } else if constexpr (std::is_same_v<M, OrderExecutedWithPrice>) {
    return std::tuple{ITCHL3_COLUMN(ref), ITCHL3_AMOUNT(shares), ITCHL3_COLUMN(match),
                      ITCHL3_COLUMN(printable), ITCHL3_AMOUNT(price)};
  } else if constexpr (std::is_same_v<M, OrderCancel>) {
    return std::tuple{ITCHL3_COLUMN(ref), ITCHL3_AMOUNT(shares)};
  } else if constexpr (std::is_same_v<M, OrderDelete>) {
    return std::tuple{ITCHL3_COLUMN(ref)};
  } else if constexpr (std::is_same_v<M, OrderReplace>) {
    return std::tuple{ITCHL3_COLUMN(old_ref), ITCHL3_COLUMN(new_ref), ITCHL3_AMOUNT(shares),
                      ITCHL3_AMOUNT(price)};
  } else if constexpr (std::is_same_v<M, Trade>) {
    return std::tuple{ITCHL3_COLUMN(ref),   ITCHL3_COLUMN(side),  ITCHL3_AMOUNT(shares),
                      ITCHL3_COLUMN(stock), ITCHL3_AMOUNT(price), ITCHL3_COLUMN(match)};
  } else if constexpr (std::is_same_v<M, CrossTrade>) {
    return std::tuple{ITCHL3_AMOUNT(shares), ITCHL3_COLUMN(stock), ITCHL3_AMOUNT(price),
                      ITCHL3_COLUMN(match), ITCHL3_COLUMN(cross_type)};
  } else if constexpr (std::is_same_v<M, BrokenTrade>) {
    return std::tuple{ITCHL3_COLUMN(match)};
  } else if constexpr (std::is_same_v<M, Noii>) {
    return std::tuple{ITCHL3_AMOUNT(paired_shares),
                      ITCHL3_AMOUNT(imbalance_shares),
                      ITCHL3_COLUMN(imbalance_direction),
                      ITCHL3_COLUMN(stock),
                      ITCHL3_AMOUNT(far_price),
                      ITCHL3_AMOUNT(near_price),
                      ITCHL3_AMOUNT(current_reference_price),
                      ITCHL3_COLUMN(cross_type),
                      ITCHL3_COLUMN(price_variation_indicator)};
  } else if constexpr (std::is_same_v<M, RetailInterest>) {
    return std::tuple{ITCHL3_COLUMN(stock), ITCHL3_COLUMN(interest_flag)};
  } else {
    static_assert(std::is_same_v<M, DirectListingCapitalRaise>);
    return std::tuple{ITCHL3_COLUMN(stock),
                      ITCHL3_COLUMN(open_eligibility_status),
                      ITCHL3_AMOUNT(minimum_allowable_price),
                      ITCHL3_AMOUNT(maximum_allowable_price),
                      ITCHL3_AMOUNT(near_execution_price),
                      ITCHL3_COLUMN(near_execution_time),
                      ITCHL3_AMOUNT(lower_price_range_collar),
                      ITCHL3_AMOUNT(upper_price_range_collar)};
  }
}

#undef ITCHL3_COLUMN
#undef ITCHL3_AMOUNT

template <class T>
constexpr std::size_t kTextWidth = 0;
template <>
constexpr std::size_t kTextWidth<char> = 1;
template <std::size_t N>
constexpr std::size_t kTextWidth<std::array<char, N>> = N;

template <class C, class T>
C cell(const T& value) {
  if constexpr (kTextWidth<T> == 0) {
    return static_cast<C>(value);
  } else if constexpr (std::is_same_v<T, char>) {
    return static_cast<std::uint8_t>(value);
  } else {
    static_assert(sizeof(C) == kTextWidth<T>);
    C c;
    std::memcpy(&c, value.data(), sizeof c);
    return c;
  }
}

// A numpy array that owns the vector's memory, without a copy.
template <class T>
nb::object array(std::vector<T>& column) {
  auto owned = std::make_unique<std::vector<T>>(std::move(column));
  const nb::capsule owner(owned.get(),
                          [](void* p) noexcept { delete static_cast<std::vector<T>*>(p); });
  std::vector<T>& v = *owned.release();
  return nb::ndarray<nb::numpy, T, nb::ndim<1>>(v.data(), {v.size()}, owner).cast();
}

// The rows of a table as columns, a vector for each. A row waits in a block, and a full block is
// spread over the columns, one column after the other, which takes a day about a third less time
// than a write to each of 10 to 29 columns for every row (D067). After the columns C come `more`
// columns of int64, for the levels of a row.
template <class... C>
class Rows {
  static constexpr std::size_t kBlock = 256;

 public:
  Rows() = default;
  explicit Rows(std::size_t more) : more_(more) {}

  std::size_t size() const { return std::get<0>(columns_).size() + waiting_; }

  // Makes room at the first full block for the rows of the batch before and an eighth more.
  void expect(std::size_t last) { expected_ = last + last / 8; }

  // Adds a row and returns the place of its values for the columns after C.
  template <class... V>
  std::int64_t* push(const V&... v) {
    if (waiting_ ==
        block_.size()) {  // full, or not made yet; it grows, so that few rows cost little
      spread();
      block_.resize((std::min)(kBlock, 4 * block_.size() + 1));
      more_block_.resize(block_.size() * more_.size());
    }
    block_[waiting_] = {static_cast<C>(v)...};
    return more_block_.data() + waiting_++ * more_.size();
  }

  // Empties the block into the columns.
  void spread() {
    if (waiting_ == 0) return;
    const std::size_t n = std::get<0>(columns_).size();
    if (waiting_ == kBlock) {  // a small table takes no more than it needs
      std::apply([&](auto&... column) { (column.reserve(expected_), ...); }, columns_);
      for (auto& column : more_) column.reserve(expected_);
    }
    [&]<std::size_t... k>(std::index_sequence<k...>) {
      (append(std::get<k>(columns_), n, [&](std::size_t i) { return std::get<k>(block_[i]); }),
       ...);
    }(std::index_sequence_for<C...>{});
    for (std::size_t k = 0; k < more_.size(); ++k) {
      append(more_[k], n, [&](std::size_t i) { return more_block_[i * more_.size() + k]; });
    }
    waiting_ = 0;
  }

  // {name: array} for the columns C, which are gone afterwards.
  nb::dict to_python(std::initializer_list<const char*> names) {
    spread();
    nb::dict d;
    auto name = names.begin();
    std::apply([&](auto&... column) { ((d[*name++] = array(column)), ...); }, columns_);
    return d;
  }
  // After to_python: the k-th column after C.
  nb::object more(std::size_t k) { return array(more_[k]); }

 private:
  template <class T, class Value>
  void append(std::vector<T>& column, std::size_t n, Value&& value) {
    column.resize(n + waiting_);
    for (std::size_t i = 0; i < waiting_; ++i) column[n + i] = value(i);
  }

  std::tuple<std::vector<C>...> columns_;
  std::vector<std::vector<std::int64_t>> more_;
  std::vector<std::tuple<C...>> block_;
  std::vector<std::int64_t> more_block_;  // row by row
  std::size_t waiting_ = 0;               // rows in the block
  std::size_t expected_ = 0;
};

template <class Fields>
struct RowsOf;
template <class... M, class... T, class... C>
struct RowsOf<std::tuple<Field<M, T, C>...>> {
  // index, locate, tracking and timestamp, then the fields.
  using type = Rows<std::uint64_t, std::uint16_t, std::uint16_t, std::uint64_t, C...>;
};

// One type's messages of a batch.
template <class M>
struct Columns {
  static constexpr auto kFields = fields<M>();

  typename RowsOf<std::remove_const_t<decltype(kFields)>>::type rows;

  void push(std::uint64_t i, const M& m) {
    std::apply(
        [&]<class... T, class... C>(const Field<M, T, C>&... f) {
          rows.push(i, m.h.locate, m.h.tracking, m.h.timestamp, cell<C>(m.*f.member)...);
        },
        kFields);
  }

  nb::dict to_python() {
    return std::apply(
        [&](const auto&... f) {
          return rows.to_python({"index", "locate", "tracking", "timestamp", f.name...});
        },
        kFields);
  }
};

template <class... M>
struct Types {};
using MessageTypes =
    Types<SystemEvent, StockDirectory, StockTradingAction, RegShoRestriction,
          MarketParticipantPosition, MwcbDeclineLevel, MwcbStatus, IpoQuotingPeriodUpdate,
          LuldAuctionCollar, OperationalHalt, AddOrder, AddOrderMpid, OrderExecuted,
          OrderExecutedWithPrice, OrderCancel, OrderDelete, OrderReplace, Trade, CrossTrade,
          BrokenTrade, Noii, RetailInterest, DirectListingCapitalRaise>;

template <class>
struct BatchOf;
template <class... M>
struct BatchOf<Types<M...>> {
  using type = std::tuple<Columns<M>...>;
};
using Batch = BatchOf<MessageTypes>::type;

std::string type_key(char type) { return {type}; }

// A code of the feed as Python text, in Latin-1, so that a damaged byte is a character too.
nb::str text_of(char code) { return nb::steal<nb::str>(PyUnicode_DecodeLatin1(&code, 1, nullptr)); }

// {type: {column: array}} for the types present in the batch, the columns in struct order.
nb::dict to_python(Batch& batch) {
  nb::dict out;
  const auto add = [&out]<class M>(Columns<M>& c) {
    if (c.rows.size() > 0) out[type_key(M::kType).c_str()] = c.to_python();
  };
  std::apply([&](auto&... columns) { (add(columns), ...); }, batch);
  return out;
}

// {type: {column: dtype}} for the text columns, which Python views as bytes of their width.
nb::dict text_columns() {
  nb::dict out;
  const auto add = [&out]<class M>(Types<M>) {
    nb::dict d;
    std::apply(
        [&d]<class... T, class... C>(const Field<M, T, C>&... f) {
          const auto put = [&d](const char* name, std::size_t width) {
            if (width > 0) d[name] = "S" + std::to_string(width);
          };
          (put(f.name, kTextWidth<T>), ...);
        },
        Columns<M>::kFields);
    out[type_key(M::kType).c_str()] = d;
  };
  [&add]<class... M>(Types<M...>) { (add(Types<M>{}), ...); }(MessageTypes{});
  return out;
}

// Raises KeyboardInterrupt, or whatever a signal handler raised, in a thread without the GIL.
void check_signals() {
  const nb::gil_scoped_acquire gil;
  if (PyErr_CheckSignals() != 0) throw nb::python_error();
}

using LevelTuple = std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>;

using ReaderBook = Book<SortedLevels, RefusalCounts, GrowingPagedOrderIndex>;

char side_of(const std::string& side) {
  if (side != "B" && side != "S") {
    throw std::invalid_argument("side must be 'B' or 'S', not '" + side + "'");
  }
  return side[0];
}

// The messages a book refused by reason, under the names of `a1_failures` in check's report.
nb::dict refusals(const std::array<std::uint64_t, 4>& counts) {
  nb::dict out;
  for (std::size_t k = 0; k < counts.size(); ++k) out[RefusalCounts::kNames[k]] = counts[k];
  return out;
}

// The path as the library takes it, in UTF-8 (D046). On Windows path.string() would give the ANSI
// code page, which cannot hold every name.
std::string utf8(const std::filesystem::path& path) {
  const std::u8string s = path.u8string();
  return {s.begin(), s.end()};
}

// A file's messages in steps of n, for Reader and Table; one thread at a time, and an error
// that stopped a step is kept and raised again by every later step.
class Stream {
 protected:
  explicit Stream(const std::filesystem::path& path) : path_(path), gz_(utf8(path)), frames_(gz_) {}

  std::uint64_t messages() const {
    idle();
    return messages_;
  }

  // The frames of an unknown type skipped so far, by type byte as in the report of check (D048).
  // The frame reader counts a block at a time, so a frame after the last message read and in its
  // block is counted already.
  nb::dict unknown_types() const {
    idle();
    nb::dict out;
    const UnknownTypes& u = frames_.unknown_types();
    for (std::size_t t = 0; t < u.counts.size(); ++t) {
      if (u.counts[t] > 0)
        out[unknown_type_name(static_cast<unsigned char>(t)).c_str()] = u.counts[t];
    }
    return out;
  }

  void idle() const {
    if (busy_) throw std::runtime_error("this Reader is in use by another thread");
  }

  // step, then after(whether the file is at its end), without the GIL; returns how many messages
  // step took. An error is kept and raised by the next call if defer(messages taken) says that this
  // call has something to return.
  template <class Defer, class Ready, class Take, class After>
  std::size_t run(std::size_t n, Defer&& defer, Ready&& ready, Take&& take, After&& after) {
    enter();
    const std::uint64_t start = messages_;
    try {
      {
        const nb::gil_scoped_release release;
        step(n, ready, take);
        after(at_end_);
      }
      // For a signal since step last checked. Python would raise it once the call has returned, the
      // batch would be lost, and the next call would go on behind it without an error (D072).
      check_signals();
    } catch (...) {
      fail(defer(messages_ - start));
    }
    busy_ = false;
    return messages_ - start;
  }

  // After a run, with the GIL: once the end of the file is reached, has the package warn, once, if
  // the book, where there is one, refused messages, the last message does not end the day (D054) or
  // a System Event came twice (D073).
  void warn_at_end(const std::array<std::uint64_t, 4>* refused) {
    if (!at_end_ || warned_) return;
    warned_ = true;
    nb::module_::import_("itchl3").attr("_warn_if_missing")(
        path_, messages_, refused != nullptr ? refusals(*refused) : nb::dict(), day_ended_,
        repeated_ ? nb::object(text_of(*repeated_)) : nb::none());
  }

  // Under the GIL: refuses a second thread, and raises again the error that stopped a read, which
  // may have left the book halfway through a message.
  void stopped() const {
    idle();
    if (error_) std::rethrow_exception(error_);
    if (python_error_.is_valid()) {
      PyErr_SetString(python_error_.ptr(), python_error_text_.c_str());
      throw nb::python_error();
    }
  }

 private:
  // Decodes up to n messages and passes each to take(offset, index, message); fewer than n only
  // at the end of the input, before an error, or before the first message for whose timestamp ready
  // returns false. Frames of the last block after the last message taken are kept for the next
  // call, since the frame reader moves its buffer once its callback returns.
  template <class Ready, class Take>
  void step(std::size_t n, Ready& ready, Take& take) {
    std::size_t done = 0;
    bool full = false;  // ready left the last message for the next call
    const auto one = [&](std::uint64_t offset, Payload p) {
      if (p.empty()) return;  // the end frame carries no message
      dispatch(p, offset, [&]<class M>(const M& m) {
        full = !ready(m.h.timestamp);
        if (full) return;
        take(offset, messages_, m);
        if constexpr (std::is_same_v<M, SystemEvent>) {
          day_ended_ = m.event_code == 'C';
          if (!events_.insert(m.event_code).second) repeated_ = m.event_code;
        } else {
          day_ended_ = false;
        }
        ++messages_;
        ++done;
      });
    };
    const auto on_frame = [&](std::uint64_t offset, Payload p) {
      if (done < n && !full) {
        one(offset, p);
        if (!full) return;
      }
      keep(offset, p);
    };
    while (done < n && kept_pos_ < kept_.size()) {
      const std::uint8_t* const frame = kept_.data() + kept_pos_;
      const std::size_t len = load_be<std::uint16_t>(frame + 8);
      one(load_be<std::uint64_t>(frame), Payload(frame + 10, len));
      if (full) return;
      kept_pos_ += 10 + len;
    }
    if (kept_pos_ == kept_.size()) {
      kept_.clear();
      kept_pos_ = 0;
    }
    while (done < n && !full) {
      check_signals();  // once a block
      if (!frames_.next_block(on_frame)) {
        at_end_ = true;
        break;
      }
    }
  }

  // Appends a frame, its offset in the stream, its length field and its payload, to the frames kept
  // for the next call. Frames of an unknown type are not among them, so the offsets have gaps.
  void keep(std::uint64_t offset, Payload p) {
    for (int shift = 56; shift >= 0; shift -= 8) {
      kept_.push_back(static_cast<std::uint8_t>(offset >> shift));
    }
    kept_.push_back(static_cast<std::uint8_t>(p.size() >> 8));
    kept_.push_back(static_cast<std::uint8_t>(p.size() & 0xFF));
    kept_.insert(kept_.end(), p.begin(), p.end());
  }

  void enter() {
    stopped();
    busy_ = true;
  }

  // In a catch handler, with the GIL: keeps the error for every later call, and rethrows it unless
  // the call returns the messages it took before it. An interrupt, and memory that ran out while a
  // message was copied into the columns, are rethrown at once.
  void fail(bool keep) {
    busy_ = false;
    try {
      throw;
    } catch (const nb::python_error& e) {
      // Its type and text only: its traceback refers to frames that hold this Reader.
      python_error_ = nb::borrow(e.type());
      python_error_text_ = nb::str(e.value()).c_str();
      throw;
    } catch (const std::bad_alloc&) {
      error_ = std::current_exception();
      throw;
    } catch (...) {
      error_ = std::current_exception();
      if (!keep) throw;
    }
  }

  std::filesystem::path path_;
  ThreadedGzipReader gz_;
  FrameReader<ThreadedGzipReader> frames_;
  std::uint64_t messages_ = 0;
  std::vector<std::uint8_t> kept_;
  std::size_t kept_pos_ = 0;
  bool busy_ = false;
  bool at_end_ = false;           // the end of the file was reached
  bool day_ended_ = false;        // the last message read is System Event C
  std::set<char> events_;         // the codes of the System Event messages read
  std::optional<char> repeated_;  // one that came again (D073)
  bool warned_ = false;           // warn_at_end has run
  std::exception_ptr error_;
  nb::object python_error_;  // the type of what a signal handler raised
  std::string python_error_text_;
};

class Reader : public Stream {
  static constexpr auto kAlwaysReady = [](std::uint64_t) { return true; };

 public:
  Reader(const std::filesystem::path& path, bool book)
      : Stream(path),
        book_(book ? std::make_unique<ReaderBook>(BookConfig{.prefault = false}) : nullptr) {}

  nb::dict read(std::size_t n) {
    Batch batch;
    std::size_t t = 0;
    std::apply([&](auto&... c) { (c.rows.expect((std::min)(last_[t++], n)), ...); }, batch);
    run(
        n, [](std::size_t taken) { return taken > 0; }, kAlwaysReady,
        [&]<class M>(std::uint64_t offset, std::uint64_t index, const M& m) {
          if (book_) book_->apply(offset, m);
          std::get<Columns<M>>(batch).push(index, m);
        },
        [&](bool) { std::apply([](auto&... c) { (c.rows.spread(), ...); }, batch); });
    warn();
    t = 0;
    std::apply([&](auto&... c) { ((last_[t++] = c.rows.size()), ...); }, batch);
    return to_python(batch);
  }

  std::size_t advance(std::size_t n) {
    const std::size_t taken = run(
        n, [](std::size_t) { return false; }, kAlwaysReady,
        [&](std::uint64_t offset, std::uint64_t, const auto& m) {
          if (book_) book_->apply(offset, m);
        },
        [](bool) {});
    warn();
    return taken;
  }

  std::uint64_t messages() const { return Stream::messages(); }
  nb::dict unknown_types() const { return Stream::unknown_types(); }

  std::optional<LevelTuple> best(std::uint16_t locate, const std::string& side) const {
    const std::optional<LevelView> l = book().best(locate, side_of(side));
    if (!l) return std::nullopt;
    return LevelTuple{l->price, l->shares, l->orders};
  }

  std::vector<LevelTuple> depth(std::uint16_t locate, const std::string& side,
                                std::size_t n) const {
    const char s = side_of(side);
    std::vector<LevelView> levels(n);
    levels.resize(book().depth(locate, s, levels));
    std::vector<LevelTuple> out;
    out.reserve(levels.size());
    for (const LevelView& l : levels) out.emplace_back(l.price, l.shares, l.orders);
    return out;
  }

  std::optional<std::uint16_t> locate(const std::string& symbol) const {
    Symbol s;
    if (symbol.empty() || symbol.size() > s.size()) {
      throw std::invalid_argument("a symbol has 1 to 8 characters, not '" + symbol + "'");
    }
    s.fill(' ');
    std::memcpy(s.data(), symbol.data(), symbol.size());
    return book().locate_of(s);
  }

  std::optional<std::string> symbol(std::uint16_t locate) const {
    const std::optional<Symbol> s = book().symbol(locate);
    if (!s) return std::nullopt;
    return trimmed(*s);
  }

  nb::dict refused() const { return refusals(book().listener().counts); }

 private:
  void warn() { warn_at_end(book_ ? &book_->listener().counts : nullptr); }

  const ReaderBook& book() const {
    stopped();
    if (!book_) throw std::runtime_error("this Reader has no book; open it with book=True");
    return *book_;
  }

  std::unique_ptr<ReaderBook> book_;
  std::array<std::size_t, std::tuple_size_v<Batch>> last_{};  // the rows of each type in a batch
};

char market_of(const std::string& market) {
  if (market != "Q" && market != "B") {
    throw std::invalid_argument("market must be 'Q' or 'B', not '" + market + "'");
  }
  return market[0];
}

// A level's price and shares as columns hold them, both 0 where there is no level.
std::int64_t price_of(const Level* l) { return l != nullptr ? l->price : 0; }
std::int64_t shares_of(const Level* l) {
  return l != nullptr ? static_cast<std::int64_t>(l->total) : 0;
}

struct TradeColumns {
  Rows<std::uint64_t, std::uint16_t, std::uint64_t, std::uint8_t, std::uint64_t, std::uint8_t,
       std::int64_t, std::int64_t, std::int64_t, std::int64_t, std::int64_t, std::int64_t,
       std::uint8_t>
      rows;

  void push(std::uint64_t i, std::uint16_t code, const TradeRow& r) {
    rows.push(i, code, r.timestamp, r.type, r.match, r.side, r.price, r.shares, price_of(r.bid),
              shares_of(r.bid), price_of(r.ask), shares_of(r.ask), r.cross_type);
  }

  void spread() { rows.spread(); }

  nb::dict to_python() {
    return rows.to_python({"index", "locate", "timestamp", "type", "match", "side", "price",
                           "shares", "bid_price", "bid_shares", "ask_price", "ask_shares",
                           "cross_type"});
  }
};

// The symbols of a call, or none for all.
using Symbols = std::optional<std::vector<std::string>>;

// The trades of a file for Trades and TopLevels: TradeRows; the match numbers of the Broken Trade
// messages of every symbol (D059); and the index of the last System Event message of each code
// (D070).
class Tape {
 public:
  explicit Tape(const Symbols& symbols) : rows_(symbols ? TradeRows(*symbols) : TradeRows()) {}

  // Takes a message before the book applies it.
  template <class B, class M>
  void take(const B& book, std::uint64_t index, const M& m, TradeColumns& out) {
    rows_(book, m, [&](const TradeRow& r) { out.push(index, m.h.locate, r); });
    if constexpr (std::is_same_v<M, BrokenTrade>) broken_.push_back(m.match);
    if constexpr (std::is_same_v<M, SystemEvent>) events_.insert_or_assign(m.event_code, index);
  }

  const ChosenSymbols& symbols() const { return rows_.symbols(); }
  const std::vector<std::uint64_t>& broken() const { return broken_; }
  const std::map<char, std::uint64_t>& events() const { return events_; }

 private:
  TradeRows rows_;
  std::vector<std::uint64_t> broken_;
  std::map<char, std::uint64_t> events_;
};

struct TopColumns {
  TopColumns(std::size_t levels, bool with_trades) : depth(levels), rows(4 * levels) {
    if (with_trades) trades.emplace();
  }

  std::size_t depth;
  Rows<std::uint64_t, std::uint16_t, std::uint64_t, std::uint8_t, std::uint64_t, std::uint8_t,
       std::uint8_t, std::uint8_t, std::uint8_t>
      rows;
  std::optional<TradeColumns> trades;  // of the same messages

  void push(std::uint64_t i, std::uint16_t code, const TopRow& r) {
    std::int64_t* to =
        rows.push(i, code, r.timestamp, r.type, r.ref, r.a2_crossed, r.a1, r.bids, r.asks);
    for (std::size_t k = 0; k < depth; ++k) {
      for (const Level* l : {r.bid[k], r.ask[k]}) {  // nullptr where there is none
        *to++ = price_of(l);
        *to++ = shares_of(l);
      }
    }
  }

  void spread() {
    rows.spread();
    if (trades) trades->spread();
  }

  // {column: array}, every column at its type also when there is no row; with trades, a pair of it
  // and theirs.
  nb::object to_python() {
    nb::dict d = rows.to_python({"index", "locate", "timestamp", "type", "ref", "a2_crossed", "a1",
                                 "bid_levels", "ask_levels"});
    std::size_t column = 0;
    for (std::size_t k = 1; k <= depth; ++k) {
      for (const char* name : {"bid_price_", "bid_shares_", "ask_price_", "ask_shares_"}) {
        d[(name + std::to_string(k)).c_str()] = rows.more(column++);
      }
    }
    if (trades) return nb::make_tuple(d, trades->to_python());
    return d;
  }
};

std::size_t depth_of(std::int64_t depth) {
  if (depth < 1 || depth > static_cast<std::int64_t>(kMaxDepth)) {
    throw std::invalid_argument("depth must be 1 to " + std::to_string(kMaxDepth) + ", not " +
                                std::to_string(depth));
  }
  return static_cast<std::size_t>(depth);
}

std::uint64_t every_of(const std::optional<std::int64_t>& every) {
  if (every && *every < 1) {
    throw std::invalid_argument("every must be at least 1 nanosecond, not " +
                                std::to_string(*every));
  }
  return static_cast<std::uint64_t>(every.value_or(0));
}

// The rows of `itchl3 dump` for chosen symbols or for all: TopRows over the study that
// `itchl3 dump` runs, Study<SortedLevels> with StudyConfig{} and the file's market, with prefault
// off. With every, the last of them for each symbol at each multiple of every nanoseconds since
// midnight (D057). With trades, beside them the rows that Trades gives of the same messages (D071).
class TopLevels {
 public:
  TopLevels(const Symbols& symbols, std::int64_t depth, const std::string& market,
            const std::optional<std::int64_t>& every, bool trades)
      : rows_(symbols ? TopRows(*symbols, depth_of(depth)) : TopRows(depth_of(depth))),
        study_(make_study(market_of(market))),
        every_(every_of(every)) {
    if (trades) tape_.emplace(symbols);
  }

  TopColumns columns() const { return {rows_.depth(), tape_.has_value()}; }

  template <class M>
  void take(std::uint64_t offset, std::uint64_t index, const M& m, TopColumns& out) {
    if (tape_) tape_->take(study_->book(), index, m, *out.trades);
    study_->apply(offset, m);
    rows_(*study_, m, [&](std::size_t i, const TopRow& r) {
      if (every_ == 0) return out.push(index, m.h.locate, r);
      if (i >= last_.size()) last_.resize(i + 1);
      last_[i].set(index, m.h.locate, r);
      any_ = true;
    });
    now_ = m.h.timestamp;
  }

  // Before a message of that timestamp: with every, pushes the rows of the times before it, until
  // the table has n. Returns whether they all fitted.
  bool ready(std::uint64_t timestamp, std::size_t n, TopColumns& out) {
    if (every_ == 0) return true;
    if (!any_ && next_ < timestamp) next_ = (timestamp + every_ - 1) / every_ * every_;
    for (; next_ < timestamp; next_ += every_, symbol_ = 0) {
      for (; symbol_ < last_.size(); ++symbol_) {
        Last& l = last_[symbol_];
        if (l.row.type == 0) continue;
        if (out.rows.size() == n) return false;
        l.row.timestamp = next_;
        out.push(l.index, l.locate, l.row);
      }
    }
    return true;
  }

  // At the end of the file: the same for the time of its last message; the next call goes on.
  void finish(std::size_t n, TopColumns& out) { ready(now_ + 1, n, out); }

  const ChosenSymbols& symbols() const { return rows_.symbols(); }

  std::array<std::uint64_t, 4> refused() const {
    std::array<std::uint64_t, 4> counts{};
    for (const auto& of_type : study_->counts().a1) {
      for (std::size_t k = 0; k < counts.size(); ++k) counts[k] += of_type[k];
    }
    return counts;
  }
  const Tape& tape() const { return tape_.value(); }

 private:
  using TopStudy = Study<SortedLevels, GrowingPagedOrderIndex>;

  // A symbol's last row, its type 0 before the first, with copies of the levels it points to.
  struct Last {
    std::uint64_t index = 0;
    std::uint16_t locate = 0;
    TopRow row;
    std::array<Level, kMaxDepth> bid{}, ask{};

    void set(std::uint64_t i, std::uint16_t code, const TopRow& r) {
      index = i;
      locate = code;
      row = r;
      for (std::size_t k = 0; k < r.bids; ++k) row.bid[k] = &(bid[k] = *r.bid[k]);
      for (std::size_t k = 0; k < r.asks; ++k) row.ask[k] = &(ask[k] = *r.ask[k]);
    }
  };

  static std::unique_ptr<TopStudy> make_study(char market) {
    StudyConfig config;
    config.market = market;
    config.prefault = false;
    return std::make_unique<TopStudy>(config);
  }

  TopRows rows_;
  std::unique_ptr<TopStudy> study_;
  std::uint64_t every_;     // 0 for a row after each message
  std::deque<Last> last_;   // by the i of TopRows; a deque, as a row points into its own Last
  bool any_ = false;        // a symbol has a row
  std::uint64_t now_ = 0;   // the timestamp of the last message
  std::uint64_t next_ = 0;  // the next time to give, from the symbol_-th symbol on
  std::size_t symbol_ = 0;
  std::optional<Tape> tape_;
};

// The trades of chosen symbols or of all over the Reader's book.
class Trades {
 public:
  explicit Trades(const Symbols& symbols)
      : tape_(symbols), book_(std::make_unique<ReaderBook>(BookConfig{.prefault = false})) {}

  TradeColumns columns() const { return {}; }
  bool ready(std::uint64_t, std::size_t, const TradeColumns&) const { return true; }
  void finish(std::size_t, const TradeColumns&) const {}

  template <class M>
  void take(std::uint64_t offset, std::uint64_t index, const M& m, TradeColumns& out) {
    tape_.take(*book_, index, m, out);
    book_->apply(offset, m);
  }

  const ChosenSymbols& symbols() const { return tape_.symbols(); }
  std::array<std::uint64_t, 4> refused() const { return book_->listener().counts; }
  const Tape& tape() const { return tape_; }

 private:
  Tape tape_;
  std::unique_ptr<ReaderBook> book_;
};

struct OrderColumns {
  Rows<std::uint64_t, std::uint16_t, std::uint64_t, std::uint8_t, std::uint64_t, std::uint64_t,
       std::uint8_t, std::int64_t, std::int64_t, std::int64_t>
      rows;

  void push(std::uint64_t i, std::uint16_t code, const OrderRow& r) {
    rows.push(i, code, r.timestamp, r.type, r.ref, r.old_ref, r.side, r.price, r.shares,
              r.remaining);
  }

  void spread() { rows.spread(); }

  nb::dict to_python() {
    return rows.to_python({"index", "locate", "timestamp", "type", "ref", "old_ref", "side",
                           "price", "shares", "remaining"});
  }
};

// The order messages of chosen symbols or of all: OrderRows over the Reader's book.
class Orders {
 public:
  explicit Orders(const Symbols& symbols)
      : rows_(symbols ? OrderRows(*symbols) : OrderRows()),
        book_(std::make_unique<ReaderBook>(BookConfig{.prefault = false})) {}

  OrderColumns columns() const { return {}; }
  bool ready(std::uint64_t, std::size_t, const OrderColumns&) const { return true; }
  void finish(std::size_t, const OrderColumns&) const {}

  template <class M>
  void take(std::uint64_t offset, std::uint64_t index, const M& m, OrderColumns& out) {
    std::optional<OrderRow> row;
    rows_(*book_, m, [&](const OrderRow& r) { row = r; });
    book_->apply(offset, m);  // may throw, and then the message has no row
    if (row) out.push(index, m.h.locate, *row);
  }

  const ChosenSymbols& symbols() const { return rows_.symbols(); }
  std::array<std::uint64_t, 4> refused() const { return book_->listener().counts; }

 private:
  OrderRows rows_;
  std::unique_ptr<ReaderBook> book_;
};

// The rows that RowsOfFile, TopLevels, Trades or Orders, makes of a file's messages, a batch at a
// time.
template <class RowsOfFile>
class Table : public Stream {
 public:
  template <class... Args>
  explicit Table(const std::filesystem::path& path, const Args&... args)
      : Stream(path), rows_(args...) {}

  // The rows of the next n messages, or with every at most n rows, as the columns' to_python gives
  // them, or None at the end of the file. A symbol never announced in the file raises ValueError at
  // its end.
  std::optional<nb::object> read(std::size_t n) {
    auto columns = rows_.columns();
    columns.rows.expect((std::min)(last_, n));
    const std::size_t taken = run(
        n, [&](std::size_t messages) { return messages > 0 || columns.rows.size() > 0; },
        [&](std::uint64_t timestamp) { return rows_.ready(timestamp, n, columns); },
        [&](std::uint64_t offset, std::uint64_t index, const auto& m) {
          rows_.take(offset, index, m, columns);
        },
        [&](bool at_end) {
          if (at_end) rows_.finish(n, columns);
          columns.spread();
        });
    const std::array<std::uint64_t, 4> refused = rows_.refused();
    warn_at_end(&refused);
    if (taken == 0 && columns.rows.size() == 0) {  // the end of the file
      const ChosenSymbols& symbols = rows_.symbols();
      for (std::size_t i = 0; i < symbols.size(); ++i) {
        if (symbols.locate(i) == 0) {
          throw std::invalid_argument("symbol " + symbols.name(i) +
                                      " was never announced; Nasdaq writes symbols in capitals "
                                      "and a share class as in BRK.B");
        }
      }
      return std::nullopt;
    }
    last_ = columns.rows.size();
    return columns.to_python();
  }

  nb::dict unknown_types() const { return Stream::unknown_types(); }

  // Counts and names, no query of the book, so an error leaves them readable.
  nb::dict refused() const {
    idle();
    return refusals(rows_.refused());
  }

  // With a Tape: the match numbers of the Broken Trade messages so far.
  nb::object broken() const {
    idle();
    std::vector<std::uint64_t> copy = rows_.tape().broken();
    return array(copy);
  }

  // With a Tape: {event code: index} of the System Event messages so far.
  nb::dict events() const {
    idle();
    nb::dict out;
    for (const auto& [code, index] : rows_.tape().events()) out[text_of(code)] = index;
    return out;
  }

  // {locate: symbol} for the chosen symbols announced so far.
  nb::dict symbols() const {
    idle();
    nb::dict out;
    const ChosenSymbols& symbols = rows_.symbols();
    for (std::size_t i = 0; i < symbols.size(); ++i) {
      if (symbols.locate(i) != 0) out[nb::int_(symbols.locate(i))] = symbols.name(i);
    }
    return out;
  }

  // The class in Python, whose constructor the caller adds.
  static nb::class_<Table> bind(nb::module_& m, const char* name, const char* doc) {
    return nb::class_<Table>(m, name, doc)
        .def("read", &Table::read, "n"_a,
             "The rows of the next n messages as {column: array}, for TopLevels with trades a pair "
             "of "
             "its rows and theirs, or None at the end of the file.")
        .def_prop_ro("refused", &Table::refused,
                     "The messages the book left unapplied so far, counted by reason.")
        .def_prop_ro("unknown_types", &Table::unknown_types,
                     "The frames of a type outside SPEC.md section 4 skipped so far, by type byte.")
        .def_prop_ro("symbols", &Table::symbols,
                     "{locate: symbol} for the chosen symbols announced so far.");
  }

 private:
  RowsOfFile rows_;
  std::size_t last_ = 0;  // the rows of the last table
};

// The report of `itchl3 check` on the file, as JSON. Signals are checked every 2^20 messages;
// what they raise passes out through current_stop, which rethrows exceptions it does not know.
std::string check(const std::filesystem::path& path, const std::string& market) {
  CheckOptions options;
  options.study.market = market_of(market);
  options.study.prefault = false;
  const std::string file = utf8(path);
  CheckResult r;
  const nb::gil_scoped_release release;
  std::uint64_t count = 0;
  read_file(r, file, options, [&count](const auto&, const Completeness&, const auto&) {
    if ((++count & ((std::uint64_t{1} << 20) - 1)) == 0) check_signals();
  });
  return check_report(r, file);
}

}  // namespace
}  // namespace itchl3

NB_MODULE(_core, m) {
  using namespace itchl3;
  // Each adds the class to the module and translates the C++ exception of its name to it.
  const nb::exception<FrameError> frame_error(m, "FrameError", PyExc_RuntimeError);
  const nb::exception<TruncatedStream> truncated(m, "TruncatedStream", PyExc_RuntimeError);
  const nb::exception<GzipError> gzip_error(m, "GzipError", PyExc_RuntimeError);
  const nb::exception<DataError> data_error(m, "DataError", PyExc_RuntimeError);
  const nb::exception<CapacityError> capacity_error(m, "CapacityError", PyExc_RuntimeError);
  const nb::exception<InvariantError> invariant_error(m, "InvariantError", PyExc_RuntimeError);

  nb::class_<Reader>(m, "Reader", "Reads messages; itchl3.Reader adds the text columns' dtypes.")
      .def(nb::init<const std::filesystem::path&, bool>(), "path"_a, nb::kw_only(),
           "book"_a = false)
      .def("read", &Reader::read, "n"_a = std::size_t{1} << 20,
           "Decodes the next n messages into {type: {column: array}}.")
      .def("advance", &Reader::advance, "n"_a,
           "Reads the next n messages as read does, applying them to the book if there is one, "
           "without returning them; returns how many, fewer than n only at the end of the file.")
      .def_prop_ro("messages", &Reader::messages, "The number of messages read so far.")
      .def_prop_ro("unknown_types", &Reader::unknown_types,
                   "The frames of a type outside SPEC.md section 4 skipped so far, by type byte.")
      .def_prop_ro("refused", &Reader::refused,
                   "The messages the book left unapplied so far, counted by reason.")
      .def("best", &Reader::best, "locate"_a, "side"_a,
           "The best level of side 'B' or 'S' as (price, shares, orders), or None if it is "
           "empty.")
      .def("depth", &Reader::depth, "locate"_a, "side"_a, "n"_a,
           "Up to n levels of side 'B' or 'S', best first, each (price, shares, orders).")
      .def("locate", &Reader::locate, "symbol"_a,
           "The stock locate under which the symbol was last announced, or None.")
      .def("symbol", &Reader::symbol, "locate"_a,
           "The symbol the last Stock Directory message for this locate named, or None.");
  const auto with_tape = []<class T>(nb::class_<T> table) {
    return table
        .def_prop_ro("broken", &T::broken,
                     "The match numbers of the Broken Trade messages so far, of every symbol.")
        .def_prop_ro("events", &T::events,
                     "{event code: index} of the System Event messages so far.");
  };
  with_tape(Table<TopLevels>::bind(
                m, "TopLevels",
                "The rows of `itchl3 dump`; itchl3.top_levels gives them as an iterator."))
      .def(nb::init<const std::filesystem::path&, const Symbols&, std::int64_t, const std::string&,
                    const std::optional<std::int64_t>&, bool>(),
           "path"_a, "symbols"_a.none(), nb::kw_only(), "depth"_a, "market"_a, "every"_a.none(),
           "trades"_a);
  with_tape(
      Table<Trades>::bind(m, "Trades", "The trades; itchl3.trades gives them as an iterator."))
      .def(nb::init<const std::filesystem::path&, const Symbols&>(), "path"_a, "symbols"_a.none());
  Table<Orders>::bind(m, "Orders", "The order messages; itchl3.orders gives them as an iterator.")
      .def(nb::init<const std::filesystem::path&, const Symbols&>(), "path"_a, "symbols"_a.none());
  m.def("check", &check, "path"_a, nb::kw_only(), "market"_a,
        "The report of `itchl3 check` on the file, as JSON.");
  m.attr("text_columns") = text_columns();
}
