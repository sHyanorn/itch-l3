#pragma once

// The guard and the run log of PROTOCOL.md sections 1.4 and 1.5.

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "itchl3/build_info.hpp"
#include "itchl3/sha256.hpp"

namespace itchl3 {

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

// The held-out day of v2, 2020-01-30: never decompressed or decoded before the tag protocol-v2
// (PROTOCOL.md version 2, section 1.4). A file is one of them if its name or its fingerprint
// matches: sizes as emi.nasdaq.com lists them, first-MiB hashes computed when they were downloaded.
// The initialisers stay on one line each because tools/test_tools.py and scripts/martinobdl.sh
// read them from this file.
struct HeldOutFile {
  std::string name;
  FileFingerprint fingerprint;
};
// clang-format off
inline const std::vector<HeldOutFile> kHeldOutFiles{
    {"01302020.NASDAQ_ITCH50.gz", {5'597'158'940, "dc548ebe9347db57ebebb91d4f511905bd296e194e7860d572aa7c788b6ab1b9"}},
    {"20200130.BX_ITCH_50.gz", {721'906'618, "49cd0a8feceb3591b4682d2ad623977092ee2f20cf331d0be95fab1edc665078"}}};
// clang-format on

// The held-out day of v3, 2025-11-28: never decompressed or decoded before the tag protocol-v3
// (PROTOCOL.md version 3, section 1.4). The file is known by its name and by its size as
// emi.nasdaq.com lists it; it has no first-MiB hash, because the tag comes before its download.
// The initialiser stays on one line, as above.
// clang-format off
inline const std::vector<HeldOutFile> kHeldOutV3Files{
    {"S112825-v50.txt.gz", {4'735'308'661, std::nullopt}}};
// clang-format on

// The evaluation days of v4: the final file of v1 and the held-out file of v3. The all-symbol
// comparison reads neither before the tag protocol-v4 (PROTOCOL.md version 4, section 1.2). The
// final file is known as kFinalFile is, the file of 2025-11-28 as in kHeldOutV3Files.
// clang-format off
inline const std::vector<HeldOutFile> kEvaluationV4Files{
    {"12302019.NASDAQ_ITCH50.gz", kFinalFile},
    {"S112825-v50.txt.gz", {4'735'308'661, std::nullopt}}};
// clang-format on

// The decompressed stream of each gzip file above, which itchl3 also reads as a plain file (D040),
// so that a decompressed copy is guarded as its gzip file is. Each is listed under its gzip file's
// name, with the stream's size from the reports of `itchl3 check` and the SHA-256 of its first MiB,
// computed on 2026-12-19 from the first 4 MiB of the gzip file at its address in DATA.md, whose own
// first MiB had the SHA-256 that DATA.md gives. The initialisers stay on one line each, as above.
// clang-format off
inline const std::vector<HeldOutFile> kDecompressedDays{
    {"12302019.NASDAQ_ITCH50.gz", {8'251'407'909, "511b73ff4474e2289184fd5d5e7b5a2226f308dd907b51a612a3bffe16c356a3"}},
    {"01302020.NASDAQ_ITCH50.gz", {12'952'050'754, "1a13ebacbcb8f316f9a433f831cde0bb702019455d4cd798097a81330b767ae6"}},
    {"20200130.BX_ITCH_50.gz", {1'580'822'891, "e46ee8a6fa87834da2a6ae77e43a415eb77f53904ad39cb200462a2b3be078a0"}},
    {"S112825-v50.txt.gz", {11'269'366'583, "d6653bb7c84fdf7a6133954ae61d1489e3ee172931e1929aa60bdb361f3fbc0a"}}};
// clang-format on

// The guarded days above that have been read of record, by a clean build that contains the tag
// guarding each, with every run in that day's run log: all of them. itchl3 reads such a day from
// any other build too, marks the report "of_record": false and logs nothing (D045); it still
// refuses a day not listed here.
inline const std::vector<std::string> kReadOfRecord{"12302019.NASDAQ_ITCH50.gz",
                                                    "01302020.NASDAQ_ITCH50.gz",
                                                    "20200130.BX_ITCH_50.gz", "S112825-v50.txt.gz"};

// Whether path is a decompressed copy of the gzip file named gz_name: its fingerprint in
// kDecompressedDays matches.
bool is_decompressed_copy(const std::string& path, const std::string& gz_name);

// Whether path is one of files: its name or its fingerprint matches, or it is a decompressed copy
// of one, known by the gzip file's name without ".gz" or by is_decompressed_copy.
bool is_held_out(const std::string& path, const std::vector<HeldOutFile>& files);

class GuardRefusal : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Returns whether path is the final file or a decompressed copy of it. Throws GuardRefusal, before
// any of the file is decompressed or decoded, if it is and the build lacks the tag protocol-freeze
// or came from a dirty tree, or if it is a held-out file of v2 and the build lacks the tag
// protocol-v2 or came from a dirty tree, or if it is a held-out file of v3 and the build lacks the
// tag protocol-v3 or came from a dirty tree. A path that is not a regular file, such as a pipe,
// cannot be checked without being read: it returns false for a clean build that contains every
// protocol tag, freeze and v2 to v4, and throws GuardRefusal for any other build (D041).
bool enforce_guard(const std::string& path, const FileFingerprint& final_file,
                   const BuildInfo& build, const std::vector<HeldOutFile>& held_out = kHeldOutFiles,
                   const std::vector<HeldOutFile>& held_out_v3 = kHeldOutV3Files);

// Returns whether path is an evaluation day of v4. Throws GuardRefusal, before any of the file is
// decompressed, if it is and the build lacks the tag protocol-v4 or came from a dirty tree.
bool enforce_v4_guard(const std::string& path, const BuildInfo& build,
                      const std::vector<HeldOutFile>& days = kEvaluationV4Files);

std::string utc_now();

// Appends a start line when constructed and an end line from finish() to the run log, a JSON-lines
// file. A run that never finishes leaves its start line without an end line.
class RunLog {
 public:
  RunLog(std::string log_path, const BuildInfo& build, const std::vector<std::string>& command);
  // Records the end time, the exit status and the SHA-256 of every output file.
  void finish(int exit_status, const std::vector<std::string>& outputs);

 private:
  void append(const std::string& line);
  std::string path_;
  std::string commit_;
  std::string start_;
};

}  // namespace itchl3
