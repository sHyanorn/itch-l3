#pragma once

// Checks C1 to C6 of PROTOCOL.md section 3 and the counts that `itchl3 check` reports.

#include <array>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "itchl3/messages.hpp"

namespace itchl3 {

class Completeness {
 public:
  Completeness();

  // Back to the state of a new instance, except the per-locate message counts, which only
  // accumulate (clearing them costs about 7 MB of writes); for the fuzz target.
  void reset();

  // Takes every frame in stream order, before it is decoded; returns whether it carries a
  // message, false for an end frame.
  bool on_frame(Payload payload) noexcept {
    if (end_frames > 0) ++frames_after_end;
    last_frame_was_end_ = payload.empty();
    if (last_frame_was_end_) ++end_frames;
    return !last_frame_was_end_;
  }

  // Takes each message once dispatch has checked its length (C1) and decoded it.
  template <class M>
  void on_message(std::uint64_t offset, const M& m) {
    if constexpr (std::is_same_v<M, SystemEvent>) {
      count(offset, m.h, m.event_code, nullptr);
    } else if constexpr (std::is_same_v<M, StockDirectory>) {
      count(offset, m.h, 0, &m.stock);
    } else {
      count(offset, m.h, 0, nullptr);
    }
  }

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
  // event: the System Event code, 0 for other types; symbol: a Stock Directory's, else nullptr.
  void count(std::uint64_t offset, const Header& h, char event, const Symbol* symbol);

  bool last_frame_was_end_ = false;
  std::uint64_t last_timestamp_ = 0;
  std::uint64_t offset_ = 0;
};

}  // namespace itchl3
