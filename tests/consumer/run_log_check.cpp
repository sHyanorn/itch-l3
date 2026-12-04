// Checks that the run log of the itchl3 executable lies in itchl3's own tree, not the consumer's.
#include <cstdio>
#include <string>

#include "itchl3/app.hpp"

int main() {
  const std::string log = itchl3::default_context().run_log;
  const std::string expected = std::string(ITCHL3_DIR) + "/bench-results/final/runs.jsonl";
  if (log != expected) {
    std::fprintf(stderr, "run log %s, expected %s\n", log.c_str(), expected.c_str());
    return 1;
  }
  return 0;
}
