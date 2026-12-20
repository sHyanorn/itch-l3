// The user's windows.h before every installed header, without NOMINMAX: the headers compile all
// the same (D046).
#include <windows.h>

#include <string_view>

#include "itchl3/arena.hpp"
#include "itchl3/book.hpp"
#include "itchl3/check.hpp"
#include "itchl3/completeness.hpp"
#include "itchl3/distance.hpp"
#include "itchl3/dump.hpp"
#include "itchl3/endian.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/histogram.hpp"
#include "itchl3/json.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/messages.hpp"
#include "itchl3/orders.hpp"
#include "itchl3/study.hpp"

int with_windows_h_first() {
  return std::string_view(itchl3::to_string(itchl3::Status::kMet)).empty() ? 0 : 1;
}
