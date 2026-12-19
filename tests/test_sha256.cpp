#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

#include "itchl3/sha256.hpp"
#include "synth.hpp"

namespace {

using itchl3::sha256_file;
using itchl3::test::Bytes;
using itchl3::test::TempFile;

TempFile file_of(const std::string& s) { return TempFile(Bytes(s.begin(), s.end())); }

constexpr const char* kEmpty = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
constexpr const char* kAbc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
constexpr const char* k448 = "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1";
constexpr const char* kMillion = "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";
const std::string k448Text = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

// The examples of FIPS 180-4 (NIST CSRC example values).
TEST(Sha256, MatchesTheFipsExamples) {
  EXPECT_EQ(sha256_file(file_of("").path()), kEmpty);
  EXPECT_EQ(sha256_file(file_of("abc").path()), kAbc);
  EXPECT_EQ(sha256_file(file_of(k448Text).path()), k448);
  EXPECT_EQ(sha256_file(file_of(std::string(1'000'000, 'a')).path()), kMillion);
}

TEST(Sha256, HashesAPrefix) {
  const TempFile f = file_of(k448Text);
  EXPECT_EQ(sha256_file(f.path(), 3), kAbc);
  EXPECT_EQ(sha256_file(f.path(), 0), kEmpty);
  EXPECT_EQ(sha256_file(f.path(), 1'000), k448);  // longer than the file
}

TEST(Sha256, FailsLoudly) {
  EXPECT_THROW(sha256_file("/nonexistent/file"), std::runtime_error);
  // A directory opens, but head and sha256sum fail to read it and exit with a nonzero status.
  const std::string dir = std::filesystem::temp_directory_path().string();
  EXPECT_THROW(sha256_file(dir), std::runtime_error);
  EXPECT_THROW(sha256_file(dir, 3), std::runtime_error);
}

#ifndef _WIN32  // where no program is started (src/windows.cpp)
TEST(Sha256, IgnoresToolsEarlierOnPath) {
  const TempFile f = file_of("abc");
  const char* old = std::getenv("PATH");
  const std::string saved = old != nullptr ? old : "";
  setenv("PATH", "/nonexistent", 1);
  EXPECT_EQ(sha256_file(f.path()), kAbc);
  EXPECT_EQ(sha256_file(f.path(), 3), kAbc);
  setenv("PATH", saved.c_str(), 1);
}
#endif

}  // namespace
