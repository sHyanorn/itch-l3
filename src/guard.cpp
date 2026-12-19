#include "itchl3/guard.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>

#include "itchl3/json.hpp"

namespace itchl3 {

namespace {

// Every refusal ends by saying how to get a build that may read the file.
GuardRefusal refusal(const std::string& why) {
  return GuardRefusal(why +
                      ". To read it, build from a clean tree of a full git clone, which has the "
                      "protocol tags; a clone made with --depth 1 or a source archive has none");
}

}  // namespace

bool matches_fingerprint(const std::string& path, const FileFingerprint& fp) {
  // A pipe has no size and would lose the bytes hashed; enforce_guard decides on it.
  if (!std::filesystem::is_regular_file(path)) return false;
  // Either one is enough: a truncated or extended copy keeps the first MiB but not the size.
  if (std::filesystem::file_size(path) == fp.size) return true;
  return fp.first_mib_sha256 && sha256_file(path, std::uint64_t{1} << 20) == *fp.first_mib_sha256;
}

bool is_decompressed_copy(const std::string& path, const std::string& gz_name) {
  return std::any_of(kDecompressedDays.begin(), kDecompressedDays.end(), [&](const HeldOutFile& f) {
    return f.name == gz_name && matches_fingerprint(path, f.fingerprint);
  });
}

bool is_held_out(const std::string& path, const std::vector<HeldOutFile>& files) {
  const std::string name = std::filesystem::path(path).filename().string();
  return std::any_of(files.begin(), files.end(), [&](const HeldOutFile& f) {
    return name == f.name || name + ".gz" == f.name || matches_fingerprint(path, f.fingerprint) ||
           is_decompressed_copy(path, f.name);
  });
}

bool enforce_guard(const std::string& path, const FileFingerprint& final_file,
                   const BuildInfo& build, const std::vector<HeldOutFile>& held_out,
                   const std::vector<HeldOutFile>& held_out_v3) {
  const std::filesystem::file_type type = std::filesystem::status(path).type();
  if (type != std::filesystem::file_type::regular &&
      type != std::filesystem::file_type::not_found) {
    if (build.clean && build.frozen && build.v2_frozen && build.v3_frozen && build.v4_frozen) {
      return false;
    }
    throw refusal(path +
                  " is not a regular file, and a pipe cannot be checked against the guarded "
                  "days; this build (commit " +
                  build.commit +
                  (build.clean ? ", clean tree, lacks a protocol tag" : ", dirty tree") +
                  ") may not read one; pass the file itself (PROTOCOL.md 1.4)");
  }
  if (is_held_out(path, held_out_v3) && !(build.v3_frozen && build.clean)) {
    throw refusal(path + " is the held-out file of 2025-11-28; this build (commit " + build.commit +
                  ", " + (build.clean ? "clean" : "dirty") + " tree, " +
                  (build.v3_frozen ? "contains" : "lacks") +
                  " the tag protocol-v3) may not read it (PROTOCOL.md version 3, 1.4)");
  }
  if (is_held_out(path, held_out) && !(build.v2_frozen && build.clean)) {
    throw refusal(path + " is a held-out file of 2020-01-30; this build (commit " + build.commit +
                  ", " + (build.clean ? "clean" : "dirty") + " tree, " +
                  (build.v2_frozen ? "contains" : "lacks") +
                  " the tag protocol-v2) may not read it (PROTOCOL.md version 2, 1.4)");
  }
  if (!matches_fingerprint(path, final_file) &&
      !is_decompressed_copy(path, "12302019.NASDAQ_ITCH50.gz")) {
    return false;
  }
  if (!build.frozen || !build.clean) {
    throw refusal(path + " is the final file; this build (commit " + build.commit + ", " +
                  (build.clean ? "clean" : "dirty") + " tree, " +
                  (build.frozen ? "contains" : "lacks") +
                  " the tag protocol-freeze) may not read it (PROTOCOL.md 1.4)");
  }
  return true;
}

bool enforce_v4_guard(const std::string& path, const BuildInfo& build,
                      const std::vector<HeldOutFile>& days) {
  if (!is_held_out(path, days)) return false;
  if (!build.v4_frozen || !build.clean) {
    throw refusal(path + " is an evaluation day of version 4; this build (commit " + build.commit +
                  ", " + (build.clean ? "clean" : "dirty") + " tree, " +
                  (build.v4_frozen ? "contains" : "lacks") +
                  " the tag protocol-v4) may not read it (PROTOCOL.md version 4, 1.2)");
  }
  return true;
}

std::string utc_now() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
  gmtime_r(&t, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}

RunLog::RunLog(std::string log_path, const BuildInfo& build,
               const std::vector<std::string>& command)
    : path_(std::move(log_path)), commit_(build.commit), start_(utc_now()) {
  Json j;
  j.begin_object().value("event", "start").value("commit", commit_).value("start_utc", start_);
  j.begin_array("command");
  for (const auto& a : command) j.value("", a);
  j.end_array().end_object();
  append(j.str());
}

void RunLog::finish(int exit_status, const std::vector<std::string>& outputs) {
  Json j;
  j.begin_object().value("event", "end").value("commit", commit_).value("start_utc", start_);
  j.value("end_utc", utc_now()).value("exit_status", static_cast<std::uint64_t>(exit_status));
  j.begin_array("outputs");
  for (const auto& o : outputs) {
    j.begin_object().value("path", o);
    // A failure to hash still leaves an end line, with the reason in place of the digest.
    std::string digest, error;
    try {
      if (std::filesystem::exists(o)) digest = sha256_file(o);
    } catch (const std::exception& e) {
      error = e.what();
    }
    if (digest.empty()) {
      j.null("sha256");
    } else {
      j.value("sha256", digest);
    }
    if (!error.empty()) j.value("sha256_error", error);
    j.end_object();
  }
  j.end_array().end_object();
  append(j.str());
}

void RunLog::append(const std::string& line) {
  const auto dir = std::filesystem::path(path_).parent_path();
  if (!dir.empty()) std::filesystem::create_directories(dir);
  std::FILE* f = std::fopen(path_.c_str(), "ab");
  if (f == nullptr) {
    throw std::runtime_error("cannot open run log " + path_ + ": " + std::strerror(errno));
  }
  const std::string s = line + "\n";
  const bool ok = std::fwrite(s.data(), 1, s.size(), f) == s.size();
  if (std::fclose(f) != 0 || !ok) throw std::runtime_error("cannot write run log " + path_);
}

}  // namespace itchl3
