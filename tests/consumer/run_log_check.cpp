// Checks that the run logs of the itchl3 executable lie in itchl3's own tree, not the consumer's.
#include <cstdio>
#include <string>
#include <utility>

#include "itchl3/app.hpp"

int main() {
  const itchl3::AppContext ctx = itchl3::default_context();
  const std::string dir = std::string(ITCHL3_DIR) + "/bench-results/";
  int status = 0;
  for (const auto& [log, expected] :
       {std::pair{ctx.run_log, dir + "final/runs.jsonl"},
        std::pair{ctx.held_out_run_log, dir + "held-out/runs.jsonl"}}) {
    if (log != expected) {
      std::fprintf(stderr, "run log %s, expected %s\n", log.c_str(), expected.c_str());
      status = 1;
    }
  }
  return status;
}
