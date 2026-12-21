#pragma once

// The 23 message types of Nasdaq TotalView-ITCH 5.0 (revision of April 28, 2023), SPEC.md
// section 4. Offsets and lengths are the specification's; every message starts with the same
// 11-byte header: type (0, 1), stock locate (1, 2), tracking number (3, 2), timestamp (5, 6).

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>

#include "itchl3/endian.hpp"

namespace itchl3 {

using Symbol = std::array<char, 8>;

// The N bytes of a message whose length the length table has checked.
template <std::size_t N>
using MessageBytes = std::span<const std::uint8_t, N>;

// Fields at fixed offsets of a message of N bytes. A field that does not fit in N bytes does not
// compile, so every offset below is checked against its message's length.
template <std::size_t Off, std::unsigned_integral T, std::size_t N>
  requires(Off + sizeof(T) <= N)
inline T be_at(MessageBytes<N> b) noexcept {
  return load_be<T>(b.data() + Off);
}

template <std::size_t Off, std::size_t N>
  requires(Off + 6 <= N)
inline std::uint64_t be48_at(MessageBytes<N> b) noexcept {
  return load_be48(b.data() + Off);
}

template <std::size_t Off, std::size_t N>
  requires(Off < N)
inline char char_at(MessageBytes<N> b) noexcept {
  return static_cast<char>(b[Off]);
}

template <std::size_t Off, std::size_t N>
  requires(Off + std::tuple_size_v<Symbol> <= N)
inline Symbol symbol_at(MessageBytes<N> b) noexcept {
  Symbol s;
  for (std::size_t i = 0; i < s.size(); ++i) s[i] = static_cast<char>(b[Off + i]);
  return s;
}

struct Header {
  char type;
  std::uint16_t locate;
  std::uint16_t tracking;
  std::uint64_t timestamp;  // nanoseconds since midnight
};

inline constexpr std::size_t kHeaderLength = 11;

// The header and each message's decode are always inlined, as dispatch is, so that a loop over
// messages pays no call per message; left to itself, GCC keeps some of the decoders out of line,
// which differ by length (bench-results/v2-dev/RESULTS.md).
template <std::size_t N>
  requires(N >= kHeaderLength)
[[gnu::always_inline]] inline Header decode_header(MessageBytes<N> b) noexcept {
  return {char_at<0>(b), be_at<1, std::uint16_t>(b), be_at<3, std::uint16_t>(b), be48_at<5>(b)};
}

struct SystemEvent {
  static constexpr char kType = 'S';
  static constexpr std::size_t kLength = 12;
  Header h;
  char event_code;
  [[gnu::always_inline]] static SystemEvent decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), char_at<11>(p)};
  }
};

struct StockDirectory {
  static constexpr char kType = 'R';
  static constexpr std::size_t kLength = 39;
  Header h;
  Symbol stock;
  char market_category;
  char financial_status;
  std::uint32_t round_lot_size;
  char round_lots_only;
  char issue_classification;
  std::array<char, 2> issue_subtype;
  char authenticity;
  char short_sale_threshold;
  char ipo_flag;
  char luld_reference_price_tier;
  char etp_flag;
  std::uint32_t etp_leverage_factor;
  char inverse_indicator;
  [[gnu::always_inline]] static StockDirectory decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            symbol_at<11>(p),
            char_at<19>(p),
            char_at<20>(p),
            be_at<21, std::uint32_t>(p),
            char_at<25>(p),
            char_at<26>(p),
            {char_at<27>(p), char_at<28>(p)},
            char_at<29>(p),
            char_at<30>(p),
            char_at<31>(p),
            char_at<32>(p),
            char_at<33>(p),
            be_at<34, std::uint32_t>(p),
            char_at<38>(p)};
  }
};

struct StockTradingAction {
  static constexpr char kType = 'H';
  static constexpr std::size_t kLength = 25;
  Header h;
  Symbol stock;
  char trading_state;
  char reserved;
  std::array<char, 4> reason;
  [[gnu::always_inline]] static StockTradingAction decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            symbol_at<11>(p),
            char_at<19>(p),
            char_at<20>(p),
            {char_at<21>(p), char_at<22>(p), char_at<23>(p), char_at<24>(p)}};
  }
};

struct RegShoRestriction {
  static constexpr char kType = 'Y';
  static constexpr std::size_t kLength = 20;
  Header h;
  Symbol stock;
  char reg_sho_action;
  [[gnu::always_inline]] static RegShoRestriction decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), symbol_at<11>(p), char_at<19>(p)};
  }
};

struct MarketParticipantPosition {
  static constexpr char kType = 'L';
  static constexpr std::size_t kLength = 26;
  Header h;
  std::array<char, 4> mpid;
  Symbol stock;
  char primary_market_maker;
  char market_maker_mode;
  char market_participant_state;
  [[gnu::always_inline]] static MarketParticipantPosition decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), {char_at<11>(p), char_at<12>(p), char_at<13>(p), char_at<14>(p)},
            symbol_at<15>(p), char_at<23>(p),
            char_at<24>(p),   char_at<25>(p)};
  }
};

struct MwcbDeclineLevel {
  static constexpr char kType = 'V';
  static constexpr std::size_t kLength = 35;
  Header h;
  std::uint64_t level1;  // Price (8): eight implied decimals
  std::uint64_t level2;
  std::uint64_t level3;
  [[gnu::always_inline]] static MwcbDeclineLevel decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p), be_at<19, std::uint64_t>(p),
            be_at<27, std::uint64_t>(p)};
  }
};

struct MwcbStatus {
  static constexpr char kType = 'W';
  static constexpr std::size_t kLength = 12;
  Header h;
  char breached_level;
  [[gnu::always_inline]] static MwcbStatus decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), char_at<11>(p)};
  }
};

struct IpoQuotingPeriodUpdate {
  static constexpr char kType = 'K';
  static constexpr std::size_t kLength = 28;
  Header h;
  Symbol stock;
  std::uint32_t release_time;  // seconds since midnight
  char release_qualifier;
  std::uint32_t ipo_price;
  [[gnu::always_inline]] static IpoQuotingPeriodUpdate decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), symbol_at<11>(p), be_at<19, std::uint32_t>(p), char_at<23>(p),
            be_at<24, std::uint32_t>(p)};
  }
};

struct LuldAuctionCollar {
  static constexpr char kType = 'J';
  static constexpr std::size_t kLength = 35;
  Header h;
  Symbol stock;
  std::uint32_t reference_price;
  std::uint32_t upper_price;
  std::uint32_t lower_price;
  std::uint32_t extension;
  [[gnu::always_inline]] static LuldAuctionCollar decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            symbol_at<11>(p),
            be_at<19, std::uint32_t>(p),
            be_at<23, std::uint32_t>(p),
            be_at<27, std::uint32_t>(p),
            be_at<31, std::uint32_t>(p)};
  }
};

struct OperationalHalt {
  static constexpr char kType = 'h';
  static constexpr std::size_t kLength = 21;
  Header h;
  Symbol stock;
  char market_code;
  char action;
  [[gnu::always_inline]] static OperationalHalt decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), symbol_at<11>(p), char_at<19>(p), char_at<20>(p)};
  }
};

struct AddOrder {
  static constexpr char kType = 'A';
  static constexpr std::size_t kLength = 36;
  Header h;
  std::uint64_t ref;
  char side;  // 'B' or 'S'
  std::uint32_t shares;
  Symbol stock;
  std::uint32_t price;
  [[gnu::always_inline]] static AddOrder decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p),
            char_at<19>(p),   be_at<20, std::uint32_t>(p),
            symbol_at<24>(p), be_at<32, std::uint32_t>(p)};
  }
};

struct AddOrderMpid {
  static constexpr char kType = 'F';
  static constexpr std::size_t kLength = 40;
  Header h;
  std::uint64_t ref;
  char side;
  std::uint32_t shares;
  Symbol stock;
  std::uint32_t price;
  std::array<char, 4> attribution;
  [[gnu::always_inline]] static AddOrderMpid decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            be_at<11, std::uint64_t>(p),
            char_at<19>(p),
            be_at<20, std::uint32_t>(p),
            symbol_at<24>(p),
            be_at<32, std::uint32_t>(p),
            {char_at<36>(p), char_at<37>(p), char_at<38>(p), char_at<39>(p)}};
  }
};

struct OrderExecuted {
  static constexpr char kType = 'E';
  static constexpr std::size_t kLength = 31;
  Header h;
  std::uint64_t ref;
  std::uint32_t shares;
  std::uint64_t match;
  [[gnu::always_inline]] static OrderExecuted decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p), be_at<19, std::uint32_t>(p),
            be_at<23, std::uint64_t>(p)};
  }
};

struct OrderExecutedWithPrice {
  static constexpr char kType = 'C';
  static constexpr std::size_t kLength = 36;
  Header h;
  std::uint64_t ref;
  std::uint32_t shares;
  std::uint64_t match;
  char printable;  // 'Y' or 'N'
  std::uint32_t price;
  [[gnu::always_inline]] static OrderExecutedWithPrice decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            be_at<11, std::uint64_t>(p),
            be_at<19, std::uint32_t>(p),
            be_at<23, std::uint64_t>(p),
            char_at<31>(p),
            be_at<32, std::uint32_t>(p)};
  }
};

struct OrderCancel {
  static constexpr char kType = 'X';
  static constexpr std::size_t kLength = 23;
  Header h;
  std::uint64_t ref;
  std::uint32_t shares;
  [[gnu::always_inline]] static OrderCancel decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p), be_at<19, std::uint32_t>(p)};
  }
};

struct OrderDelete {
  static constexpr char kType = 'D';
  static constexpr std::size_t kLength = 19;
  Header h;
  std::uint64_t ref;
  [[gnu::always_inline]] static OrderDelete decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p)};
  }
};

struct OrderReplace {
  static constexpr char kType = 'U';
  static constexpr std::size_t kLength = 35;
  Header h;
  std::uint64_t old_ref;
  std::uint64_t new_ref;
  std::uint32_t shares;
  std::uint32_t price;
  [[gnu::always_inline]] static OrderReplace decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p), be_at<19, std::uint64_t>(p),
            be_at<27, std::uint32_t>(p), be_at<31, std::uint32_t>(p)};
  }
};

struct Trade {
  static constexpr char kType = 'P';
  static constexpr std::size_t kLength = 44;
  Header h;
  std::uint64_t ref;
  char side;
  std::uint32_t shares;
  Symbol stock;
  std::uint32_t price;
  std::uint64_t match;
  [[gnu::always_inline]] static Trade decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            be_at<11, std::uint64_t>(p),
            char_at<19>(p),
            be_at<20, std::uint32_t>(p),
            symbol_at<24>(p),
            be_at<32, std::uint32_t>(p),
            be_at<36, std::uint64_t>(p)};
  }
};

struct CrossTrade {
  static constexpr char kType = 'Q';
  static constexpr std::size_t kLength = 40;
  Header h;
  std::uint64_t shares;
  Symbol stock;
  std::uint32_t price;
  std::uint64_t match;
  char cross_type;
  [[gnu::always_inline]] static CrossTrade decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            be_at<11, std::uint64_t>(p),
            symbol_at<19>(p),
            be_at<27, std::uint32_t>(p),
            be_at<31, std::uint64_t>(p),
            char_at<39>(p)};
  }
};

struct BrokenTrade {
  static constexpr char kType = 'B';
  static constexpr std::size_t kLength = 19;
  Header h;
  std::uint64_t match;
  [[gnu::always_inline]] static BrokenTrade decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), be_at<11, std::uint64_t>(p)};
  }
};

struct Noii {
  static constexpr char kType = 'I';
  static constexpr std::size_t kLength = 50;
  Header h;
  std::uint64_t paired_shares;
  std::uint64_t imbalance_shares;
  char imbalance_direction;
  Symbol stock;
  std::uint32_t far_price;
  std::uint32_t near_price;
  std::uint32_t current_reference_price;
  char cross_type;
  char price_variation_indicator;
  [[gnu::always_inline]] static Noii decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            be_at<11, std::uint64_t>(p),
            be_at<19, std::uint64_t>(p),
            char_at<27>(p),
            symbol_at<28>(p),
            be_at<36, std::uint32_t>(p),
            be_at<40, std::uint32_t>(p),
            be_at<44, std::uint32_t>(p),
            char_at<48>(p),
            char_at<49>(p)};
  }
};

struct RetailInterest {
  static constexpr char kType = 'N';
  static constexpr std::size_t kLength = 20;
  Header h;
  Symbol stock;
  char interest_flag;
  [[gnu::always_inline]] static RetailInterest decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p), symbol_at<11>(p), char_at<19>(p)};
  }
};

// Direct Listing with Capital Raise Price Discovery, added in the revision of April 28, 2023.
struct DirectListingCapitalRaise {
  static constexpr char kType = 'O';
  static constexpr std::size_t kLength = 48;
  Header h;
  Symbol stock;
  char open_eligibility_status;
  std::uint32_t minimum_allowable_price;
  std::uint32_t maximum_allowable_price;
  std::uint32_t near_execution_price;
  std::uint64_t near_execution_time;  // nanoseconds since midnight
  std::uint32_t lower_price_range_collar;
  std::uint32_t upper_price_range_collar;
  [[gnu::always_inline]] static DirectListingCapitalRaise decode(MessageBytes<kLength> p) noexcept {
    return {decode_header(p),
            symbol_at<11>(p),
            char_at<19>(p),
            be_at<20, std::uint32_t>(p),
            be_at<24, std::uint32_t>(p),
            be_at<28, std::uint32_t>(p),
            be_at<32, std::uint64_t>(p),
            be_at<40, std::uint32_t>(p),
            be_at<44, std::uint32_t>(p)};
  }
};

// The types in the order of SPEC.md section 4: those of the revision of May 3, 2018, then `O`.
inline constexpr std::array<char, 23> kMessageTypes = {'S', 'R', 'H', 'Y', 'L', 'V', 'W', 'K',
                                                       'J', 'h', 'A', 'F', 'E', 'C', 'X', 'D',
                                                       'U', 'P', 'Q', 'B', 'I', 'N', 'O'};

// Stock locate codes are two bytes, so a feed has at most this many symbols.
inline constexpr std::size_t kLocates = 65536;

// Position of a type in kMessageTypes; kMessageTypes.size() for a type outside the table.
inline constexpr std::array<std::uint8_t, 256> kTypeIndex = [] {
  std::array<std::uint8_t, 256> t{};
  t.fill(static_cast<std::uint8_t>(kMessageTypes.size()));
  for (std::size_t i = 0; i < kMessageTypes.size(); ++i) {
    t[static_cast<unsigned char>(kMessageTypes[i])] = static_cast<std::uint8_t>(i);
  }
  return t;
}();

// The messages that change the book: adds, executions, cancels, deletes and replaces.
inline constexpr bool is_book_message(char type) noexcept {
  return type == 'A' || type == 'F' || type == 'E' || type == 'C' || type == 'X' || type == 'D' ||
         type == 'U';
}

// Payload length by type byte; 0 marks a type outside SPEC.md section 4.
inline constexpr std::array<std::uint8_t, 256> kMessageLength = [] {
  std::array<std::uint8_t, 256> t{};
  auto set = [&t]<class M>(M*) { t[static_cast<unsigned char>(M::kType)] = M::kLength; };
  set(static_cast<SystemEvent*>(nullptr));
  set(static_cast<StockDirectory*>(nullptr));
  set(static_cast<StockTradingAction*>(nullptr));
  set(static_cast<RegShoRestriction*>(nullptr));
  set(static_cast<MarketParticipantPosition*>(nullptr));
  set(static_cast<MwcbDeclineLevel*>(nullptr));
  set(static_cast<MwcbStatus*>(nullptr));
  set(static_cast<IpoQuotingPeriodUpdate*>(nullptr));
  set(static_cast<LuldAuctionCollar*>(nullptr));
  set(static_cast<OperationalHalt*>(nullptr));
  set(static_cast<AddOrder*>(nullptr));
  set(static_cast<AddOrderMpid*>(nullptr));
  set(static_cast<OrderExecuted*>(nullptr));
  set(static_cast<OrderExecutedWithPrice*>(nullptr));
  set(static_cast<OrderCancel*>(nullptr));
  set(static_cast<OrderDelete*>(nullptr));
  set(static_cast<OrderReplace*>(nullptr));
  set(static_cast<Trade*>(nullptr));
  set(static_cast<CrossTrade*>(nullptr));
  set(static_cast<BrokenTrade*>(nullptr));
  set(static_cast<Noii*>(nullptr));
  set(static_cast<RetailInterest*>(nullptr));
  set(static_cast<DirectListingCapitalRaise*>(nullptr));
  return t;
}();

// A payload that breaks SPEC.md section 4 (check C1): a known type of a wrong length, or an empty
// payload or an unknown type passed to dispatch, which the frame readers skip (D048). The run
// stops on it.
class FrameError : public std::runtime_error {
 public:
  FrameError(std::uint64_t offset, unsigned char type, std::size_t expected, std::size_t actual);
  std::uint64_t offset;  // of the frame's length field in the decompressed stream
  unsigned char type;
  std::size_t expected;  // 0 for a type outside the table
  std::size_t actual;
};

// Checks a payload against the length table and calls the visitor with the decoded message.
// Throws FrameError for an empty payload, an unknown type or a wrong length. Always inlined, so
// the switch and the decoding sit in every loop that calls it, at every optimisation level.
template <class Visitor>
[[gnu::always_inline]] inline void dispatch(Payload p, std::uint64_t offset, Visitor&& v) {
  if (p.empty()) throw FrameError(offset, 0, 0, 0);  // the end frame carries no message
  const unsigned char type = p[0];
  const std::size_t expected = kMessageLength[type];
  if (expected != p.size()) throw FrameError(offset, type, expected, p.size());
  switch (type) {
    case 'S':
      return v(SystemEvent::decode(p.first<SystemEvent::kLength>()));
    case 'R':
      return v(StockDirectory::decode(p.first<StockDirectory::kLength>()));
    case 'H':
      return v(StockTradingAction::decode(p.first<StockTradingAction::kLength>()));
    case 'Y':
      return v(RegShoRestriction::decode(p.first<RegShoRestriction::kLength>()));
    case 'L':
      return v(MarketParticipantPosition::decode(p.first<MarketParticipantPosition::kLength>()));
    case 'V':
      return v(MwcbDeclineLevel::decode(p.first<MwcbDeclineLevel::kLength>()));
    case 'W':
      return v(MwcbStatus::decode(p.first<MwcbStatus::kLength>()));
    case 'K':
      return v(IpoQuotingPeriodUpdate::decode(p.first<IpoQuotingPeriodUpdate::kLength>()));
    case 'J':
      return v(LuldAuctionCollar::decode(p.first<LuldAuctionCollar::kLength>()));
    case 'h':
      return v(OperationalHalt::decode(p.first<OperationalHalt::kLength>()));
    case 'A':
      return v(AddOrder::decode(p.first<AddOrder::kLength>()));
    case 'F':
      return v(AddOrderMpid::decode(p.first<AddOrderMpid::kLength>()));
    case 'E':
      return v(OrderExecuted::decode(p.first<OrderExecuted::kLength>()));
    case 'C':
      return v(OrderExecutedWithPrice::decode(p.first<OrderExecutedWithPrice::kLength>()));
    case 'X':
      return v(OrderCancel::decode(p.first<OrderCancel::kLength>()));
    case 'D':
      return v(OrderDelete::decode(p.first<OrderDelete::kLength>()));
    case 'U':
      return v(OrderReplace::decode(p.first<OrderReplace::kLength>()));
    case 'P':
      return v(Trade::decode(p.first<Trade::kLength>()));
    case 'Q':
      return v(CrossTrade::decode(p.first<CrossTrade::kLength>()));
    case 'B':
      return v(BrokenTrade::decode(p.first<BrokenTrade::kLength>()));
    case 'I':
      return v(Noii::decode(p.first<Noii::kLength>()));
    case 'N':
      return v(RetailInterest::decode(p.first<RetailInterest::kLength>()));
    case 'O':
      return v(DirectListingCapitalRaise::decode(p.first<DirectListingCapitalRaise::kLength>()));
    default:
      break;
  }
  throw FrameError(offset, type, expected, p.size());  // unreachable: the table covers the switch
}

}  // namespace itchl3
