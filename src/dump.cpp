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

struct FileCloser {
  void operator()(std::FILE* f) const noexcept { std::fclose(f); }
};

Symbol padded(const std::string& name) {
  if (name.empty() || name.size() > Symbol{}.size()) {
    throw std::invalid_argument("symbol '" + name + "' must have 1 to 8 characters");
  }
  Symbol s;
  s.fill(' ');
  std::memcpy(s.data(), name.data(), name.size());
  return s;
}

// Everything is allocated in the constructor, the row buffer included.
class RowWriter {
 public:
  RowWriter(const DumpOptions& o, std::vector<DumpedSymbol>& out)
      : depth_(o.depth), out_(out), slot_(kLocates, -1) {
    row_.reserve(kRow);
    if (depth_ < 1 || depth_ > kMaxDepth) throw std::invalid_argument("depth must be 1 to 16");
    std::filesystem::create_directories(o.out_dir);
    for (const std::string& name : o.symbols) {
      const Symbol s = padded(name);
      for (const Symbol& seen : wanted_) {
        if (seen == s) throw std::invalid_argument("symbol " + name + " given twice");
      }
      wanted_.push_back(s);
      DumpedSymbol d;
      d.symbol = name;
      d.path = (std::filesystem::path(o.out_dir) / (name + ".csv")).string();
      out_.push_back(d);
      files_.emplace_back(std::fopen(d.path.c_str(), "wb"));
      if (!files_.back()) {
        throw std::runtime_error("cannot open " + d.path + ": " + std::strerror(errno));
      }
      buffers_.emplace_back(std::make_unique<char[]>(kBuffer));
      std::setvbuf(files_.back().get(), buffers_.back().get(), _IOFBF, kBuffer);
      last_crossed_.push_back(0);
      write_header(files_.size() - 1);
    }
  }

  template <class H, class M>
  void operator()(const H& h, const Completeness&, const M& m) {
    if constexpr (std::is_same_v<M, StockDirectory>) {
      resolve(m.stock, m.h.locate);
    } else if constexpr (is_book_message(M::kType)) {
      row(h, m);
    }
  }

  void close() {
    for (std::size_t i = 0; i < files_.size(); ++i) {
      if (std::fclose(files_[i].release()) != 0) {
        throw std::runtime_error("cannot write " + out_[i].path);
      }
    }
  }

 private:
  // One row for a book message of a dumped symbol, after the book has applied the message.
  template <class H, class M>
  void row(const H& h, const M& m) {
    constexpr char type = M::kType;
    // The A1 counters are counted over all symbols, so the last ones are kept before the symbol
    // is known; the counter that moved gives the kind, 1 to 4 in Refusal's order.
    constexpr std::size_t t = kTypeIndex[static_cast<unsigned char>(type)];
    char a1 = '0';
    for (std::size_t k = 0; k < last_a1_[t].size(); ++k) {
      if (h.counts().a1[t][k] != last_a1_[t][k]) a1 = static_cast<char>('1' + k);
    }
    last_a1_[t] = h.counts().a1[t];
    const Header& head = m.h;
    const std::int32_t s = slot_[head.locate];
    if (s < 0) return;
    const auto i = static_cast<std::size_t>(s);
    // An E that failed A2 on a crossed or locked book raised the symbol's counter.
    const std::uint64_t crossed = h.counts().ra[head.locate].crossed;
    const bool a2_crossed = type == 'E' && crossed != last_crossed_[i];
    last_crossed_[i] = crossed;
    std::uint64_t ref = 0;  // for U the new reference
    if constexpr (std::is_same_v<M, OrderReplace>) {
      ref = m.new_ref;
    } else {
      ref = m.ref;
    }
    const auto& book = h.book().sides(head.locate);
    std::array<const Level*, kMaxDepth> bids{}, asks{};
    std::size_t nb = 0, na = 0;
    book.bids.for_each([&](const Level& l) {
      bids[nb++] = &l;
      return nb < depth_;
    });
    book.asks.for_each([&](const Level& l) {
      asks[na++] = &l;
      return na < depth_;
    });
    std::string& row = row_;  // reserved in the constructor; a row never outgrows it
    row.clear();
    const auto num = [&](std::uint64_t v) {
      char digits[20];
      row.append(digits, std::to_chars(digits, digits + sizeof digits, v).ptr);
    };
    const auto put = [&](char ch) { row += ch; };
    num(head.timestamp);
    put(',');
    put(type);
    put(',');
    num(ref);
    put(',');
    put(a2_crossed ? '1' : '0');
    put(',');
    put(a1);
    for (std::size_t k = 0; k < depth_; ++k) {
      for (const Level* l : {k < nb ? bids[k] : nullptr, k < na ? asks[k] : nullptr}) {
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

  void resolve(const Symbol& symbol, std::uint16_t locate) {
    slot_[locate] = -1;  // a code announced again for another symbol stops writing to the old file
    for (std::size_t i = 0; i < wanted_.size(); ++i) {
      if (wanted_[i] != symbol) continue;
      if (out_[i].locate != 0 && out_[i].locate != locate) {
        throw DataError("symbol " + out_[i].symbol + " is announced under stock locate codes " +
                        std::to_string(out_[i].locate) + " and " + std::to_string(locate));
      }
      out_[i].locate = locate;
      slot_[locate] = static_cast<std::int32_t>(i);
      return;
    }
  }

  void write_header(std::size_t i) {
    std::string h = "timestamp,type,ref,a2_crossed,a1";
    for (std::size_t k = 1; k <= depth_; ++k) {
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

  std::size_t depth_;
  std::vector<DumpedSymbol>& out_;
  std::vector<Symbol> wanted_;
  std::vector<std::unique_ptr<std::FILE, FileCloser>> files_;
  std::vector<std::unique_ptr<char[]>> buffers_;
  std::vector<std::uint64_t> last_crossed_;
  std::array<std::array<std::uint64_t, 4>, kMessageTypes.size()> last_a1_{};  // a1 at the last row
  std::vector<std::int32_t> slot_;  // by locate: index into out_, -1 if not dumped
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
