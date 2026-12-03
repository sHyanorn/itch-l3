#pragma once

// The guard and the run log of PROTOCOL.md sections 1.4 and 1.5.

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "itchbook/build_info.hpp"
#include "itchbook/sha256.hpp"

namespace itchbook {

struct FileFingerprint {
  std::uint64_t size;
  std::optional<std::string> first_mib_sha256;  // hex; unset: only the size identifies the file
};

// The final file, 12302019.NASDAQ_ITCH50.gz: its size and the SHA-256 of its first MiB, computed
// when it was downloaded, before the freeze (PROTOCOL.md 1.3). The initialiser stays on one line
// because tools/test_tools.py and scripts/martinobdl.sh read it from this file.
// clang-format off
inline const FileFingerprint kFinalFile{3'524'013'057, "25cc37f670f9b742e5fe3837845a22272cbb1b983001b0693911196559d02d69"};
// clang-format on

// Whether the file at path is the fingerprinted file: its size matches, or the first-MiB hash is
// set and matches (PROTOCOL.md 1.4). Reads at most its first MiB.
bool matches_fingerprint(const std::string& path, const FileFingerprint& fp);

class GuardRefusal : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Returns whether path is the final file. Throws GuardRefusal, before any of the file is
// decompressed, if it is and the build lacks the tag protocol-freeze or came from a dirty tree.
bool enforce_guard(const std::string& path, const FileFingerprint& final_file,
                   const BuildInfo& build);

std::string utc_now();

// Appends a start line when constructed and an end line from finish() to the run log, a JSON-lines
// file. A run that never finishes leaves its start line without an end line.
class RunLog {
 public:
  RunLog(std::string log_path, const BuildInfo& build, std::vector<std::string> command);
  // Records the end time, the exit status and the SHA-256 of every output file.
  void finish(int exit_status, const std::vector<std::string>& outputs);

 private:
  void append(const std::string& line);
  std::string path_;
  std::string commit_;
  std::string start_;
};

}  // namespace itchbook
