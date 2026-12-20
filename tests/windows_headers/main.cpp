// A user's program on Windows, built and run by the test windows_headers. The installed headers
// bring no windows.h with them: after all of them this file takes names that windows.h makes
// macros, and calls a GetMessage that get_message.cpp defines without any header (D046).
#include <cstddef>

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

enum class Severity { ERROR };
const int near = 0, far = 1;
int GetMessage();
int with_windows_h_first();  // first.cpp

int main() {
  const itchl3::HugeMemory memory("test memory", std::size_t{1} << 21);
  return Severity::ERROR == Severity{} && near < far && GetMessage() == 2 &&
                 with_windows_h_first() == 1 && memory.size() == std::size_t{2} << 20
             ? 0
             : 1;
}
