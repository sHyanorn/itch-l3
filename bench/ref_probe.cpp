// itchl3_ref_probe FILE --out PATH: how order references spread over one file, for the page size of
// the paged order index (bench-results/v3-dev/PLAN.md, step 1). One pass with the book; for pages
// of 2^9 to 2^14 references, the peak over the file of pages holding a live order and the bytes
// that peak takes with a page table for references up to 2^32. Refuses the held-out files; a run on
// the final file is appended to the run log, as itchl3's are.
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "itchl3/book.hpp"
#include "itchl3/build_info.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/guard.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/json.hpp"

namespace {

using namespace itchl3;

constexpr unsigned kMinShift = 9;
constexpr unsigned kMaxShift = 14;
constexpr std::size_t kSizes = kMaxShift - kMinShift + 1;
constexpr std::uint64_t kBytesPerRef = 4;  // one pool slot per reference
constexpr unsigned kCapShift = 32;         // the page table covers references below 2^32

struct Pages {
  std::unordered_map<std::uint64_t, std::uint32_t> live_orders;  // page -> live orders in it
  std::uint64_t peak = 0;
};

// Counts the live orders of every page, for each page size. The book tells it of every order
// added; an order that a message may remove is checked after the message.
struct Spread {
  std::array<Pages, kSizes> pages{};
  std::uint64_t added = 0;
  std::uint64_t not_increasing = 0;  // adds whose reference is not above every earlier one
  std::uint64_t largest = 0;
  std::uint64_t pending = 0;  // the reference a message named, checked after it
  bool has_pending = false;

  void add(std::uint64_t ref) {
    if (added > 0 && ref <= largest) ++not_increasing;
    if (added == 0 || ref > largest) largest = ref;
    ++added;
    for (std::size_t i = 0; i < kSizes; ++i) {
      Pages& p = pages[i];
      if (++p.live_orders[ref >> (kMinShift + i)] == 1 && p.live_orders.size() > p.peak) {
        p.peak = p.live_orders.size();
      }
    }
  }
  void remove(std::uint64_t ref) {
    for (std::size_t i = 0; i < kSizes; ++i) {
      auto& m = pages[i].live_orders;
      const std::uint64_t page = ref >> (kMinShift + i);
      if (--m[page] == 0) m.erase(page);
    }
  }
};

struct ProbeListener : NoListener {
  Spread* spread;
  template <class B>
  void added(const B& book, std::uint32_t slot) noexcept {
    spread->add(book.pool()[slot].ref);
  }
  template <class B>
  void remember(const B& book, std::uint32_t slot) noexcept {
    spread->pending = book.pool()[slot].ref;
    spread->has_pending = true;
  }
  template <class B, class M>
  void executing(const B& book, const M&, std::uint32_t slot) noexcept {
    remember(book, slot);
  }
  template <class B>
  void canceling(const B& book, const OrderCancel&, std::uint32_t slot) noexcept {
    remember(book, slot);
  }
  template <class B>
  void deleting(const B& book, const OrderDelete&, std::uint32_t slot) noexcept {
    remember(book, slot);
  }
  template <class B>
  void replacing(const B& book, const OrderReplace&, std::uint32_t slot) noexcept {
    remember(book, slot);
  }
};

std::string report(const std::string& path, std::uint64_t messages, std::uint32_t peak_live,
                   const Spread& s) {
  Json j;
  j.begin_object().value("file", path).value("commit", kBuildInfo.commit);
  j.value("messages", messages).value("added", s.added);
  j.value("added_not_increasing", s.not_increasing).value("largest_ref", s.largest);
  j.value("peak_live_orders", std::uint64_t{peak_live});
  j.begin_array("pages");
  for (std::size_t i = 0; i < kSizes; ++i) {
    const unsigned shift = kMinShift + static_cast<unsigned>(i);
    const std::uint64_t page_bytes = (std::uint64_t{1} << shift) * kBytesPerRef;
    const std::uint64_t table_bytes = (std::uint64_t{1} << (kCapShift - shift)) * 4;
    j.begin_object().value("refs_per_page", std::uint64_t{1} << shift);
    j.value("peak_pages", s.pages[i].peak);
    j.value("page_bytes", page_bytes).value("table_bytes", table_bytes);
    j.value("peak_bytes", s.pages[i].peak * page_bytes + table_bytes);
    j.value("live_pages_at_end", std::uint64_t{s.pages[i].live_orders.size()});
    j.end_object();
  }
  j.end_array();
  return j.end_object().str() + "\n";
}

int run(const std::string& path, const std::string& out) {
  if (is_held_out(path, kHeldOutFiles)) {
    std::fprintf(stderr, "itchl3_ref_probe: %s is a held-out file\n", path.c_str());
    return 3;
  }
  const bool final_file = enforce_guard(path, kFinalFile, kBuildInfo);
  std::unique_ptr<RunLog> log;
  if (final_file) {
    log =
        std::make_unique<RunLog>(ITCHL3_RUN_LOG, kBuildInfo,
                                 std::vector<std::string>{"itchl3_ref_probe", path, "--out", out});
  }
  int status = 3;
  try {
    Spread spread;
    ProbeListener listener;
    listener.spread = &spread;
    // Pool and index for 4,194,304 live orders, above the peaks of both development files.
    auto book = std::make_unique<Book<SortedLevels, ProbeListener>>(
        BookConfig{std::uint32_t{1} << 22, std::uint32_t{1} << 23}, listener);
    GzipReader gz(path);
    FrameReader<GzipReader> frames(gz);
    std::uint64_t messages = 0;
    while (frames.next_block([&](std::uint64_t offset, Payload p) {
      if (p.empty()) return;  // an end frame
      ++messages;
      spread.has_pending = false;
      book->on_payload(offset, p);
      if (spread.has_pending && book->slot_of(spread.pending) == kNil) {
        spread.remove(spread.pending);
      }
    })) {
    }
    if (gz.members() == 0) throw GzipError("no gzip member in the input");
    std::FILE* f = std::fopen(out.c_str(), "wb");
    if (f == nullptr) throw std::runtime_error("cannot write " + out);
    const std::string json = report(path, messages, book->pool().peak(), spread);
    const bool written = std::fwrite(json.data(), 1, json.size(), f) == json.size();
    if (std::fclose(f) != 0 || !written) throw std::runtime_error("cannot write " + out);
    status = 0;
  } catch (...) {
    if (log) log->finish(status, {out});
    throw;
  }
  if (log) log->finish(status, {out});
  return status;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4 || std::string(argv[2]) != "--out") {
    std::fputs("usage: itchl3_ref_probe FILE --out PATH\n", stderr);
    return 2;
  }
  try {
    return run(argv[1], argv[3]);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "itchl3_ref_probe: %s\n", e.what());
    return 3;
  }
}
