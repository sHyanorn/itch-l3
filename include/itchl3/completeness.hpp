#pragma once

// Checks C1 to C6 of PROTOCOL.md section 3 and the counts that `itchl3 check` reports.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "itchl3/messages.hpp"

namespace itchl3 {

inline constexpr std::size_t kLocates = 65536;

// Position of a type in kMessageTypes; 22 for a type outside the table.
inline constexpr std::array<std::uint8_t, 256> kTypeIndex = [] {
  std::array<std::uint8_t, 256> t{};
  t.fill(static_cast<std::uint8_t>(kMessageTypes.size()));
  for (std::size_t i = 0; i < kMessageTypes.size(); ++i) {
    t[static_cast<unsigned char>(kMessageTypes[i])] = static_cast<std::uint8_t>(i);
  }
  return t;
}();

inline constexpr bool is_book_message(char type) noexcept {
  return type == 'A' || type == 'F' || type == 'E' || type == 'C' || type == 'X' || type == 'D' ||
         type == 'U';
}

class Completeness {
 public:
  Completeness();

  // Back to the state of a new instance, except the per-locate message counts, which only
  // accumulate (clearing them costs about 7 MB of writes); for the fuzz target.
  void reset();

  // Takes every frame in stream order. Throws FrameError on a frame that breaks C1.
  void on_frame(std::uint64_t offset, const std::uint8_t* payload, std::size_t len);

  // A decoded message; called by on_frame, exposed so a handler can share one dispatch.
  void on_message(const Header& h, const std::uint8_t* payload);

  // Results, valid once the whole stream was read.
  bool c3_met() const;
  bool c4_end_frame() const noexcept { return last_frame_was_end_; }
  bool c5_met() const noexcept { return c5_violations == 0; }

  std::uint64_t messages = 0;
  std::uint64_t end_frames = 0;
  std::uint64_t frames_after_end = 0;  // frames of any kind that follow an end frame
  std::array<std::uint64_t, 22> by_type{};
  std::vector<std::array<std::uint32_t, 22>> by_locate;  // kLocates entries
  std::vector<std::uint64_t> book_messages;              // by locate: A, F, E, C, X, D, U
  std::vector<Symbol> symbols;                           // from Stock Directory, by locate
  std::vector<std::uint8_t> announced;                   // by locate: 1 once announced
  std::string events;                                    // the System Event codes, in order
  char first_type = 0, first_event = 0, last_type = 0, last_event = 0;
  std::uint64_t c5_violations = 0;
  std::uint64_t c5_first_offset = 0;
  std::uint64_t c6_decreases = 0;

 private:
  bool last_frame_was_end_ = false;
  std::uint64_t last_timestamp_ = 0;
  std::uint64_t offset_ = 0;
};

}  // namespace itchl3
