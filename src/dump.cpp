#include "itchl3/dump.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "itchl3/json.hpp"

namespace itchl3 {

bool DumpResult::completed() const noexcept {
  if (!check.completed()) return false;
  for (const DumpedSymbol& s : symbols) {
    if (s.locate == 0) return false;
  }
  return true;
}

namespace {

Symbol padded(const std::string& name) {
  if (name.empty() || name.size() > Symbol{}.size()) {
    throw std::invalid_argument("symbol '" + name + "' must have 1 to 8 characters");
  }
  Symbol s;
  s.fill(' ');
  std::memcpy(s.data(), name.data(), name.size());
  return s;
}

}  // namespace

ChosenSymbols::ChosenSymbols() : all_(true), slot_(kLocates, -1) {
  names_.reserve(kLocates);
  locates_.reserve(kLocates);
}

ChosenSymbols::ChosenSymbols(const std::vector<std::string>& names) : slot_(kLocates, -1) {
  for (const std::string& name : names) {
    const Symbol s = padded(name);
    for (const Symbol& seen : wanted_) {
      if (seen == s) throw std::invalid_argument("symbol " + name + " given twice");
    }
    wanted_.push_back(s);
    names_.push_back(name);
  }
  locates_.assign(names_.size(), 0);
}

void ChosenSymbols::announce(const StockDirectory& m) {
  const std::uint16_t locate = m.h.locate;
  if (all_) {
    if (slot_[locate] < 0) {
      slot_[locate] = static_cast<std::int32_t>(names_.size());
      names_.emplace_back();
      locates_.push_back(locate);
    }
    names_[static_cast<std::size_t>(slot_[locate])] = trimmed(m.stock);
    return;
  }
  slot_[locate] = -1;  // a code announced again for another symbol stops the rows of the old one
  for (std::size_t i = 0; i < wanted_.size(); ++i) {
    if (wanted_[i] != m.stock) continue;
    if (locates_[i] != 0 && locates_[i] != locate) {
      throw DataError("symbol " + names_[i] + " is announced under stock locate codes " +
                      std::to_string(locates_[i]) + " and " + std::to_string(locate));
    }
    locates_[i] = locate;
    slot_[locate] = static_cast<std::int32_t>(i);
    return;
  }
}

namespace {

std::size_t checked(std::size_t depth) {
  if (depth < 1 || depth > kMaxDepth) {
    throw std::invalid_argument("depth must be 1 to " + std::to_string(kMaxDepth) + ", not " +
                                std::to_string(depth));
  }
  return depth;
}

}  // namespace

TopRows::TopRows(std::size_t depth) : depth_(checked(depth)), last_crossed_(kLocates) {}

TopRows::TopRows(const std::vector<std::string>& symbols, std::size_t depth)
    : symbols_(symbols), depth_(checked(depth)), last_crossed_(kLocates) {}

namespace {

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};

// Writes the rows of TopRows as text. Everything is allocated in the constructor, the row buffer
// included.
class RowWriter {
 public:
  RowWriter(const DumpOptions& o, std::vector<DumpedSymbol>& out)
      : rows_(o.symbols, o.depth), out_(out) {
    row_.reserve(kRow);
    std::filesystem::create_directories(o.out_dir);
    for (std::size_t i = 0; i < rows_.symbols().size(); ++i) {
      DumpedSymbol d;
      d.symbol = rows_.symbols().name(i);
      d.path = (std::filesystem::path(o.out_dir) / (d.symbol + ".csv")).string();
      out_.push_back(d);
      files_.emplace_back(std::fopen(d.path.c_str(), "wb"));
      if (!files_.back()) {
        throw std::runtime_error("cannot open " + d.path + ": " + std::strerror(errno));
      }
      buffers_.emplace_back(std::make_unique<char[]>(kBuffer));
      std::setvbuf(files_.back().get(), buffers_.back().get(), _IOFBF, kBuffer);
      write_header(i);
    }
  }

  template <class H, class M>
  void operator()(const H& h, const Completeness&, const M& m) {
    rows_(h, m, [this](std::size_t i, const TopRow& r) { row(i, r); });
  }

  void close() {
    for (std::size_t i = 0; i < files_.size(); ++i) {
      out_[i].locate = rows_.symbols().locate(i);
      if (std::fclose(files_[i].release()) != 0) {
        throw std::runtime_error("cannot write " + out_[i].path);
      }
    }
  }

 private:
  void row(std::size_t i, const TopRow& r) {
    std::string& row = row_;  // reserved in the constructor; a row never outgrows it
    row.clear();
    const auto num = [&](std::uint64_t v) {
      char digits[20];
      row.append(digits, std::to_chars(digits, digits + sizeof digits, v).ptr);
    };
    const auto put = [&](char ch) { row += ch; };
    num(r.timestamp);
    put(',');
    put(r.type);
    put(',');
    num(r.ref);
    put(',');
    put(r.a2_crossed ? '1' : '0');
    put(',');
    put(static_cast<char>('0' + r.a1));
    for (std::size_t k = 0; k < rows_.depth(); ++k) {
      for (const Level* l : {k < r.bids ? r.bid[k] : nullptr, k < r.asks ? r.ask[k] : nullptr}) {
        put(',');
        if (l != nullptr) num(l->price);
        put(',');
        if (l != nullptr) num(l->total);
      }
    }
    put('\n');
    write(i, row.data(), row.size());
    ++out_[i].rows;
  }

  static constexpr std::size_t kBuffer = std::size_t{1} << 20;
  // Timestamp, type, reference, two flags, and per level two prices and two share counts of at most
  // 20 digits each, with their commas.
  static constexpr std::size_t kRow = 64 + kMaxDepth * 4 * 21 + 2;

  void write_header(std::size_t i) {
    std::string h = "timestamp,type,ref,a2_crossed,a1";
    for (std::size_t k = 1; k <= rows_.depth(); ++k) {
      const std::string n = std::to_string(k);
      for (const char* field : {"_bid_price", "_bid_shares", "_ask_price", "_ask_shares"}) {
        h += ',';
        h += n;
        h += field;
      }
    }
    h += '\n';
    write(i, h.data(), h.size());
  }

  void write(std::size_t i, const char* data, std::size_t size) {
    if (std::fwrite(data, 1, size, files_[i].get()) != size) {
      throw std::runtime_error("cannot write " + out_[i].path);
    }
  }

  TopRows rows_;
  std::vector<DumpedSymbol>& out_;
  std::vector<std::unique_ptr<std::FILE, FileCloser>> files_;
  std::vector<std::unique_ptr<char[]>> buffers_;
  std::string row_;
};

}  // namespace

DumpResult run_dump(const std::string& path, const DumpOptions& options) {
  DumpResult r;
  RowWriter writer(options, r.symbols);
  read_file(r.check, path, options.check, writer);
  writer.close();
  return r;
}

std::string dump_report(const DumpResult& r, const std::string& path) {
  Json j;
  j.begin_object().value("file", path).value("messages", r.check.completeness.messages);
  j.value("completed", r.completed());
  if (!r.check.completed()) j.value("stop_reason", r.check.stop_reason);
  j.value("completeness", to_string(r.check.overall()));
  j.value("refused_messages", r.check.refused());
  write_unknown_types(j, r.check.unknown_types);
  j.begin_array("symbols");
  for (const DumpedSymbol& s : r.symbols) {
    j.begin_object().value("symbol", s.symbol).value("path", s.path);
    if (s.locate != 0) {
      j.value("locate", std::uint64_t{s.locate});
    } else {
      j.null("locate");
    }
    j.value("rows", s.rows).end_object();
  }
  j.end_array().end_object();
  return j.str();
}

}  // namespace itchl3
