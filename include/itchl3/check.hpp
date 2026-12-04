#pragma once

// `itchl3 check`: reads a file once and reports PROTOCOL.md section 3 and the counts of SPEC.md
// section 9.

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "itchl3/completeness.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/study.hpp"

namespace itchl3 {

enum class Status { kMet, kNotMet, kNotRun };
const char* to_string(Status s) noexcept;

struct Ranked {
  std::uint64_t rank;
  std::uint16_t locate;
  std::uint64_t book_messages;
};

// The symbols of R-b (PROTOCOL.md 5.3): those with at least one book message, ranked by their
// number of book messages, ties to the lower locate; ranks 1, 2, 3, 5, 10, 30, 100, 300, 1000 and
// 3000 that are at most N, and rank N if N is below 3000 and not already listed.
struct Ranking {
  std::uint64_t n = 0;
  std::vector<Ranked> compared;
};
Ranking rank_symbols(const std::vector<std::uint64_t>& book_messages);

enum class LevelKind { kMap, kSorted, kArray };
const char* to_string(LevelKind k) noexcept;

struct CheckOptions {
  StudyConfig study;
  LevelKind levels = LevelKind::kSorted;
};

// What the book reports for R-a (PROTOCOL.md 4.5), copied out of the study.
struct BookResult {
  LevelKind levels = LevelKind::kSorted;
  std::array<std::array<std::uint64_t, 4>, 22> a1{};
  std::vector<SymbolRa> ra;
  std::array<std::array<std::uint64_t, 2>, 2> c_counts{};
  std::uint64_t a3_head = 0;
  std::uint64_t peak_live = 0;
  std::uint64_t live_at_end = 0;
  std::uint64_t zero_share_orders = 0;
  std::vector<EventDigest> digests;
};

// What stopped a run before the end of its input, the same for every command. Call it inside a
// catch handler: FrameError breaks C1 and GzipError or TruncatedStream C2, with exit status 1;
// DataError, CapacityError and InvariantError stop the run with status 3. Rethrows anything else.
struct Stop {
  int status;
  int check;  // 1 or 2 for the check broken (C1, C2), 0 for none
  std::string reason;
};
Stop current_stop();

struct CheckResult {
  Completeness completeness;
  BookResult book;
  std::uint64_t input_bytes = 0;
  std::uint64_t stream_bytes = 0;
  std::uint64_t gzip_members = 0;
  Status c1 = Status::kNotRun, c2 = Status::kNotRun, c3 = Status::kNotRun, c5 = Status::kNotRun;
  std::string stop_reason;  // why the run stopped before the end of the file, if it did
  int stop_status = 0;      // the exit status for that reason (Stop)
  Status overall() const noexcept;
  bool completed() const noexcept { return stop_reason.empty(); }
};

CheckResult run_check(const std::string& path, const CheckOptions& options);
std::string check_report(const CheckResult& r, const std::string& path);
std::string trimmed(const Symbol& s);  // the symbol without its padding spaces

class Json;
// The state digests as the array "digests" of {event, digest in 16 hex digits}.
void write_digests(Json& j, const std::vector<EventDigest>& digests);

// One frame through the checks and the study, decoded once: dispatch checks its length (C1) and
// decodes it, then the message goes to the checks, the study, and after(study, checks, message).
template <class S, class After>
void read_frame(Completeness& checks, S& study, std::uint64_t offset, Payload payload,
                After& after) {
  if (!checks.on_frame(payload)) return;  // an end frame
  dispatch(payload, offset, [&](const auto& m) {
    checks.on_message(offset, m);
    study.apply(offset, m);
    after(std::as_const(study), std::as_const(checks), m);
  });
}

namespace detail {

template <template <class> class L, class After>
void read_with(CheckResult& r, const std::string& path, const StudyConfig& config, After& after) {
  auto study = std::make_unique<Study<L>>(config);
  GzipReader gz(path);
  FrameReader<GzipReader> frames(gz);
  try {
    while (frames.fill() > 0) {
      frames.template parse_ahead<kPrefetchAhead>(
          [&](std::uint64_t off, Payload p) { read_frame(r.completeness, *study, off, p, after); },
          [&](Payload p) { study->prefetch(p); });
    }
    if (gz.members() == 0) throw GzipError("no gzip member in the input");
    r.c1 = Status::kMet;
    r.c2 = Status::kMet;
    r.c3 = r.completeness.c3_met() ? Status::kMet : Status::kNotMet;
    r.c5 = r.completeness.c5_met() ? Status::kMet : Status::kNotMet;
  } catch (...) {
    Stop s = current_stop();
    if (s.check == 1) r.c1 = Status::kNotMet;  // C1 stops the run; C2 to C6 are then not run
    if (s.check == 2) r.c2 = Status::kNotMet;
    r.stop_reason = std::move(s.reason);
    r.stop_status = s.status;
  }
  r.input_bytes = gz.compressed_bytes();
  r.stream_bytes = frames.stream_bytes();
  r.gzip_members = gz.members();
  BookResult& b = r.book;
  const RaCounts& counts = study->counts();
  b.a1 = counts.a1;
  b.ra = counts.ra;
  b.c_counts = counts.c_counts;
  b.a3_head = counts.a3_head;
  b.peak_live = study->book().pool().peak();
  b.live_at_end = study->book().pool().live();
  b.zero_share_orders = counts.zero_share_orders;
  b.digests.assign(study->digests.begin(),
                   study->digests.begin() + static_cast<std::ptrdiff_t>(study->digest_count));
}

}  // namespace detail

// Reads the file as run_check does, calling after(study, completeness, message) once each
// message has been applied. The study's type depends on options.levels, so after is generic.
template <class After>
void read_file(CheckResult& r, const std::string& path, const CheckOptions& options,
               After&& after) {
  r.book.levels = options.levels;
  switch (options.levels) {
    case LevelKind::kMap:
      detail::read_with<MapLevels>(r, path, options.study, after);
      break;
    case LevelKind::kSorted:
      detail::read_with<SortedLevels>(r, path, options.study, after);
      break;
    case LevelKind::kArray:
      detail::read_with<ArrayLevels>(r, path, options.study, after);
      break;
  }
}

}  // namespace itchl3
