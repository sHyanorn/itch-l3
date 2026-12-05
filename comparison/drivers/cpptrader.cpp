// CppTrader's three market managers, each through the program its README times: the source file in
// performance/ is compiled unchanged into this driver, with its main() renamed so that the driver's
// own main() can run, and the driver builds the same objects that main() builds and passes the
// whole buffer to ITCHHandler::Process in one call. CPPTRADER_ENTRY selects the file:
// 1 market_manager.cpp (the library's MarketManager), 2 market_manager_optimized.cpp,
// 3 market_manager_optimized_aggressive.cpp.

#include <cstdint>
#include <memory>
#include <string>

// clang-format off
#define main cpptrader_published_main
#if CPPTRADER_ENTRY == 1
#include "performance/market_manager.cpp"
#elif CPPTRADER_ENTRY == 2
#include "performance/market_manager_optimized.cpp"
#elif CPPTRADER_ENTRY == 3
#include "performance/market_manager_optimized_aggressive.cpp"
#else
#error "CPPTRADER_ENTRY must be 1, 2 or 3"
#endif
#undef main
// clang-format on

#include "harness.hpp"

namespace {

#if CPPTRADER_ENTRY == 1
constexpr const char* kName = "cpptrader-market-manager";
struct Objects {
  MyMarketHandler market_handler;
  MarketManager market{market_handler};
  MyITCHHandler itch_handler{market};
};
#elif CPPTRADER_ENTRY == 2
constexpr const char* kName = "cpptrader-optimized";
struct Objects {
  MarketHandler market_handler;
  MarketManagerOptimized market{market_handler};
  MyITCHHandler itch_handler{market};
};
#else
constexpr const char* kName = "cpptrader-aggressive";
struct Objects {
  MarketManagerOptimized market;
  MyITCHHandler itch_handler{market};
};
#endif

std::unique_ptr<Objects> objects;

std::string setup(const compare::Input& in) {
#if CPPTRADER_ENTRY != 1
  // MarketManagerOptimized sizes its order and order book arrays in its constructor and indexes
  // them by reference and stock locate unchecked (market_manager_optimized.cpp:380-382,
  // market_manager_optimized_aggressive.cpp:210-211).
  if (in.stats.max_new_ref >= 300'000'000) {
    return "an order reference is not below 300,000,000, the size of "
           "MarketManagerOptimized::_orders";
  }
  if (in.stats.max_locate >= 10'000) {
    return "a stock locate code is not below 10,000, the size of "
           "MarketManagerOptimized::_order_books";
  }
#else
  static_cast<void>(in);
#endif
  objects = std::make_unique<Objects>();
  return {};
}

// Process reads the buffer and never writes it; it takes void* only.
std::uint64_t process(const compare::Input& in) {
  objects->itch_handler.Process(const_cast<unsigned char*>(in.data), in.size);
  return objects->itch_handler.messages();
}

}  // namespace

int main(int argc, char** argv) { return compare::run(argc, argv, {kName, setup, process}); }
