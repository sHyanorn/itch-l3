// Tests of the comparator of the all-symbol comparison (PROTOCOL.md version 4, section 2.4): equal
// streams give no disagreement, a change of one share at level 5 is reported at its row and only
// there, and a missing record makes the run invalid.

#include <array>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <vector>

#include "cmp.hpp"

namespace {

int failures = 0;

void expect(bool ok, const char* what, int line) {
  if (!ok) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
    ++failures;
  }
}
#define EXPECT(x) expect((x), #x, __LINE__)

// A book of five levels a side whose values depend on the row, so that rows differ.
diff::Depth book(std::uint64_t row) {
  diff::Depth d;
  d.bids = d.asks = diff::kDepth;
  for (int i = 0; i < diff::kDepth; ++i) {
    d.bid[i] = {1000000 - 100 * static_cast<std::uint64_t>(i),
                100 + row + static_cast<std::uint64_t>(i), 1};
    d.ask[i] = {1000100 + 100 * static_cast<std::uint64_t>(i),
                200 + row + static_cast<std::uint64_t>(i), 1};
  }
  return d;
}

// Rows 0 to n-1 on two locates in turn; frames 2 apart, so that frames are not row numbers.
std::vector<diff::Record> stream(std::uint64_t n,
                                 const std::function<void(std::uint64_t, diff::Depth&)>& change) {
  std::vector<diff::Record> v;
  for (std::uint64_t row = 0; row < n; ++row) {
    diff::Depth d = book(row);
    change(row, d);
    v.push_back({2 * row + 1, diff::depth_hash(d), static_cast<std::uint16_t>(row % 2 + 7), 'A'});
  }
  return v;
}

std::FILE* to_file(const std::vector<diff::Record>& v) {
  std::FILE* f = std::tmpfile();
  unsigned char b[diff::kRecordBytes];
  for (const diff::Record& r : v) {
    diff::encode(r, b);
    std::fwrite(b, 1, sizeof b, f);
  }
  std::rewind(f);
  return f;
}

struct Run {
  diff::Result res;
  std::vector<diff::Row> rows;
};

Run run(const std::array<std::vector<diff::Record>, diff::kStreams>& s) {
  std::array<std::FILE*, diff::kStreams> f{};
  std::vector<diff::StreamReader> readers;
  readers.reserve(diff::kStreams);
  std::array<diff::StreamReader*, diff::kStreams> in{};
  for (int i = 0; i < diff::kStreams; ++i) {
    f[i] = to_file(s[i]);
    readers.emplace_back(f[i]);
    in[i] = &readers.back();
  }
  Run r;
  r.res = diff::compare(in, [&](const diff::Row& row) { r.rows.push_back(row); });
  for (std::FILE* x : f) std::fclose(x);
  return r;
}

const auto same = [](std::uint64_t, diff::Depth&) {};

void identical_streams_give_no_disagreement() {
  const auto a = stream(10000, same);
  Run r = run({a, a, a});
  EXPECT(r.res.invalid.empty());
  EXPECT(r.res.rows == 10000);
  EXPECT(r.res.by_class[diff::kAgree] == 10000);
  EXPECT(r.rows.empty());
  diff::Expect e;
  e.total = 10000;
  e.by_locate = {{7, 5000}, {8, 5000}};
  diff::check_counts(r.res, e);
  EXPECT(r.res.invalid.empty());
}

void one_share_at_level_five_is_reported_at_its_row() {
  for (const bool bid : {true, false}) {
    for (int s = 0; s < diff::kStreams; ++s) {
      std::array<std::vector<diff::Record>, diff::kStreams> v;
      for (int i = 0; i < diff::kStreams; ++i) {
        v[i] = stream(10000, [&](std::uint64_t row, diff::Depth& d) {
          if (i == s && row == 4321) (bid ? d.bid[4] : d.ask[4]).shares += 1;
        });
      }
      Run r = run(v);
      EXPECT(r.res.invalid.empty());
      EXPECT(r.rows.size() == 1);
      if (r.rows.size() != 1) continue;
      EXPECT(r.rows[0].rec.frame == 2 * 4321 + 1);
      EXPECT(r.rows[0].rec.locate == 4321 % 2 + 7);
      EXPECT(r.rows[0].cls == static_cast<diff::Class>(diff::kAlone0 + s));
      EXPECT(r.res.symbols[8].by_class[diff::kAgree] == 4999);
      EXPECT(r.res.symbols[7].by_class[diff::kAgree] == 5000);
    }
  }
}

void a_level_missing_in_one_stream_is_reported() {
  const auto a = stream(100, same);
  const auto b = stream(100, [](std::uint64_t row, diff::Depth& d) {
    if (row == 50) d.asks = 4;
  });
  Run r = run({a, a, b});
  EXPECT(r.rows.size() == 1);
  EXPECT(!r.rows.empty() && r.rows[0].rec.frame == 101 && r.rows[0].cls == diff::kAlone2);
}

void three_different_books_are_all_differ() {
  std::array<std::vector<diff::Record>, diff::kStreams> v;
  for (int i = 0; i < diff::kStreams; ++i) {
    v[i] = stream(10, [&](std::uint64_t row, diff::Depth& d) {
      if (row == 3) d.bid[0].price += static_cast<std::uint64_t>(i);
    });
  }
  Run r = run(v);
  EXPECT(r.rows.size() == 1 && r.rows[0].cls == diff::kAllDiffer);
}

void a_missing_record_makes_the_run_invalid() {
  const auto a = stream(1000, same);
  for (int s = 0; s < diff::kStreams; ++s) {
    for (const std::size_t gone : {std::size_t{0}, std::size_t{500}, std::size_t{999}}) {
      std::array<std::vector<diff::Record>, diff::kStreams> v{a, a, a};
      v[s].erase(v[s].begin() + static_cast<std::ptrdiff_t>(gone));
      Run r = run(v);
      EXPECT(!r.res.invalid.empty());
      EXPECT(!r.res.aligned);
    }
  }
  // The same record missing from all three streams: aligned, but not the count `check` gives.
  std::vector<diff::Record> b = a;
  b.erase(b.begin() + 500);
  Run r = run({b, b, b});
  EXPECT(r.res.invalid.empty());
  diff::Expect e;
  e.total = 1000;
  e.by_locate = {{7, 500}, {8, 500}};
  diff::check_counts(r.res, e);
  EXPECT(!r.res.invalid.empty());
  // The total right but one symbol's rows wrong.
  Run q = run({a, a, a});
  e.by_locate = {{7, 499}, {8, 501}};
  diff::check_counts(q.res, e);
  EXPECT(!q.res.invalid.empty());
}

// The same number of rows in every stream, but one row of one stream names another frame, locate
// or type: the streams are not aligned, whatever the counts.
void a_row_out_of_step_makes_the_run_invalid() {
  const auto a = stream(1000, same);
  for (int s = 0; s < diff::kStreams; ++s) {
    for (int field = 0; field < 3; ++field) {
      std::array<std::vector<diff::Record>, diff::kStreams> v{a, a, a};
      diff::Record& r = v[s][500];
      if (field == 0) r.frame += 1;
      if (field == 1) r.locate = static_cast<std::uint16_t>(r.locate == 7 ? 8 : 7);
      if (field == 2) r.type = 'D';
      Run run1 = run(v);
      EXPECT(!run1.res.invalid.empty());
      EXPECT(!run1.res.aligned);
    }
  }
}

void a_cut_record_makes_the_run_invalid() {
  const auto a = stream(100, same);
  std::array<std::FILE*, diff::kStreams> f{to_file(a), to_file(a), to_file(a)};
  std::fseek(f[1], 0, SEEK_END);
  std::fputc(0, f[1]);
  std::rewind(f[1]);
  std::vector<diff::StreamReader> readers{diff::StreamReader(f[0]), diff::StreamReader(f[1]),
                                          diff::StreamReader(f[2])};
  const diff::Result res =
      diff::compare({&readers[0], &readers[1], &readers[2]}, [](const diff::Row&) {});
  EXPECT(!res.invalid.empty());
  for (std::FILE* x : f) std::fclose(x);
}

void records_survive_encoding() {
  const diff::Record r{0x0123456789abcdefULL, 0xfedcba9876543210ULL, 0xbeef, 'U'};
  unsigned char b[diff::kRecordBytes];
  diff::encode(r, b);
  const diff::Record d = diff::decode(b);
  EXPECT(d.frame == r.frame && d.hash == r.hash && d.locate == r.locate && d.type == r.type);
}

}  // namespace

int main() {
  identical_streams_give_no_disagreement();
  one_share_at_level_five_is_reported_at_its_row();
  a_level_missing_in_one_stream_is_reported();
  three_different_books_are_all_differ();
  a_missing_record_makes_the_run_invalid();
  a_row_out_of_step_makes_the_run_invalid();
  a_cut_record_makes_the_run_invalid();
  records_survive_encoding();
  std::printf("diff-test: %d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
