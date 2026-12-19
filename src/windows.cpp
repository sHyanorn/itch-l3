// What the itchl3 program takes from the system on Windows, in place of src/sha256.cpp,
// src/bench.cpp and src/timer.cpp (CMakeLists.txt, D046): SHA-256 from the system's CNG, and a
// bench that refuses to run.
#define NOMINMAX
#include <windows.h>
// windows.h first: bcrypt.h needs its types.
#include <bcrypt.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

#include "itchl3/bench.hpp"
#include "itchl3/sha256.hpp"

namespace itchl3 {

namespace {

void require(NTSTATUS status, const std::string& path, const char* what) {
  if (!BCRYPT_SUCCESS(status)) {
    throw std::runtime_error("sha256: " + path + ": " + what + " failed with NTSTATUS " +
                             std::to_string(static_cast<unsigned long>(status)));
  }
}

}  // namespace

std::string sha256_file(const std::string& path, std::uint64_t limit) {
  const std::unique_ptr<std::FILE, int (*)(std::FILE*)> file(std::fopen(path.c_str(), "rb"),
                                                             &std::fclose);
  if (!file) throw std::runtime_error("sha256: cannot open " + path);
  BCRYPT_HASH_HANDLE handle = nullptr;
  require(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &handle, nullptr, 0, nullptr, 0, 0), path,
          "BCryptCreateHash");
  const std::unique_ptr<void, NTSTATUS(WINAPI*)(BCRYPT_HASH_HANDLE)> hash(handle,
                                                                          &BCryptDestroyHash);
  std::vector<UCHAR> buf(std::size_t{1} << 20);
  for (std::uint64_t left = limit; left > 0;) {
    const auto want = static_cast<std::size_t>(std::min<std::uint64_t>(left, buf.size()));
    const std::size_t n = std::fread(buf.data(), 1, want, file.get());
    require(BCryptHashData(handle, buf.data(), static_cast<ULONG>(n), 0), path, "BCryptHashData");
    if (n < want) {
      if (std::ferror(file.get()) != 0) throw std::runtime_error("sha256: cannot read " + path);
      break;
    }
    left -= n;
  }
  UCHAR digest[32];
  require(BCryptFinishHash(handle, digest, sizeof digest, 0), path, "BCryptFinishHash");
  std::string hex;
  for (const UCHAR b : digest) {
    hex += "0123456789abcdef"[b >> 4];
    hex += "0123456789abcdef"[b & 15];
  }
  return hex;
}

// The bench times with the time stamp counter and reads Linux's /proc (PROTOCOL.md section 6).
BenchResult run_bench(const std::string&, const BenchOptions&) {
  throw std::runtime_error("bench runs on Linux only (PROTOCOL.md section 6)");
}

std::string bench_report(const BenchResult&, const std::string&) { return {}; }

}  // namespace itchl3
