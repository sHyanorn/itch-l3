// This book in the all-symbol comparison: the Study of `itchl3 check`, Book<SortedLevels> with
// R-a's counters attached and check's configuration, every message passed to on_payload. From the
// counters it takes, for each message, the A1 refusal for the export line and, for each E, whether
// R-a left it waiting on K3: not at the best price of its side, inside Market Hours, the symbol
// trading, and this book crossed or locked (PROTOCOL.md 4.3). With --k3 each such E is written as
// "frame locate previous", previous being the frame of the locate's last order message before it,
// whose row is the "last row before the message's own row" of K3 (version 4, section 3).

#include <cstdint>
#include <fstream>
#include <memory>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "driver.hpp"
#include "itchl3/levels.hpp"
#include "itchl3/study.hpp"

namespace {

using StudyType = itchl3::Study<itchl3::SortedLevels>;
constexpr std::uint64_t kNone = ~std::uint64_t{0};

struct Itchl3 {
  static constexpr const char* name = "itchl3";
  std::unique_ptr<StudyType> study;
  std::unique_ptr<std::ofstream> k3;
  std::vector<std::uint64_t> last_order = std::vector<std::uint64_t>(itchl3::kLocates, kNone);
  std::uint64_t offset = 0, refused = 0, waiting_k3 = 0;
  const char* last_note = "";
  itchl3::LevelView views[diff::kExportDepth];

  explicit Itchl3(const diff::Options& o) {
    itchl3::StudyConfig c;
    c.market = o.market;
    study = std::make_unique<StudyType>(c);
    if (!o.k3.empty()) {
      k3 = std::make_unique<std::ofstream>(o.k3);
      if (!*k3) throw std::runtime_error("cannot write " + o.k3);
    }
  }

  std::uint64_t a1_total() const {
    std::uint64_t n = 0;
    for (const auto& by_type : study->counts().a1)
      for (const std::uint64_t v : by_type) n += v;
    return n;
  }

  void apply(std::uint64_t frame, const unsigned char* bytes, std::size_t len) {
    const unsigned char type = bytes[2];
    const std::uint16_t locate =
        len >= 3 ? static_cast<std::uint16_t>(bytes[3] << 8 | bytes[4]) : std::uint16_t{0};
    const std::uint64_t a1_before = a1_total();
    const std::uint64_t crossed_before = type == 'E' ? study->counts().ra[locate].crossed : 0;
    study->on_payload(offset, itchl3::Payload(bytes + 2, len));
    offset += 2 + len;
    last_note = a1_total() != a1_before ? "refused" : "";
    if (*last_note != 0) ++refused;
    if (type == 'E' && study->counts().ra[locate].crossed != crossed_before) {
      ++waiting_k3;
      if (k3) {
        *k3 << frame << ' ' << locate << ' ';
        if (last_order[locate] == kNone) {
          *k3 << "none\n";
        } else {
          *k3 << last_order[locate] << '\n';
        }
      }
    }
    if (diff::is_order_message(type)) last_order[locate] = frame;
  }
  int levels(std::uint16_t locate, char side, diff::Level* out, int max) {
    const std::size_t n =
        study->book().depth(locate, side, std::span(views, static_cast<std::size_t>(max)));
    for (std::size_t i = 0; i < n; ++i) out[i] = {views[i].price, views[i].shares, views[i].orders};
    return static_cast<int>(n);
  }
  std::string note() const { return last_note; }
  void finish() {
    if (k3) {
      k3->close();
      if (!*k3) throw std::runtime_error("cannot write the K3 list");
    }
  }
  void counters(std::ostream& j) const {
    std::uint64_t crossed = 0;
    for (const itchl3::SymbolRa& r : study->counts().ra) crossed += r.crossed;
    j << ", \"refused\": " << refused << ", \"waiting_k3\": " << waiting_k3
      << ", \"ra_crossed\": " << crossed;
  }
};

}  // namespace

int main(int argc, char** argv) { return diff::run<Itchl3>(argc, argv); }
