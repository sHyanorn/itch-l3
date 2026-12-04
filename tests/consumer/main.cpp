// Decodes one message through the library and checks that the run log lies in itchl3's own tree.
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

#include "itchl3/app.hpp"
#include "itchl3/messages.hpp"

int main() {
  std::array<std::uint8_t, itchl3::SystemEvent::kLength> m{};
  m[0] = 'S';
  m[11] = 'O';
  char event = 0;
  itchl3::dispatch(m.data(), m.size(), 0, [&](const auto& msg) {
    if constexpr (requires { msg.event_code; }) event = msg.event_code;
  });
  const std::string log = itchl3::default_context().run_log;
  const std::string expected = std::string(ITCHL3_DIR) + "/bench-results/final/runs.jsonl";
  if (event != 'O' || log != expected) {
    std::fprintf(stderr, "event %c, run log %s, expected %s\n", event, log.c_str(),
                 expected.c_str());
    return 1;
  }
  return 0;
}
