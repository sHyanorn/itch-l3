#pragma once

#include <string>
#include <vector>

#include "itchl3/bench.hpp"
#include "itchl3/build_info.hpp"
#include "itchl3/guard.hpp"
#include "itchl3/study.hpp"

namespace itchl3 {

// What a run depends on besides its arguments; tests replace the defaults.
struct AppContext {
  BuildInfo build;
  FileFingerprint final_file;
  std::string run_log;  // bench-results/final/runs.jsonl of the source tree
  StudyConfig study{};
  BenchSettings bench{};
  std::vector<HeldOutFile> held_out = kHeldOutFiles;
  std::string held_out_run_log{};  // bench-results/held-out/runs.jsonl of the source tree
  std::vector<HeldOutFile> held_out_v3 = kHeldOutV3Files;
  std::string held_out_v3_run_log{};  // bench-results/held-out-v3/runs.jsonl of the source tree
  std::vector<std::string> read_of_record = kReadOfRecord;  // by the gzip file's name
};

AppContext default_context();

// Runs one command line (args[0] is the command). Exit status, the same for every command (Stop):
// 0 the run read its whole input, with completeness met for check; 1 the input broke a check that
// stops the run (C1, C2), or a symbol given to dump was never announced; 2 usage error; 3 refused,
// or stopped by a value the specification forbids, a full capacity, a broken invariant or another
// failure; 4 check read its whole input and completeness is not met (C3 or C5).
int run_app(const std::vector<std::string>& args, const AppContext& ctx);

}  // namespace itchl3
