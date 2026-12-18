// diff-cmp: compares the record streams of the three drivers (PROTOCOL.md version 4, section 2).
// Usage: diff-cmp --stream NAME=PATH (three times, this book first) --out REPORT.json
//                 [--expect EXPECT] [--rows ROWS]
// EXPECT holds "total N" and then one line "LOCATE N" per stock locate code with order messages,
// from `itchl3 check`. ROWS receives one line per disagreeing row: frame, locate, type, class and
// the three hashes. Exit status: 0 valid with every row equal, 3 valid with disagreeing rows,
// 4 invalid, 1 on an error.

#include <array>
#include <cinttypes>
#include <cstdio>
#include <exception>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "cmp.hpp"

namespace {

std::string class_name(diff::Class c, const std::array<std::string, diff::kStreams>& names) {
  switch (c) {
    case diff::kAgree:
      return "agree";
    case diff::kAlone0:
      return "alone_" + names[0];
    case diff::kAlone1:
      return "alone_" + names[1];
    case diff::kAlone2:
      return "alone_" + names[2];
    default:
      return "all_differ";
  }
}

diff::Expect read_expect(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot read " + path);
  diff::Expect e;
  std::string word;
  if (!(f >> word >> e.total) || word != "total") throw std::runtime_error(path + ": no total");
  unsigned locate = 0;
  std::uint64_t n = 0;
  while (f >> locate >> n) e.by_locate[static_cast<std::uint16_t>(locate)] = n;
  return e;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    std::array<std::string, diff::kStreams> names, paths;
    std::string out, expect, rows_path;
    int streams = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
      const std::string key = argv[i], value = argv[i + 1];
      if (key == "--stream") {
        const auto eq = value.find('=');
        if (eq == std::string::npos || streams == diff::kStreams)
          throw std::invalid_argument("--stream NAME=PATH, three times");
        names[streams] = value.substr(0, eq);
        paths[streams++] = value.substr(eq + 1);
      } else if (key == "--out") {
        out = value;
      } else if (key == "--expect") {
        expect = value;
      } else if (key == "--rows") {
        rows_path = value;
      } else {
        throw std::invalid_argument("unknown option " + key);
      }
    }
    if (argc % 2 == 0 || streams != diff::kStreams || out.empty())
      throw std::invalid_argument(
          "usage: diff-cmp --stream NAME=PATH x3 --out REPORT [--expect E]");

    std::array<std::FILE*, diff::kStreams> files{};
    std::array<std::unique_ptr<diff::StreamReader>, diff::kStreams> readers;
    std::array<diff::StreamReader*, diff::kStreams> in{};
    for (int s = 0; s < diff::kStreams; ++s) {
      files[s] = std::fopen(paths[s].c_str(), "rb");
      if (files[s] == nullptr) throw std::runtime_error("cannot open " + paths[s]);
      readers[s] = std::make_unique<diff::StreamReader>(files[s]);
      in[s] = readers[s].get();
    }
    std::FILE* rows = rows_path.empty() ? nullptr : std::fopen(rows_path.c_str(), "w");
    if (!rows_path.empty() && rows == nullptr)
      throw std::runtime_error("cannot write " + rows_path);

    diff::Result res = diff::compare(in, [&](const diff::Row& r) {
      if (rows == nullptr) return;
      std::fprintf(rows, "%" PRIu64 " %u %c %s %016" PRIx64 " %016" PRIx64 " %016" PRIx64 "\n",
                   r.rec.frame, static_cast<unsigned>(r.rec.locate), r.rec.type,
                   class_name(r.cls, names).c_str(), r.hash[0], r.hash[1], r.hash[2]);
    });
    if (!expect.empty()) diff::check_counts(res, read_expect(expect));
    for (std::FILE* f : files) std::fclose(f);
    if (rows != nullptr && std::fclose(rows) != 0) throw std::runtime_error("rows write failed");

    std::ostringstream j;
    j << "{\"streams\": [";
    for (int s = 0; s < diff::kStreams; ++s) j << (s ? ", " : "") << '"' << names[s] << '"';
    j << "], \"valid\": " << (res.invalid.empty() ? "true" : "false") << ", \"invalid\": \""
      << res.invalid << "\", \"counts_checked\": " << (expect.empty() ? "false" : "true")
      << ", \"rows\": " << res.rows << ", \"counts\": [";
    for (int s = 0; s < diff::kStreams; ++s) j << (s ? ", " : "") << res.counts[s];
    j << "], \"by_class\": {";
    for (int c = 0; c < diff::kClasses; ++c)
      j << (c ? ", " : "") << '"' << class_name(static_cast<diff::Class>(c), names)
        << "\": " << res.by_class[c];
    std::uint64_t disagreeing = 0;
    for (const auto& [locate, st] : res.symbols) disagreeing += st.rows != st.by_class[0] ? 1 : 0;
    j << "}, \"symbols\": " << res.symbols.size() << ", \"symbols_disagreeing\": " << disagreeing
      << ", \"by_symbol\": [";
    bool first = true;
    for (const auto& [locate, st] : res.symbols) {
      j << (first ? "" : ", ") << "{\"locate\": " << locate << ", \"rows\": " << st.rows;
      for (int c = 0; c < diff::kClasses; ++c) {
        if (st.by_class[c] > 0)
          j << ", \"" << class_name(static_cast<diff::Class>(c), names) << "\": " << st.by_class[c];
      }
      j << '}';
      first = false;
    }
    j << "]}\n";
    std::ofstream rep(out);
    rep << j.str();
    if (!rep) throw std::runtime_error("cannot write " + out);
    if (!res.invalid.empty()) return 4;
    return res.rows == res.by_class[diff::kAgree] ? 0 : 3;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "diff-cmp: %s\n", e.what());
    return 1;
  }
}
