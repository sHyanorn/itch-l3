#include "itchl3/check.hpp"

#include <algorithm>
#include <numeric>

#include "itchl3/json.hpp"

namespace itchl3 {

const char* to_string(Status s) noexcept {
  switch (s) {
    case Status::kMet:
      return "met";
    case Status::kNotMet:
      return "not met";
    case Status::kNotRun:
      return "not run";
    case Status::kNotApplicable:
      return "not applicable";
  }
  return "not run";
}

Stop current_stop() {
  try {
    throw;
  } catch (const FrameError& e) {
    return {1, 1, e.what()};
  } catch (const GzipError& e) {
    return {1, 2, e.what()};
  } catch (const TruncatedStream& e) {
    return {1, 2, e.what()};
  } catch (const DataError& e) {
    return {3, 0, e.what()};
  } catch (const CapacityError& e) {
    return {3, 0, e.what()};
  } catch (const InvariantError& e) {
    return {3, 0, std::string("invariant broken: ") + e.what()};
  }
}

Ranking rank_symbols(const std::vector<std::uint64_t>& book_messages) {
  std::vector<std::uint16_t> order;
  for (std::size_t l = 0; l < book_messages.size(); ++l) {
    if (book_messages[l] > 0) order.push_back(static_cast<std::uint16_t>(l));
  }
  std::stable_sort(order.begin(), order.end(), [&](std::uint16_t a, std::uint16_t b) {
    return book_messages[a] > book_messages[b];
  });
  Ranking r;
  r.n = order.size();
  std::vector<std::uint64_t> ranks;
  for (const std::uint64_t k : {1u, 2u, 3u, 5u, 10u, 30u, 100u, 300u, 1000u, 3000u}) {
    if (k <= r.n) ranks.push_back(k);
  }
  if (r.n > 0 && r.n < 3000 && std::find(ranks.begin(), ranks.end(), r.n) == ranks.end()) {
    ranks.push_back(r.n);
  }
  for (const std::uint64_t k : ranks)
    r.compared.push_back({k, order[k - 1], book_messages[order[k - 1]]});
  return r;
}

// A plain file has no C2 to meet (D040); its completeness rests on C1, C3 and C5.
Status CheckResult::overall() const noexcept {
  const Status all[] = {c1, c2 == Status::kNotApplicable ? Status::kMet : c2, c3, c5};
  if (std::all_of(std::begin(all), std::end(all), [](Status s) { return s == Status::kMet; })) {
    return Status::kMet;
  }
  if (std::any_of(std::begin(all), std::end(all), [](Status s) { return s == Status::kNotMet; })) {
    return Status::kNotMet;
  }
  return Status::kNotRun;
}

std::uint64_t CheckResult::refused() const noexcept {
  std::uint64_t n = 0;
  for (const auto& kinds : book.a1) n = std::accumulate(kinds.begin(), kinds.end(), n);
  return n;
}

const char* to_string(LevelKind k) noexcept {
  switch (k) {
    case LevelKind::kMap:
      return "map";
    case LevelKind::kSorted:
      return "sorted";
    case LevelKind::kArray:
      return "array";
  }
  return "sorted";
}

const char* to_string(IndexKind k) noexcept { return k == IndexKind::kPaged ? "paged" : "open"; }

CheckResult run_check(const std::string& path, const CheckOptions& options) {
  CheckResult r;
  read_file(r, path, options, [](const auto&, const Completeness&, const auto&) {});
  return r;
}

std::string trimmed(const Symbol& s) {
  std::string t(s.begin(), s.end());
  while (!t.empty() && t.back() == ' ') t.pop_back();
  return t;
}

namespace {

std::string type_name(char t) { return std::string(1, t); }

// R-a (PROTOCOL.md 4.5). Crossed-or-locked failures become K3 or K4 only once R-b has run; until
// then R-a is met only if there are none, and not met if A1 failed or a K4 exists without them.
void write_book(Json& j, const CheckResult& r) {
  const BookResult& b = r.book;
  const Completeness& c = r.completeness;
  j.begin_object("r_a").value("levels", to_string(b.levels)).value("index", to_string(b.index));
  j.begin_object("a1_failures");
  for (std::size_t t = 0; t < kMessageTypes.size(); ++t) {
    const auto& kinds = b.a1[t];
    if (std::accumulate(kinds.begin(), kinds.end(), std::uint64_t{0}) == 0) continue;
    j.begin_object(type_name(kMessageTypes[t]));
    for (std::size_t k = 0; k < kinds.size(); ++k) {
      if (kinds[k] > 0) j.value(RefusalCounts::kNames[k], kinds[k]);
    }
    j.end_object();
  }
  j.end_object().value("a1_failures_total", r.refused());
  SymbolRa sum;
  for (const SymbolRa& s : b.ra) {
    sum.executed += s.executed;
    sum.a2_pass += s.a2_pass;
    sum.k1 += s.k1;
    sum.k2 += s.k2;
    sum.crossed += s.crossed;
    sum.k4 += s.k4;
  }
  if (!r.completed() || r.overall() != Status::kMet) {
    j.value("status", to_string(Status::kNotRun))
        .value("reason", "completeness not met or run stopped");
  } else if (r.refused() > 0 || sum.k4 > 0) {
    j.value("status", to_string(Status::kNotMet));
  } else if (sum.crossed > 0) {
    j.value("status", to_string(Status::kNotRun))
        .value("reason", "crossed-or-locked failures await R-b");
  } else {
    j.value("status", to_string(Status::kMet));
  }
  const auto write_ra = [&j](const SymbolRa& s) {
    j.value("executed_passing_a1", s.executed).value("a2_pass", s.a2_pass);
    j.value("k1", s.k1).value("k2", s.k2).value("crossed_or_locked_pending_r_b", s.crossed);
    j.value("k4_if_not_k3", s.k4);
  };
  j.begin_object("e_messages");
  write_ra(sum);
  j.end_object();
  j.value("a3_head_of_queue", b.a3_head).value("a3_of_a2_pass", sum.a2_pass);
  j.begin_object("c_messages_passing_a1");
  j.value("printable_at_best", b.c_counts[1][1]).value("printable_not_at_best", b.c_counts[1][0]);
  j.value("non_printable_at_best", b.c_counts[0][1]);
  j.value("non_printable_not_at_best", b.c_counts[0][0]);
  j.end_object();
  j.begin_object("trade_messages");
  for (const char t : {'P', 'Q', 'B'})
    j.value(type_name(t), c.by_type[kTypeIndex[static_cast<unsigned char>(t)]]);
  j.end_object();
  j.value("zero_share_orders", b.zero_share_orders);
  j.value("peak_live_orders", b.peak_live).value("live_orders_after_last_message", b.live_at_end);
  if (b.index == IndexKind::kPaged) j.value("peak_index_pages", b.peak_index_pages);
  j.begin_array("by_symbol");
  for (std::size_t l = 0; l < b.ra.size(); ++l) {
    const SymbolRa& s = b.ra[l];
    if (s.executed == 0) continue;
    j.begin_object().value("locate", std::uint64_t{l});
    if (c.announced[l]) j.value("symbol", trimmed(c.symbols[l]));
    write_ra(s);
    j.end_object();
  }
  j.end_array();
  write_digests(j, b.digests);
  j.end_object();
}

}  // namespace

void write_digests(Json& j, const std::vector<EventDigest>& digests) {
  j.begin_array("digests");
  constexpr char kHex[] = "0123456789abcdef";
  for (const EventDigest& d : digests) {
    std::string hex(16, '0');
    for (int i = 0; i < 16; ++i)
      hex[static_cast<std::size_t>(15 - i)] = kHex[(d.digest >> (4 * i)) & 0xF];
    j.begin_object().value("event", std::string(1, d.event)).value("digest", hex).end_object();
  }
  j.end_array();
}

std::string unknown_type_name(unsigned char type) {
  constexpr char kHex[] = "0123456789abcdef";
  return {'0', 'x', kHex[type >> 4], kHex[type & 0xF]};
}

void write_unknown_types(Json& j, const UnknownTypes& u) {
  if (u.frames == 0) return;
  j.value("unknown_type_frames", u.frames).value("first_unknown_type_offset", u.first_offset);
  j.begin_object("unknown_types");
  for (std::size_t t = 0; t < u.counts.size(); ++t) {
    if (u.counts[t] > 0) j.value(unknown_type_name(static_cast<unsigned char>(t)), u.counts[t]);
  }
  j.end_object();
}

std::string check_report(const CheckResult& r, const std::string& path) {
  const Completeness& c = r.completeness;
  const bool done = r.completed();
  Json j;
  j.begin_object();
  j.value("file", path).value("input_bytes", r.input_bytes).value("stream_bytes", r.stream_bytes);
  j.value("gzip_members", r.gzip_members).value("messages", c.messages);
  j.value("completed", done);
  if (!done) j.value("stop_reason", r.stop_reason);
  j.value("completeness", to_string(r.overall())).value("refused_messages", r.refused());

  j.begin_object("checks");
  j.begin_object("C1").value("status", to_string(r.c1));
  write_unknown_types(j, r.unknown_types);
  j.end_object();
  j.begin_object("C2").value("status", to_string(r.c2)).end_object();
  j.begin_object("C3").value("status", to_string(r.c3));
  if (done) {
    j.value("first",
            std::string(1, c.first_type) + (c.first_event ? std::string(1, c.first_event) : ""));
    j.value("last",
            std::string(1, c.last_type) + (c.last_event ? std::string(1, c.last_event) : ""));
    j.value("system_events", c.events);
  }
  j.end_object();
  j.begin_object("C4");
  if (done) {
    j.value("end_frame_after_last_message", c.c4_end_frame());
    j.value("end_frames", c.end_frames).value("frames_after_first_end_frame", c.frames_after_end);
  } else {
    j.value("status", to_string(Status::kNotRun));
  }
  j.end_object();
  j.begin_object("C5").value("status", to_string(r.c5));
  if (done)
    j.value("violations", c.c5_violations).value("first_violation_offset", c.c5_first_offset);
  j.end_object();
  j.begin_object("C6");
  if (done) {
    j.value("timestamp_decreases", c.c6_decreases);
  } else {
    j.value("status", to_string(Status::kNotRun));
  }
  j.end_object();
  j.end_object();

  j.begin_object("messages_by_type");
  for (std::size_t t = 0; t < kMessageTypes.size(); ++t)
    j.value(type_name(kMessageTypes[t]), c.by_type[t]);
  j.end_object();

  j.begin_array("symbols");
  for (std::size_t l = 0; l < kLocates; ++l) {
    const auto& counts = c.by_locate[l];
    const std::uint64_t total = std::accumulate(counts.begin(), counts.end(), std::uint64_t{0});
    if (total == 0 && c.announced[l] == 0) continue;
    j.begin_object().value("locate", static_cast<std::uint64_t>(l));
    if (c.announced[l]) j.value("symbol", trimmed(c.symbols[l]));
    j.value("messages", total).value("book_messages", c.book_messages[l]);
    j.begin_object("by_type");
    for (std::size_t t = 0; t < kMessageTypes.size(); ++t) {
      if (counts[t] > 0) j.value(type_name(kMessageTypes[t]), std::uint64_t{counts[t]});
    }
    j.end_object().end_object();
  }
  j.end_array();

  write_book(j, r);
  if (!done) return j.end_object().str();  // no ranking from part of a file
  const Ranking ranking = rank_symbols(c.book_messages);
  j.begin_object("ranking").value("n", ranking.n).begin_array("compared");
  for (const auto& x : ranking.compared) {
    j.begin_object().value("rank", x.rank).value("locate", std::uint64_t{x.locate});
    if (c.announced[x.locate]) j.value("symbol", trimmed(c.symbols[x.locate]));
    j.value("book_messages", x.book_messages).end_object();
  }
  j.end_array().end_object();
  j.end_object();
  return j.str();
}

}  // namespace itchl3
