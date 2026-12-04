// itchl3_distance FILE --out PATH: the distribution of each update's distance from the best
// price on the development file (D009), as counts in JSON. Refuses the final file.
#include "itchl3/distance.hpp"

#include <cstdio>
#include <fstream>
#include <memory>
#include <string>

#include "itchl3/build_info.hpp"
#include "itchl3/completeness.hpp"
#include "itchl3/frame_reader.hpp"
#include "itchl3/guard.hpp"
#include "itchl3/gzip_reader.hpp"
#include "itchl3/json.hpp"
#include "itchl3/study.hpp"

namespace {

using namespace itchl3;

std::string report(const std::string& path, const GzipReader& gz,
                   const FrameReader<GzipReader>& frames, const Completeness& c,
                   const DistanceCounts& d) {
  std::uint64_t book_messages = 0;
  for (const std::uint64_t n : c.book_messages) book_messages += n;
  Json j;
  j.begin_object().value("file", path).value("input_bytes", gz.compressed_bytes());
  j.value("stream_bytes", frames.stream_bytes()).value("messages", c.messages);
  j.value("commit", kBuildInfo.commit).value("levels", "sorted");
  j.value("book_messages", book_messages).value("counted", d.counted);
  j.value("failed_a1", d.failed_a1);
  j.value("distance",
          "levels on the update's side with a strictly better price; the book "
          "before the message; index 0 to 63, then 64 for 64 and more");
  j.begin_object("by_kind");
  for (std::size_t k = 0; k < kDistanceKinds; ++k) {
    j.begin_array(kDistanceKindNames[k]);
    for (const std::uint64_t n : d.by_kind[k]) j.value("", n);
    j.end_array();
  }
  j.end_object();
  j.value("side_levels",
          "levels on the updated side before the message, by bit width: index 0 "
          "for 0 levels, 1 for 1, 2 for 2 to 3, 3 for 4 to 7, and so on");
  j.begin_array("side_levels_by_bit_width");
  for (const std::uint64_t n : d.side_levels) j.value("", n);
  j.end_array();
  j.value("max_side_levels", std::uint64_t{d.max_side_levels});
  return j.end_object().str() + "\n";
}

int run(const std::string& path, const std::string& out) {
  if (enforce_guard(path, kFinalFile, kBuildInfo)) {
    std::fprintf(stderr,
                 "itchl3_distance: %s is the final file; this tool reads only the "
                 "development file\n",
                 path.c_str());
    return 3;
  }
  auto study = std::make_unique<Study<SortedLevels>>(StudyConfig{});
  Completeness completeness;
  DistanceCounts counts;
  DistanceRecorder recorder(study->book(), counts);
  GzipReader gz(path);
  FrameReader<GzipReader> frames(gz);
  while (frames.next_block([&](std::uint64_t off, Payload p) {
    if (!completeness.on_frame(p)) return;  // an end frame
    dispatch(p, off, [&](const auto& m) {   // checks the length first (C1)
      completeness.on_message(off, m);
      recorder(m);  // before the book applies the message
      study->apply(off, m);
    });
  })) {
  }
  if (gz.members() == 0) throw GzipError("no gzip member in the input");
  const std::string json = report(path, gz, frames, completeness, counts);
  std::ofstream f(out, std::ios::binary);
  f << json;
  f.close();
  if (!f) {
    std::fprintf(stderr, "itchl3_distance: cannot write %s\n", out.c_str());
    return 3;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4 || std::string(argv[2]) != "--out") {
    std::fputs("usage: itchl3_distance FILE --out PATH\n", stderr);
    return 2;
  }
  try {
    return run(argv[1], argv[3]);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "itchl3_distance: %s\n", e.what());
    return 3;
  }
}
