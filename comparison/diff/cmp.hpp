#pragma once

// The comparator of the all-symbol comparison (PROTOCOL.md version 4, section 2). It reads the
// record streams of this book and of the references in step, one record of each at a time, and
// classes every row by which hashes are equal. The streams must carry the same frames in the same
// order: the first difference of frame, locate or type, or a stream that ends before another, makes
// the run invalid, and so do counts that differ from those expected from `itchl3 check`.

#include <array>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "record.hpp"

namespace diff {

constexpr int kStreams = 3;  // this book first, then the two references

// A row's class: all equal, one stream alone differs from the other two (which agree), or all
// three differ.
enum Class : int { kAgree, kAlone0, kAlone1, kAlone2, kAllDiffer, kClasses };

inline Class classify(std::uint64_t h0, std::uint64_t h1, std::uint64_t h2) {
  if (h0 == h1) return h1 == h2 ? kAgree : kAlone2;
  if (h0 == h2) return kAlone1;
  if (h1 == h2) return kAlone0;
  return kAllDiffer;
}

class StreamReader {
 public:
  explicit StreamReader(std::FILE* f) : f_(f) {}
  // The next record, or false at the end of the stream; a stream that ends inside a record
  // sets cut().
  bool next(Record& r) {
    if (at_ + kRecordBytes > end_) {
      const std::size_t left = end_ - at_;
      for (std::size_t i = 0; i < left; ++i) buf_[i] = buf_[at_ + i];
      end_ = left + std::fread(buf_ + left, 1, sizeof buf_ - left, f_);
      at_ = 0;
      if (end_ < kRecordBytes) {
        cut_ = end_ != 0;
        return false;
      }
    }
    r = decode(buf_ + at_);
    at_ += kRecordBytes;
    ++count_;
    return true;
  }
  bool cut() const { return cut_; }
  std::uint64_t count() const { return count_; }

 private:
  std::FILE* f_;
  unsigned char buf_[kRecordBytes * 43690] = {};
  std::size_t at_ = 0, end_ = 0;
  std::uint64_t count_ = 0;
  bool cut_ = false;
};

struct SymbolStats {
  std::uint64_t rows = 0;
  std::array<std::uint64_t, kClasses> by_class{};
};

// A disagreeing row: its record and the three hashes.
struct Row {
  Record rec;
  std::array<std::uint64_t, kStreams> hash;
  Class cls;
};

struct Result {
  bool aligned = true;
  std::string invalid;  // why the run is invalid, empty if it is valid
  std::uint64_t rows = 0;
  std::array<std::uint64_t, kStreams> counts{};
  std::array<std::uint64_t, kClasses> by_class{};
  std::map<std::uint16_t, SymbolStats> symbols;
};

// Compares the streams to their end or to the first misalignment. Every disagreeing row is passed
// to on_row.
template <class OnRow>
Result compare(std::array<StreamReader*, kStreams> in, OnRow&& on_row) {
  Result res;
  std::array<Record, kStreams> r;
  for (;;) {
    std::array<bool, kStreams> got{};
    int n = 0;
    for (int s = 0; s < kStreams; ++s) n += (got[s] = in[s]->next(r[s])) ? 1 : 0;
    if (n == 0) break;
    if (n != kStreams) {
      res.aligned = false;
      res.invalid = "a stream ended after " + std::to_string(res.rows) + " rows";
      break;
    }
    for (int s = 1; s < kStreams; ++s) {
      if (r[s].frame != r[0].frame || r[s].locate != r[0].locate || r[s].type != r[0].type) {
        res.aligned = false;
        res.invalid = "stream " + std::to_string(s) + " differs from stream 0 in frame, locate " +
                      "or type at row " + std::to_string(res.rows) + ", frame " +
                      std::to_string(r[0].frame);
      }
    }
    if (!res.aligned) break;
    const Class c = classify(r[0].hash, r[1].hash, r[2].hash);
    ++res.rows;
    ++res.by_class[c];
    SymbolStats& st = res.symbols[r[0].locate];
    ++st.rows;
    ++st.by_class[c];
    if (c != kAgree) on_row(Row{r[0], {r[0].hash, r[1].hash, r[2].hash}, c});
  }
  for (int s = 0; s < kStreams; ++s) {
    res.counts[s] = in[s]->count();
    if (in[s]->cut() && res.invalid.empty()) {
      res.aligned = false;
      res.invalid = "stream " + std::to_string(s) + " ends inside a record";
    }
  }
  return res;
}

// The counts `itchl3 check` gives: order messages in all, and by stock locate code.
struct Expect {
  std::uint64_t total = 0;
  std::map<std::uint16_t, std::uint64_t> by_locate;
};

// Makes the run invalid if a stream's count or a symbol's rows differ from the expected counts.
inline void check_counts(Result& res, const Expect& e) {
  if (!res.invalid.empty()) return;
  for (int s = 0; s < kStreams; ++s) {
    if (res.counts[s] != e.total) {
      res.invalid = "stream " + std::to_string(s) + " has " + std::to_string(res.counts[s]) +
                    " records, check counts " + std::to_string(e.total) + " order messages";
      return;
    }
  }
  if (res.symbols.size() != e.by_locate.size()) {
    res.invalid = "rows on " + std::to_string(res.symbols.size()) + " locates, check counts " +
                  std::to_string(e.by_locate.size());
    return;
  }
  for (const auto& [locate, n] : e.by_locate) {
    const auto it = res.symbols.find(locate);
    if (it == res.symbols.end() || it->second.rows != n) {
      res.invalid = "locate " + std::to_string(locate) + ": " +
                    std::to_string(it == res.symbols.end() ? 0 : it->second.rows) +
                    " rows, check counts " + std::to_string(n);
      return;
    }
  }
}

}  // namespace diff
