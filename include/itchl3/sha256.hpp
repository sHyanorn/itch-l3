#pragma once

// SHA-256 of files, for the guard's fingerprint and the run log (PROTOCOL.md 1.4, 1.5), computed by
// the system's coreutils `sha256sum` (D022), on Windows by its CNG (D046). Any failure stops the
// run with an error.

#include <cstdint>
#include <string>

namespace itchl3 {

// Lowercase hexadecimal SHA-256 of the first `limit` bytes of the file (all of it when it is
// shorter). Runs /usr/bin/sha256sum, preceded by /usr/bin/head -c LIMIT when a limit is given,
// without a shell; on Windows, hashes with BCryptHashData (src/windows.cpp).
// Throws std::runtime_error if a tool is missing, exits with a nonzero status or prints anything
// but a digest.
std::string sha256_file(const std::string& path, std::uint64_t limit = UINT64_MAX);

}  // namespace itchl3
