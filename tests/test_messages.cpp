// Golden messages: one of every type of SPEC.md section 4, written byte by byte from the offsets
// and lengths in the tables of TotalView-ITCH 5.0 section 4 (revision of April 28, 2023), then
// decoded field by field. The lengths below are typed from the specification, not taken from
// kMessageLength.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "itchl3/messages.hpp"

namespace {

using namespace itchl3;
using Bytes = std::vector<std::uint8_t>;

// Offsets 0 to 10: type, stock locate 0x012A, tracking number 0x0307, timestamp 0x123456789ABC.
Bytes header(char type) {
  return {
      static_cast<std::uint8_t>(type), 0x01, 0x2A, 0x03, 0x07, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC};
}

void append(Bytes& b, std::initializer_list<std::uint8_t> bytes) {
  b.insert(b.end(), bytes.begin(), bytes.end());
}

void append(Bytes& b, const std::string& ascii) { b.insert(b.end(), ascii.begin(), ascii.end()); }

void expect_header(const Header& h, char type) {
  EXPECT_EQ(h.type, type);
  EXPECT_EQ(h.locate, 0x012A);
  EXPECT_EQ(h.tracking, 0x0307);
  EXPECT_EQ(h.timestamp, 0x123456789ABCu);
}

Symbol sym(const char* s) {
  Symbol r;
  for (std::size_t i = 0; i < 8; ++i) r[i] = s[i];
  return r;
}

// Decodes through dispatch, as the handler does, and returns the one message it produced.
template <class M>
M decode_one(const Bytes& b) {
  M out{};
  int calls = 0;
  dispatch(b, 0, [&](const auto& m) {
    if constexpr (std::is_same_v<std::decay_t<decltype(m)>, M>) {
      out = m;
      ++calls;
    }
  });
  EXPECT_EQ(calls, 1);
  return out;
}

TEST(Golden, SystemEvent) {
  Bytes b = header('S');
  append(b, {'Q'});  // 11 Event Code
  ASSERT_EQ(b.size(), 12u);
  const auto m = decode_one<SystemEvent>(b);
  expect_header(m.h, 'S');
  EXPECT_EQ(m.event_code, 'Q');
}

TEST(Golden, StockDirectory) {
  Bytes b = header('R');
  append(b, std::string("AAPL    "));    // 11 Stock (8)
  append(b, {'Q', 'D'});                 // 19 Market Category, 20 Financial Status Indicator
  append(b, {0x00, 0x00, 0x00, 0x64});   // 21 Round Lot Size = 100
  append(b, {'Y', 'C'});                 // 25 Round Lots Only, 26 Issue Classification
  append(b, std::string("Z "));          // 27 Issue Sub-Type (2)
  append(b, {'P', 'N', 'I', '1', 'E'});  // 29 Authenticity, 30 Short Sale Threshold, 31 IPO Flag,
                                         // 32 LULD Reference Price Tier, 33 ETP Flag
  append(b, {0x00, 0x00, 0x00, 0x03});   // 34 ETP Leverage Factor = 3
  append(b, {'V'});                      // 38 Inverse Indicator
  ASSERT_EQ(b.size(), 39u);
  const auto m = decode_one<StockDirectory>(b);
  expect_header(m.h, 'R');
  EXPECT_EQ(m.stock, sym("AAPL    "));
  EXPECT_EQ(m.market_category, 'Q');
  EXPECT_EQ(m.financial_status, 'D');
  EXPECT_EQ(m.round_lot_size, 100u);
  EXPECT_EQ(m.round_lots_only, 'Y');
  EXPECT_EQ(m.issue_classification, 'C');
  EXPECT_EQ(m.issue_subtype[0], 'Z');
  EXPECT_EQ(m.issue_subtype[1], ' ');
  EXPECT_EQ(m.authenticity, 'P');
  EXPECT_EQ(m.short_sale_threshold, 'N');
  EXPECT_EQ(m.ipo_flag, 'I');
  EXPECT_EQ(m.luld_reference_price_tier, '1');
  EXPECT_EQ(m.etp_flag, 'E');
  EXPECT_EQ(m.etp_leverage_factor, 3u);
  EXPECT_EQ(m.inverse_indicator, 'V');
}

TEST(Golden, StockTradingAction) {
  Bytes b = header('H');
  append(b, std::string("MSFT    "));  // 11 Stock
  append(b, {'T', ' '});               // 19 Trading State, 20 Reserved
  append(b, std::string("LUDP"));      // 21 Reason (4)
  ASSERT_EQ(b.size(), 25u);
  const auto m = decode_one<StockTradingAction>(b);
  expect_header(m.h, 'H');
  EXPECT_EQ(m.stock, sym("MSFT    "));
  EXPECT_EQ(m.trading_state, 'T');
  EXPECT_EQ(m.reserved, ' ');
  EXPECT_EQ(std::string(m.reason.begin(), m.reason.end()), "LUDP");
}

TEST(Golden, RegShoRestriction) {
  Bytes b = header('Y');
  append(b, std::string("ZVZZT   "));  // 11 Stock
  append(b, {'1'});                    // 19 Reg SHO Action
  ASSERT_EQ(b.size(), 20u);
  const auto m = decode_one<RegShoRestriction>(b);
  expect_header(m.h, 'Y');
  EXPECT_EQ(m.stock, sym("ZVZZT   "));
  EXPECT_EQ(m.reg_sho_action, '1');
}

TEST(Golden, MarketParticipantPosition) {
  Bytes b = header('L');
  append(b, std::string("NITE"));      // 11 MPID (4)
  append(b, std::string("QQQ     "));  // 15 Stock
  append(b,
         {'Y', 'N', 'A'});  // 23 Primary Market Maker, 24 Market Maker Mode, 25 Participant State
  ASSERT_EQ(b.size(), 26u);
  const auto m = decode_one<MarketParticipantPosition>(b);
  expect_header(m.h, 'L');
  EXPECT_EQ(std::string(m.mpid.begin(), m.mpid.end()), "NITE");
  EXPECT_EQ(m.stock, sym("QQQ     "));
  EXPECT_EQ(m.primary_market_maker, 'Y');
  EXPECT_EQ(m.market_maker_mode, 'N');
  EXPECT_EQ(m.market_participant_state, 'A');
}

TEST(Golden, MwcbDeclineLevel) {
  Bytes b = header('V');
  append(b, {0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05});  // 11 Level 1, Price (8)
  append(b, {0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01});  // 19 Level 2
  append(b, {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE});  // 27 Level 3
  ASSERT_EQ(b.size(), 35u);
  const auto m = decode_one<MwcbDeclineLevel>(b);
  expect_header(m.h, 'V');
  EXPECT_EQ(m.level1, 0x0000000102030405u);
  EXPECT_EQ(m.level2, 0x1000000000000001u);
  EXPECT_EQ(m.level3, 0xFFFFFFFFFFFFFFFEu);
}

TEST(Golden, MwcbStatus) {
  Bytes b = header('W');
  append(b, {'2'});  // 11 Breached Level
  ASSERT_EQ(b.size(), 12u);
  const auto m = decode_one<MwcbStatus>(b);
  expect_header(m.h, 'W');
  EXPECT_EQ(m.breached_level, '2');
}

TEST(Golden, IpoQuotingPeriodUpdate) {
  Bytes b = header('K');
  append(b, std::string("NEWCO   "));   // 11 Stock
  append(b, {0x00, 0x00, 0x8C, 0xA0});  // 19 IPO Quotation Release Time = 36,000 s
  append(b, {'A'});                     // 23 IPO Quotation Release Qualifier
  append(b, {0x00, 0x02, 0x49, 0xF0});  // 24 IPO Price = 150,000 (15.0000)
  ASSERT_EQ(b.size(), 28u);
  const auto m = decode_one<IpoQuotingPeriodUpdate>(b);
  expect_header(m.h, 'K');
  EXPECT_EQ(m.stock, sym("NEWCO   "));
  EXPECT_EQ(m.release_time, 36000u);
  EXPECT_EQ(m.release_qualifier, 'A');
  EXPECT_EQ(m.ipo_price, 150000u);
}

TEST(Golden, LuldAuctionCollar) {
  Bytes b = header('J');
  append(b, std::string("TSLA    "));   // 11 Stock
  append(b, {0x00, 0x00, 0x00, 0x01});  // 19 Auction Collar Reference Price
  append(b, {0x00, 0x00, 0x01, 0x00});  // 23 Upper Auction Collar Price
  append(b, {0x00, 0x01, 0x00, 0x00});  // 27 Lower Auction Collar Price
  append(b, {0x01, 0x00, 0x00, 0x00});  // 31 Auction Collar Extension
  ASSERT_EQ(b.size(), 35u);
  const auto m = decode_one<LuldAuctionCollar>(b);
  expect_header(m.h, 'J');
  EXPECT_EQ(m.stock, sym("TSLA    "));
  EXPECT_EQ(m.reference_price, 1u);
  EXPECT_EQ(m.upper_price, 0x100u);
  EXPECT_EQ(m.lower_price, 0x10000u);
  EXPECT_EQ(m.extension, 0x1000000u);
}

TEST(Golden, OperationalHalt) {
  Bytes b = header('h');
  append(b, std::string("IBM     "));  // 11 Stock
  append(b, {'B', 'H'});               // 19 Market Code, 20 Operational Halt Action
  ASSERT_EQ(b.size(), 21u);
  const auto m = decode_one<OperationalHalt>(b);
  expect_header(m.h, 'h');
  EXPECT_EQ(m.stock, sym("IBM     "));
  EXPECT_EQ(m.market_code, 'B');
  EXPECT_EQ(m.action, 'H');
}

TEST(Golden, AddOrder) {
  Bytes b = header('A');
  append(b, {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08});  // 11 Order Reference Number
  append(b, {'S'});                                             // 19 Buy/Sell Indicator
  append(b, {0x00, 0x00, 0x01, 0x2C});                          // 20 Shares = 300
  append(b, std::string("AAPL    "));                           // 24 Stock
  append(b, {0x77, 0x35, 0x94, 0x00});  // 32 Price = 0x77359400, the maximum 200,000.0000
  ASSERT_EQ(b.size(), 36u);
  const auto m = decode_one<AddOrder>(b);
  expect_header(m.h, 'A');
  EXPECT_EQ(m.ref, 0x0102030405060708u);
  EXPECT_EQ(m.side, 'S');
  EXPECT_EQ(m.shares, 300u);
  EXPECT_EQ(m.stock, sym("AAPL    "));
  EXPECT_EQ(m.price, 2'000'000'000u);
}

TEST(Golden, AddOrderMpid) {
  Bytes b = header('F');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09});  // 11 Order Reference Number
  append(b, {'B'});                                             // 19 Buy/Sell Indicator
  append(b, {0xFF, 0xFF, 0xFF, 0xFF});                          // 20 Shares = 4,294,967,295
  append(b, std::string("AAPL    "));                           // 24 Stock
  append(b, {0x00, 0x16, 0xE3, 0x60});                          // 32 Price = 1,500,000 (150.0000)
  append(b, std::string("GSCO"));                               // 36 Attribution (4)
  ASSERT_EQ(b.size(), 40u);
  const auto m = decode_one<AddOrderMpid>(b);
  expect_header(m.h, 'F');
  EXPECT_EQ(m.ref, 9u);
  EXPECT_EQ(m.side, 'B');
  EXPECT_EQ(m.shares, 4'294'967'295u);
  EXPECT_EQ(m.stock, sym("AAPL    "));
  EXPECT_EQ(m.price, 1'500'000u);
  EXPECT_EQ(std::string(m.attribution.begin(), m.attribution.end()), "GSCO");
}

TEST(Golden, OrderExecuted) {
  Bytes b = header('E');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09});  // 11 Order Reference Number
  append(b, {0x00, 0x00, 0x00, 0x64});                          // 19 Executed Shares = 100
  append(b, {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01});  // 23 Match Number
  ASSERT_EQ(b.size(), 31u);
  const auto m = decode_one<OrderExecuted>(b);
  expect_header(m.h, 'E');
  EXPECT_EQ(m.ref, 9u);
  EXPECT_EQ(m.shares, 100u);
  EXPECT_EQ(m.match, 0x8000000000000001u);
}

TEST(Golden, OrderExecutedWithPrice) {
  Bytes b = header('C');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09});  // 11 Order Reference Number
  append(b, {0x00, 0x00, 0x00, 0x32});                          // 19 Executed Shares = 50
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02});  // 23 Match Number
  append(b, {'N'});                                             // 31 Printable
  append(b, {0x00, 0x16, 0xE3, 0x61});                          // 32 Execution Price = 1,500,001
  ASSERT_EQ(b.size(), 36u);
  const auto m = decode_one<OrderExecutedWithPrice>(b);
  expect_header(m.h, 'C');
  EXPECT_EQ(m.ref, 9u);
  EXPECT_EQ(m.shares, 50u);
  EXPECT_EQ(m.match, 2u);
  EXPECT_EQ(m.printable, 'N');
  EXPECT_EQ(m.price, 1'500'001u);
}

TEST(Golden, OrderCancel) {
  Bytes b = header('X');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09});  // 11 Order Reference Number
  append(b, {0x00, 0x00, 0x00, 0x0A});                          // 19 Cancelled Shares = 10
  ASSERT_EQ(b.size(), 23u);
  const auto m = decode_one<OrderCancel>(b);
  expect_header(m.h, 'X');
  EXPECT_EQ(m.ref, 9u);
  EXPECT_EQ(m.shares, 10u);
}

TEST(Golden, OrderDelete) {
  Bytes b = header('D');
  append(b, {0xFF, 0xEE, 0xDD, 0xCC, 0xBB, 0xAA, 0x99, 0x88});  // 11 Order Reference Number
  ASSERT_EQ(b.size(), 19u);
  const auto m = decode_one<OrderDelete>(b);
  expect_header(m.h, 'D');
  EXPECT_EQ(m.ref, 0xFFEEDDCCBBAA9988u);
}

TEST(Golden, OrderReplace) {
  Bytes b = header('U');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09});  // 11 Original Order Reference
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A});  // 19 New Order Reference
  append(b, {0x00, 0x00, 0x00, 0xC8});                          // 27 Shares = 200
  append(b, {0x00, 0x16, 0xDF, 0x78});                          // 31 Price = 1,499,000
  ASSERT_EQ(b.size(), 35u);
  const auto m = decode_one<OrderReplace>(b);
  expect_header(m.h, 'U');
  EXPECT_EQ(m.old_ref, 9u);
  EXPECT_EQ(m.new_ref, 10u);
  EXPECT_EQ(m.shares, 200u);
  EXPECT_EQ(m.price, 1'499'000u);
}

TEST(Golden, Trade) {
  Bytes b = header('P');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});  // 11 Order Reference Number
  append(b, {'B'});                                             // 19 Buy/Sell Indicator
  append(b, {0x00, 0x00, 0x03, 0xE8});                          // 20 Shares = 1,000
  append(b, std::string("SPY     "));                           // 24 Stock
  append(b, {0x00, 0x30, 0xD4, 0x00});                          // 32 Price = 3,200,000
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03});  // 36 Match Number
  ASSERT_EQ(b.size(), 44u);
  const auto m = decode_one<Trade>(b);
  expect_header(m.h, 'P');
  EXPECT_EQ(m.ref, 0u);
  EXPECT_EQ(m.side, 'B');
  EXPECT_EQ(m.shares, 1000u);
  EXPECT_EQ(m.stock, sym("SPY     "));
  EXPECT_EQ(m.price, 3'200'000u);
  EXPECT_EQ(m.match, 3u);
}

TEST(Golden, CrossTrade) {
  Bytes b = header('Q');
  append(b, {0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00});  // 11 Shares (8) = 2^32
  append(b, std::string("SPY     "));                           // 19 Stock
  append(b, {0x00, 0x30, 0xD4, 0x01});                          // 27 Cross Price
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04});  // 31 Match Number
  append(b, {'O'});                                             // 39 Cross Type
  ASSERT_EQ(b.size(), 40u);
  const auto m = decode_one<CrossTrade>(b);
  expect_header(m.h, 'Q');
  EXPECT_EQ(m.shares, 0x100000000u);
  EXPECT_EQ(m.stock, sym("SPY     "));
  EXPECT_EQ(m.price, 3'200'001u);
  EXPECT_EQ(m.match, 4u);
  EXPECT_EQ(m.cross_type, 'O');
}

TEST(Golden, BrokenTrade) {
  Bytes b = header('B');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04});  // 11 Match Number
  ASSERT_EQ(b.size(), 19u);
  const auto m = decode_one<BrokenTrade>(b);
  expect_header(m.h, 'B');
  EXPECT_EQ(m.match, 4u);
}

TEST(Golden, Noii) {
  Bytes b = header('I');
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x86, 0xA0});  // 11 Paired Shares = 100,000
  append(b, {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x13, 0x88});  // 19 Imbalance Shares = 5,000
  append(b, {'B'});                                             // 27 Imbalance Direction
  append(b, std::string("AAPL    "));                           // 28 Stock
  append(b, {0x00, 0x00, 0x00, 0x01});                          // 36 Far Price
  append(b, {0x00, 0x00, 0x00, 0x02});                          // 40 Near Price
  append(b, {0x00, 0x00, 0x00, 0x03});                          // 44 Current Reference Price
  append(b, {'C', 'L'});  // 48 Cross Type, 49 Price Variation Indicator
  ASSERT_EQ(b.size(), 50u);
  const auto m = decode_one<Noii>(b);
  expect_header(m.h, 'I');
  EXPECT_EQ(m.paired_shares, 100'000u);
  EXPECT_EQ(m.imbalance_shares, 5'000u);
  EXPECT_EQ(m.imbalance_direction, 'B');
  EXPECT_EQ(m.stock, sym("AAPL    "));
  EXPECT_EQ(m.far_price, 1u);
  EXPECT_EQ(m.near_price, 2u);
  EXPECT_EQ(m.current_reference_price, 3u);
  EXPECT_EQ(m.cross_type, 'C');
  EXPECT_EQ(m.price_variation_indicator, 'L');
}

TEST(Golden, RetailInterest) {
  Bytes b = header('N');
  append(b, std::string("AAPL    "));  // 11 Stock
  append(b, {'A'});                    // 19 Interest Flag
  ASSERT_EQ(b.size(), 20u);
  const auto m = decode_one<RetailInterest>(b);
  expect_header(m.h, 'N');
  EXPECT_EQ(m.stock, sym("AAPL    "));
  EXPECT_EQ(m.interest_flag, 'A');
}

// The values the revisions of 2022-01-07 and 2023-04-28 added: Cross Type A (extended trading
// close) and Imbalance Direction P (insufficient orders to calculate). Nothing checks these
// fields, so both pass as bytes.
TEST(Golden, NoiiWithTheValuesAddedSince2018) {
  Bytes b = header('I');
  append(b, {0, 0, 0, 0, 0, 0, 0, 0});              // 11 Paired Shares
  append(b, {0, 0, 0, 0, 0, 0, 0, 0});              // 19 Imbalance Shares
  append(b, {'P'});                                 // 27 Imbalance Direction
  append(b, std::string("AAPL    "));               // 28 Stock
  append(b, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});  // 36 Far, 40 Near, 44 Current Reference Price
  append(b, {'A', ' '});                            // 48 Cross Type, 49 Price Variation Indicator
  ASSERT_EQ(b.size(), 50u);
  const auto m = decode_one<Noii>(b);
  EXPECT_EQ(m.imbalance_direction, 'P');
  EXPECT_EQ(m.cross_type, 'A');
}

TEST(Golden, DirectListingCapitalRaise) {
  Bytes b = header('O');
  append(b, std::string("ZVZZT   "));   // 11 Stock
  append(b, {'Y'});                     // 19 Open Eligibility Status
  append(b, {0x00, 0x01, 0x86, 0xA0});  // 20 Minimum Allowable Price = 10.0000
  append(b, {0x00, 0x03, 0x0D, 0x40});  // 24 Maximum Allowable Price = 20.0000
  append(b, {0x00, 0x02, 0x49, 0xF0});  // 28 Near Execution Price = 15.0000
  append(b, {0x00, 0x00, 0x21, 0x8D, 0x8C, 0x5F, 0x1E, 0x00});  // 32 Near Execution Time
  append(b, {0x00, 0x02, 0x22, 0xE0});  // 40 Lower Price Range Collar = 14.0000
  append(b, {0x00, 0x02, 0x71, 0x00});  // 44 Upper Price Range Collar = 16.0000
  ASSERT_EQ(b.size(), 48u);
  const auto m = decode_one<DirectListingCapitalRaise>(b);
  expect_header(m.h, 'O');
  EXPECT_EQ(m.stock, sym("ZVZZT   "));
  EXPECT_EQ(m.open_eligibility_status, 'Y');
  EXPECT_EQ(m.minimum_allowable_price, 100'000u);
  EXPECT_EQ(m.maximum_allowable_price, 200'000u);
  EXPECT_EQ(m.near_execution_price, 150'000u);
  EXPECT_EQ(m.near_execution_time, 0x0000218D8C5F1E00u) << "Near Execution Time";
  EXPECT_EQ(m.lower_price_range_collar, 140'000u);
  EXPECT_EQ(m.upper_price_range_collar, 160'000u);
}

TEST(LengthTable, HasExactlyTheTypesOfSpecSection4) {
  const std::vector<std::pair<char, int>> spec = {
      {'S', 12}, {'R', 39}, {'H', 25}, {'Y', 20}, {'L', 26}, {'V', 35}, {'W', 12}, {'K', 28},
      {'J', 35}, {'h', 21}, {'A', 36}, {'F', 40}, {'E', 31}, {'C', 36}, {'X', 23}, {'D', 19},
      {'U', 35}, {'P', 44}, {'Q', 40}, {'B', 19}, {'I', 50}, {'N', 20}, {'O', 48}};
  std::array<int, 256> expected{};
  for (const auto& [t, len] : spec) expected[static_cast<unsigned char>(t)] = len;
  for (int t = 0; t < 256; ++t)
    EXPECT_EQ(kMessageLength[static_cast<std::size_t>(t)], expected[static_cast<std::size_t>(t)])
        << t;
}

// A field read past the end of its message does not compile: each decoder's offsets are checked
// against its message's length.
template <std::size_t Off, class T, std::size_t N>
concept ReadsBe = requires(MessageBytes<N> b) { be_at<Off, T>(b); };
template <std::size_t Off, std::size_t N>
concept ReadsChar = requires(MessageBytes<N> b) { char_at<Off>(b); };
template <std::size_t Off, std::size_t N>
concept ReadsSymbol = requires(MessageBytes<N> b) { symbol_at<Off>(b); };
template <std::size_t Off, std::size_t N>
concept ReadsBe48 = requires(MessageBytes<N> b) { be48_at<Off>(b); };
template <std::size_t N>
concept ReadsHeader = requires(MessageBytes<N> b) { decode_header(b); };
static_assert(ReadsBe<4, std::uint64_t, 12> && !ReadsBe<5, std::uint64_t, 12>);
static_assert(ReadsChar<11, 12> && !ReadsChar<12, 12>);
static_assert(ReadsSymbol<11, 19> && !ReadsSymbol<12, 19>);
static_assert(ReadsBe48<10, 16> && !ReadsBe48<11, 16>);
static_assert(ReadsHeader<11> && !ReadsHeader<10>);
static_assert(std::is_same_v<decltype(&AddOrder::decode), AddOrder (*)(MessageBytes<36>) noexcept>);

TEST(Dispatch, RejectsUnknownTypeAndWrongLength) {
  Bytes unknown = header('Z');  // a type of no revision
  unknown.resize(48);
  try {
    dispatch(unknown, 1234, [](const auto&) {});
    FAIL() << "accepted an unknown type";
  } catch (const FrameError& e) {
    EXPECT_EQ(e.offset, 1234u);
    EXPECT_EQ(e.type, 'Z');
    EXPECT_EQ(e.expected, 0u);
    EXPECT_EQ(e.actual, 48u);
  }
  Bytes dlcr = header('O');
  dlcr.resize(47);  // one byte short
  try {
    dispatch(dlcr, 5, [](const auto&) {});
    FAIL() << "accepted a short Direct Listing with Capital Raise";
  } catch (const FrameError& e) {
    EXPECT_EQ(e.type, 'O');
    EXPECT_EQ(e.expected, 48u);
    EXPECT_EQ(e.actual, 47u);
  }
  Bytes add = header('A');
  add.resize(35);  // one byte short
  try {
    dispatch(add, 99, [](const auto&) {});
    FAIL() << "accepted a short Add Order";
  } catch (const FrameError& e) {
    EXPECT_EQ(e.offset, 99u);
    EXPECT_EQ(e.type, 'A');
    EXPECT_EQ(e.expected, 36u);
    EXPECT_EQ(e.actual, 35u);
  }
}

// An empty payload is rejected before its first byte is read: the byte after it here is an Add
// Order's type, and under AddressSanitizer a read of the zero-length block fails the test.
TEST(Dispatch, RejectsAnEmptyPayloadWithoutReadingIt) {
  const Bytes add = header('A');
  const auto none = std::make_unique<std::uint8_t[]>(0);
  for (const std::uint8_t* p : {add.data(), static_cast<const std::uint8_t*>(none.get())}) {
    try {
      dispatch(Payload(p, 0), 7, [](const auto&) {});
      FAIL() << "accepted an empty payload";
    } catch (const FrameError& e) {
      EXPECT_EQ(e.offset, 7u);
      EXPECT_EQ(e.type, 0);
      EXPECT_EQ(e.expected, 0u);
      EXPECT_EQ(e.actual, 0u);
    }
  }
}

// fuzz/itch.dict gives libFuzzer every type behind its length: each entry is two length bytes
// and the type byte, written as \xHH escapes or plain characters.
TEST(FuzzDictionary, HasEveryTypeWithItsLength) {
  std::ifstream f(ITCHL3_FUZZ_DICT);
  ASSERT_TRUE(f) << ITCHL3_FUZZ_DICT;
  std::vector<Bytes> entries;
  for (std::string line; std::getline(f, line);) {
    const std::size_t open = line.find('"');
    if (line.empty() || line[0] == '#' || open == std::string::npos) continue;
    Bytes value;
    for (std::size_t i = open + 1; i < line.size() && line[i] != '"'; ++i) {
      if (line[i] == '\\' && i + 3 < line.size() && line[i + 1] == 'x') {
        value.push_back(static_cast<std::uint8_t>(std::stoul(line.substr(i + 2, 2), nullptr, 16)));
        i += 3;
      } else {
        value.push_back(static_cast<std::uint8_t>(line[i]));
      }
    }
    entries.push_back(value);
  }
  for (const char type : kMessageTypes) {
    const std::size_t len = kMessageLength[static_cast<unsigned char>(type)];
    const Bytes want = {static_cast<std::uint8_t>(len >> 8), static_cast<std::uint8_t>(len & 0xFF),
                        static_cast<std::uint8_t>(type)};
    EXPECT_NE(std::find(entries.begin(), entries.end(), want), entries.end())
        << "no entry for type " << type << " with length " << len;
  }
}

}  // namespace
