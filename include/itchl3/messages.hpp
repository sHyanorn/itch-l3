#pragma once

// The 22 message types of Nasdaq TotalView-ITCH 5.0 (revision of May 3, 2018), SPEC.md section 4.
// Offsets and lengths are the specification's; every message starts with the same 11-byte header:
// type (0, 1), stock locate (1, 2), tracking number (3, 2), timestamp (5, 6).

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "itchl3/endian.hpp"

namespace itchl3 {

using Symbol = std::array<char, 8>;

struct Header {
  char type;
  std::uint16_t locate;
  std::uint16_t tracking;
  std::uint64_t timestamp;  // nanoseconds since midnight
};

inline Header decode_header(const std::uint8_t* p) noexcept {
  return {static_cast<char>(p[0]), load_be<std::uint16_t>(p + 1), load_be<std::uint16_t>(p + 3),
          load_be48(p + 5)};
}

inline Symbol load_symbol(const std::uint8_t* p) noexcept {
  Symbol s;
  for (std::size_t i = 0; i < s.size(); ++i) s[i] = static_cast<char>(p[i]);
  return s;
}

inline char load_char(const std::uint8_t* p) noexcept { return static_cast<char>(*p); }

struct SystemEvent {
  static constexpr char kType = 'S';
  static constexpr std::size_t kLength = 12;
  Header h;
  char event_code;
  static SystemEvent decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_char(p + 11)};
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
  static StockDirectory decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_symbol(p + 11),
            load_char(p + 19),
            load_char(p + 20),
            load_be<std::uint32_t>(p + 21),
            load_char(p + 25),
            load_char(p + 26),
            {load_char(p + 27), load_char(p + 28)},
            load_char(p + 29),
            load_char(p + 30),
            load_char(p + 31),
            load_char(p + 32),
            load_char(p + 33),
            load_be<std::uint32_t>(p + 34),
            load_char(p + 38)};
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
  static StockTradingAction decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_symbol(p + 11),
            load_char(p + 19),
            load_char(p + 20),
            {load_char(p + 21), load_char(p + 22), load_char(p + 23), load_char(p + 24)}};
  }
};

struct RegShoRestriction {
  static constexpr char kType = 'Y';
  static constexpr std::size_t kLength = 20;
  Header h;
  Symbol stock;
  char reg_sho_action;
  static RegShoRestriction decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_symbol(p + 11), load_char(p + 19)};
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
  static MarketParticipantPosition decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            {load_char(p + 11), load_char(p + 12), load_char(p + 13), load_char(p + 14)},
            load_symbol(p + 15),
            load_char(p + 23),
            load_char(p + 24),
            load_char(p + 25)};
  }
};

struct MwcbDeclineLevel {
  static constexpr char kType = 'V';
  static constexpr std::size_t kLength = 35;
  Header h;
  std::uint64_t level1;  // Price (8): eight implied decimals
  std::uint64_t level2;
  std::uint64_t level3;
  static MwcbDeclineLevel decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_be<std::uint64_t>(p + 11), load_be<std::uint64_t>(p + 19),
            load_be<std::uint64_t>(p + 27)};
  }
};

struct MwcbStatus {
  static constexpr char kType = 'W';
  static constexpr std::size_t kLength = 12;
  Header h;
  char breached_level;
  static MwcbStatus decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_char(p + 11)};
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
  static IpoQuotingPeriodUpdate decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_symbol(p + 11), load_be<std::uint32_t>(p + 19),
            load_char(p + 23), load_be<std::uint32_t>(p + 24)};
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
  static LuldAuctionCollar decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_symbol(p + 11),
            load_be<std::uint32_t>(p + 19),
            load_be<std::uint32_t>(p + 23),
            load_be<std::uint32_t>(p + 27),
            load_be<std::uint32_t>(p + 31)};
  }
};

struct OperationalHalt {
  static constexpr char kType = 'h';
  static constexpr std::size_t kLength = 21;
  Header h;
  Symbol stock;
  char market_code;
  char action;
  static OperationalHalt decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_symbol(p + 11), load_char(p + 19), load_char(p + 20)};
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
  static AddOrder decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),    load_be<std::uint64_t>(p + 11),
            load_char(p + 19),   load_be<std::uint32_t>(p + 20),
            load_symbol(p + 24), load_be<std::uint32_t>(p + 32)};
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
  static AddOrderMpid decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_be<std::uint64_t>(p + 11),
            load_char(p + 19),
            load_be<std::uint32_t>(p + 20),
            load_symbol(p + 24),
            load_be<std::uint32_t>(p + 32),
            {load_char(p + 36), load_char(p + 37), load_char(p + 38), load_char(p + 39)}};
  }
};

struct OrderExecuted {
  static constexpr char kType = 'E';
  static constexpr std::size_t kLength = 31;
  Header h;
  std::uint64_t ref;
  std::uint32_t shares;
  std::uint64_t match;
  static OrderExecuted decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_be<std::uint64_t>(p + 11), load_be<std::uint32_t>(p + 19),
            load_be<std::uint64_t>(p + 23)};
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
  static OrderExecutedWithPrice decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_be<std::uint64_t>(p + 11),
            load_be<std::uint32_t>(p + 19),
            load_be<std::uint64_t>(p + 23),
            load_char(p + 31),
            load_be<std::uint32_t>(p + 32)};
  }
};

struct OrderCancel {
  static constexpr char kType = 'X';
  static constexpr std::size_t kLength = 23;
  Header h;
  std::uint64_t ref;
  std::uint32_t shares;
  static OrderCancel decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_be<std::uint64_t>(p + 11), load_be<std::uint32_t>(p + 19)};
  }
};

struct OrderDelete {
  static constexpr char kType = 'D';
  static constexpr std::size_t kLength = 19;
  Header h;
  std::uint64_t ref;
  static OrderDelete decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_be<std::uint64_t>(p + 11)};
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
  static OrderReplace decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_be<std::uint64_t>(p + 11), load_be<std::uint64_t>(p + 19),
            load_be<std::uint32_t>(p + 27), load_be<std::uint32_t>(p + 31)};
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
  static Trade decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_be<std::uint64_t>(p + 11),
            load_char(p + 19),
            load_be<std::uint32_t>(p + 20),
            load_symbol(p + 24),
            load_be<std::uint32_t>(p + 32),
            load_be<std::uint64_t>(p + 36)};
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
  static CrossTrade decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_be<std::uint64_t>(p + 11),
            load_symbol(p + 19),
            load_be<std::uint32_t>(p + 27),
            load_be<std::uint64_t>(p + 31),
            load_char(p + 39)};
  }
};

struct BrokenTrade {
  static constexpr char kType = 'B';
  static constexpr std::size_t kLength = 19;
  Header h;
  std::uint64_t match;
  static BrokenTrade decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_be<std::uint64_t>(p + 11)};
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
  static Noii decode(const std::uint8_t* p) noexcept {
    return {decode_header(p),
            load_be<std::uint64_t>(p + 11),
            load_be<std::uint64_t>(p + 19),
            load_char(p + 27),
            load_symbol(p + 28),
            load_be<std::uint32_t>(p + 36),
            load_be<std::uint32_t>(p + 40),
            load_be<std::uint32_t>(p + 44),
            load_char(p + 48),
            load_char(p + 49)};
  }
};

struct RetailInterest {
  static constexpr char kType = 'N';
  static constexpr std::size_t kLength = 20;
  Header h;
  Symbol stock;
  char interest_flag;
  static RetailInterest decode(const std::uint8_t* p) noexcept {
    return {decode_header(p), load_symbol(p + 11), load_char(p + 19)};
  }
};

// The types in the order of SPEC.md section 4.
inline constexpr std::array<char, 22> kMessageTypes = {'S', 'R', 'H', 'Y', 'L', 'V', 'W', 'K',
                                                       'J', 'h', 'A', 'F', 'E', 'C', 'X', 'D',
                                                       'U', 'P', 'Q', 'B', 'I', 'N'};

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
  return t;
}();

// A payload that breaks SPEC.md section 4 (check C1). The run stops on it.
class FrameError : public std::runtime_error {
 public:
  FrameError(std::uint64_t offset, unsigned char type, std::size_t expected, std::size_t actual);
  std::uint64_t offset;  // of the frame's length field in the decompressed stream
  unsigned char type;
  std::size_t expected;  // 0 for a type outside the table
  std::size_t actual;
};

// Checks a payload against the length table and calls the visitor with the decoded message.
// Throws FrameError for an empty payload, an unknown type or a wrong length.
template <class Visitor>
void dispatch(const std::uint8_t* p, std::size_t len, std::uint64_t offset, Visitor&& v) {
  if (len == 0) throw FrameError(offset, 0, 0, 0);  // the end frame carries no message
  const unsigned char type = p[0];
  const std::size_t expected = kMessageLength[type];
  if (expected != len) throw FrameError(offset, type, expected, len);
  switch (type) {
    case 'S':
      return v(SystemEvent::decode(p));
    case 'R':
      return v(StockDirectory::decode(p));
    case 'H':
      return v(StockTradingAction::decode(p));
    case 'Y':
      return v(RegShoRestriction::decode(p));
    case 'L':
      return v(MarketParticipantPosition::decode(p));
    case 'V':
      return v(MwcbDeclineLevel::decode(p));
    case 'W':
      return v(MwcbStatus::decode(p));
    case 'K':
      return v(IpoQuotingPeriodUpdate::decode(p));
    case 'J':
      return v(LuldAuctionCollar::decode(p));
    case 'h':
      return v(OperationalHalt::decode(p));
    case 'A':
      return v(AddOrder::decode(p));
    case 'F':
      return v(AddOrderMpid::decode(p));
    case 'E':
      return v(OrderExecuted::decode(p));
    case 'C':
      return v(OrderExecutedWithPrice::decode(p));
    case 'X':
      return v(OrderCancel::decode(p));
    case 'D':
      return v(OrderDelete::decode(p));
    case 'U':
      return v(OrderReplace::decode(p));
    case 'P':
      return v(Trade::decode(p));
    case 'Q':
      return v(CrossTrade::decode(p));
    case 'B':
      return v(BrokenTrade::decode(p));
    case 'I':
      return v(Noii::decode(p));
    case 'N':
      return v(RetailInterest::decode(p));
    default:
      break;
  }
  throw FrameError(offset, type, expected, len);  // unreachable: the table covers the switch
}

}  // namespace itchl3
