#include "itchl3/completeness.hpp"

#include <algorithm>

namespace itchl3 {

Completeness::Completeness()
    : by_locate(kLocates), book_messages(kLocates), symbols(kLocates), announced(kLocates) {}

void Completeness::reset() {
  messages = end_frames = frames_after_end = 0;
  by_type.fill(0);
  std::fill(announced.begin(), announced.end(), std::uint8_t{0});
  events.clear();
  first_type = first_event = last_type = last_event = 0;
  c5_violations = c5_first_offset = c6_decreases = 0;
  last_frame_was_end_ = false;
  last_timestamp_ = 0;
  offset_ = 0;
}

void Completeness::count(std::uint64_t offset, const Header& h, char event, const Symbol* symbol) {
  offset_ = offset;
  const auto type = static_cast<unsigned char>(h.type);
  const std::size_t t = kTypeIndex[type];
  ++messages;
  ++by_type[t];
  ++by_locate[h.locate][t];
  if (is_book_message(h.type)) ++book_messages[h.locate];

  if (symbol != nullptr) {
    announced[h.locate] = 1;
    symbols[h.locate] = *symbol;
  }
  if (h.locate != 0 && announced[h.locate] == 0) {
    if (c5_violations == 0) c5_first_offset = offset_;
    ++c5_violations;
  }
  if (messages > 1 && h.timestamp < last_timestamp_) ++c6_decreases;
  last_timestamp_ = h.timestamp;

  if (event != 0) events += event;
  if (messages == 1) {
    first_type = h.type;
    first_event = event;
  }
  last_type = h.type;
  last_event = event;
}

bool Completeness::c3_met() const {
  if (first_type != 'S' || first_event != 'O' || last_type != 'S' || last_event != 'C')
    return false;
  std::string daily;
  for (const char c : events) {
    if (c == 'O' || c == 'S' || c == 'Q' || c == 'M' || c == 'E' || c == 'C') daily += c;
  }
  return daily == "OSQMEC";
}

}  // namespace itchl3
