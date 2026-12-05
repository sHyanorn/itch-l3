#pragma once

// The harness every comparison driver shares (docs/COMPARE.md section 4): one loader that inflates
// the gzip file into memory before anything is timed, one clock around the implementation's
// processing of the whole buffer, and one record of the run. Written in C++14 so that a driver can
// be compiled with the language standard its implementation publishes.

#include <cstddef>
#include <cstdint>
#include <string>

namespace compare {

// Read from the decompressed bytes by the loader, before the timed part. Only the count is
// written to the run's record: references and prices are market data (DATA.md).
struct FileStats {
  std::uint64_t messages = 0;       // frames of nonzero length
  std::uint64_t by_type[256] = {};  // messages by type byte
  std::uint64_t max_locate = 0;     // stock locate code, over every message
  std::uint64_t max_new_ref = 0;    // reference of A and F, new reference of U
  std::uint64_t max_add_ref = 0;    // reference of A
  std::uint64_t max_new_price = 0;  // price of A, F and U
};

struct Input {
  const unsigned char* data = nullptr;  // the file, decompressed
  std::size_t size = 0;
  FileStats stats;
  std::uint64_t peak = 0;             // --peak: the correctness run's peak of live orders
  std::uint64_t arena_touch_mib = 0;  // --arena-touch
};

// One implementation. setup builds its structures, untimed, and returns an empty string, or the
// capacity of the implementation that the file exceeds, which stops the run before the timed part.
// process gives it the whole buffer, timed, and returns the number of messages it reports.
struct Driver {
  const char* name;
  std::string (*setup)(const Input&);
  std::uint64_t (*process)(const Input&);
};

// Exit status of a run that a capacity stopped before the timed part.
constexpr int kCapacityExit = 4;

// Usage: DRIVER FILE --stream-bytes N --out JSON [--peak N] [--arena-touch MIB]
int run(int argc, char** argv, const Driver& driver);

}  // namespace compare
