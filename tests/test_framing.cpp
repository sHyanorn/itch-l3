#include <gtest/gtest.h>

#include <algorithm>
#include <tuple>
#include <vector>

#include "itchl3/frame_reader.hpp"
#include "itchl3/gzip_reader.hpp"
#include "synth.hpp"

namespace {

using namespace itchl3;
using namespace itchl3::test;

using Frame = std::tuple<std::uint64_t, Bytes>;

// A stream of frames of many lengths, an end frame among them.
Stream sample_stream() {
  Stream s;
  s.system_event('O', 1).directory(1, "AAPL", 2).add(1, 10, 'B', 100, 1'500'000, 3);
  s.replace(1, 10, 11, 50, 1'499'900, 4).trade(1, 5).cancel(1, 11, 10, 6).del(1, 11, 7);
  s.end_frame();
  return s;
}

// The frames of a byte string, found without FrameReader.
std::vector<Frame> reference_frames(const Bytes& b) {
  std::vector<Frame> out;
  for (std::size_t pos = 0; pos + 2 <= b.size();) {
    const std::size_t len = (std::size_t{b[pos]} << 8) | b[pos + 1];
    out.emplace_back(pos, Bytes(b.begin() + static_cast<std::ptrdiff_t>(pos + 2),
                                b.begin() + static_cast<std::ptrdiff_t>(pos + 2 + len)));
    pos += 2 + len;
  }
  return out;
}

template <class Source>
std::vector<Frame> read_all(Source& src, std::size_t block) {
  FrameReader<Source> reader(src, block);
  std::vector<Frame> out;
  while (reader.next_block(
      [&](std::uint64_t off, Payload p) { out.emplace_back(off, Bytes(p.begin(), p.end())); })) {
  }
  return out;
}

TEST(FrameReader, CarriesFramesAcrossEveryBlockBoundary) {
  const Bytes b = sample_stream().bytes;
  const auto expected = reference_frames(b);
  ASSERT_EQ(expected.size(), 8u);
  // Every block size up to the stream's length puts a block boundary at every byte position.
  for (std::size_t block = 1; block <= b.size(); ++block) {
    MemorySource src(b.data(), b.size());
    EXPECT_EQ(read_all(src, block), expected) << "block " << block;
  }
}

// Fed in two pieces cut at every byte position, and one byte at a time, the push parser gives the
// frames and offsets of the pull reader; a stream cut inside a frame fails at finish().
TEST(FrameParser, GivesTheFramesOfThePullReaderHoweverTheBytesArrive) {
  const Bytes b = sample_stream().bytes;
  const auto expected = reference_frames(b);
  const auto parse = [&](const std::vector<std::size_t>& cuts) {
    FrameParser parser;
    std::vector<Frame> out;
    std::size_t from = 0;
    for (const std::size_t to : cuts) {
      parser.feed(Payload(b.data() + from, to - from), [&](std::uint64_t off, Payload p) {
        out.emplace_back(off, Bytes(p.begin(), p.end()));
      });
      from = to;
    }
    parser.finish();
    EXPECT_EQ(parser.stream_bytes(), b.size());
    return out;
  };
  for (std::size_t cut = 0; cut <= b.size(); ++cut) {
    EXPECT_EQ(parse({cut, b.size()}), expected) << "cut " << cut;
  }
  std::vector<std::size_t> every_byte(b.size());
  for (std::size_t i = 0; i < b.size(); ++i) every_byte[i] = i + 1;
  EXPECT_EQ(parse(every_byte), expected);

  FrameParser parser;
  parser.feed(Payload(b.data(), b.size() - 1), [](std::uint64_t, Payload) {});
  EXPECT_THROW(parser.finish(), TruncatedStream);
}

// Frames of the longest length, 65,535 bytes: the reader carries them across blocks of several
// sizes, and the parser completes them from pieces of several sizes.
TEST(Framing, CarriesFramesOfTheLongestLength) {
  Bytes longest(65'535);
  for (std::size_t i = 0; i < longest.size(); ++i) longest[i] = static_cast<std::uint8_t>(i * 7);
  longest[0] = 'A';  // a known type, so that the readers pass the frame on (D048)
  Stream s;
  s.frame(longest).system_event('O').frame(longest);
  const Bytes& b = s.bytes;
  const auto expected = reference_frames(b);
  ASSERT_EQ(expected.size(), 3u);
  for (const std::size_t block : {4'096u, 65'536u, 65'537u, 70'000u}) {
    MemorySource src(b.data(), b.size());
    EXPECT_EQ(read_all(src, block), expected) << "block " << block;
  }
  for (const std::size_t piece : {1u, 2u, 3u, 100u, 4'096u, 65'536u, 65'537u, 70'000u}) {
    FrameParser parser;
    std::vector<Frame> out;
    for (std::size_t from = 0; from < b.size(); from += piece) {
      parser.feed(
          Payload(b.data() + from, std::min(piece, b.size() - from)),
          [&](std::uint64_t off, Payload p) { out.emplace_back(off, Bytes(p.begin(), p.end())); });
    }
    parser.finish();
    EXPECT_EQ(out, expected) << "piece " << piece;
  }
}

// A frame whose type is outside SPEC.md section 4 is skipped by its length and counted by its type
// byte, at every block boundary and however the bytes arrive; the end frame and a known type of a
// wrong length are passed on (D048).
TEST(Framing, SkipsAndCountsFramesOfAnUnknownType) {
  Stream s;
  s.system_event('O');
  const std::uint64_t first = s.bytes.size();
  s.frame(message('Z', 48, 1, 0)).add(1, 10, 'B', 100, 1'000'000).frame(Bytes{0x00});
  s.frame(message('A', 35, 1, 0)).frame(message('Z', 12, 1, 0)).end_frame();
  const Bytes& b = s.bytes;
  std::vector<Frame> expected;
  for (const Frame& f : reference_frames(b)) {
    const Bytes& p = std::get<1>(f);
    if (p.empty() || kMessageLength[p[0]] != 0) expected.push_back(f);
  }
  ASSERT_EQ(expected.size(), 4u);
  const auto counted = [&](const UnknownTypes& u) {
    EXPECT_EQ(u.frames, 3u);
    EXPECT_EQ(u.counts['Z'], 2u);
    EXPECT_EQ(u.counts[0], 1u);
    EXPECT_EQ(u.first_offset, first);
  };
  for (std::size_t block = 1; block <= b.size(); ++block) {
    MemorySource src(b.data(), b.size());
    FrameReader<MemorySource> reader(src, block);
    std::vector<Frame> out;
    while (reader.next_block(
        [&](std::uint64_t off, Payload p) { out.emplace_back(off, Bytes(p.begin(), p.end())); })) {
    }
    EXPECT_EQ(out, expected) << "block " << block;
    counted(reader.unknown_types());
  }
  for (std::size_t cut = 0; cut <= b.size(); ++cut) {
    FrameParser parser;
    std::vector<Frame> out;
    const auto take = [&](std::uint64_t off, Payload p) {
      out.emplace_back(off, Bytes(p.begin(), p.end()));
    };
    parser.feed(Payload(b.data(), cut), take);
    parser.feed(Payload(b.data() + cut, b.size() - cut), take);
    parser.finish();
    EXPECT_EQ(out, expected) << "cut " << cut;
    counted(parser.unknown_types());
  }
}

TEST(FrameReader, FillThenParseGivesWhatNextBlockGives) {
  const Bytes b = sample_stream().bytes;
  const auto expected = reference_frames(b);
  for (std::size_t block = 1; block <= b.size(); ++block) {
    MemorySource src(b.data(), b.size());
    FrameReader<MemorySource> reader(src, block);
    std::vector<Frame> out;
    while (reader.fill() > 0) {
      reader.parse(
          [&](std::uint64_t off, Payload p) { out.emplace_back(off, Bytes(p.begin(), p.end())); });
    }
    EXPECT_EQ(out, expected) << "block " << block;
    EXPECT_EQ(reader.stream_bytes(), b.size()) << "block " << block;
  }
  MemorySource cut(b.data(), b.size() - 1);
  FrameReader<MemorySource> reader(cut, 16);
  EXPECT_THROW(while (reader.fill() > 0) reader.parse([](std::uint64_t, Payload) {}),
               TruncatedStream);
}

TEST(FrameReader, ReportsAStreamEndingInsideAFrame) {
  const Bytes full = sample_stream().bytes;
  const auto frames = reference_frames(full);
  for (std::size_t cut = 1; cut < full.size(); ++cut) {
    bool at_boundary = false;
    for (const auto& [off, payload] : frames) at_boundary |= (off == cut);
    if (at_boundary) continue;
    MemorySource src(full.data(), cut);
    EXPECT_THROW(read_all(src, 16), TruncatedStream) << "cut " << cut;
  }
}

TEST(GzipReader, ReadsEveryMemberWithFramesSplitAnywhere) {
  Stream s;
  for (std::uint64_t i = 0; i < 2000; ++i)
    s.add(1, i + 1, 'S', 100, 1'000'000 + 100 * static_cast<std::uint32_t>(i % 50));
  const auto expected = reference_frames(s.bytes);
  for (const std::size_t members : {1u, 2u, 7u}) {
    TempFile f(gzip(s.bytes, members));
    for (const std::size_t block : {1u, 37u, 4096u, 1u << 20}) {
      GzipReader gz(f.path());
      EXPECT_EQ(read_all(gz, block), expected) << members << " members, block " << block;
      EXPECT_EQ(gz.members(), members);
    }
  }
}

TEST(GzipReader, RejectsADamagedTrailer) {
  const Bytes plain = sample_stream().bytes;
  const Bytes good = gzip(plain);
  // The trailer is CRC-32 (4 bytes) then the length modulo 2^32 (4 bytes).
  for (const std::size_t from_end : {8u, 5u, 4u, 1u}) {
    Bytes bad = good;
    bad[bad.size() - from_end] ^= 0x01;
    TempFile f(bad);
    GzipReader gz(f.path());
    EXPECT_THROW(read_all(gz, 64), GzipError) << "byte " << from_end << " from the end";
  }
}

TEST(GzipReader, RejectsATruncatedFile) {
  const Bytes good = gzip(sample_stream().bytes, 2);
  for (const std::size_t keep :
       {good.size() - 1, good.size() - 8, good.size() / 2, std::size_t{10}}) {
    TempFile f(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(keep)));
    GzipReader gz(f.path());
    EXPECT_THROW(read_all(gz, 64), GzipError) << "kept " << keep << " bytes";
  }
}

TEST(GzipReader, RejectsBytesAfterTheLastMember) {
  Bytes data = gzip(sample_stream().bytes);
  data.push_back(0x00);
  TempFile f(data);
  GzipReader gz(f.path());
  EXPECT_THROW(read_all(gz, 64), GzipError);
}

TEST(GzipReader, RejectsAnEmptyFile) {
  TempFile f(Bytes{});
  GzipReader gz(f.path());
  EXPECT_THROW(read_all(gz, 64), GzipError);
}

// A file that does not start with the gzip magic bytes 1f 8b is read as the stream itself.
TEST(GzipReader, ReadsAPlainFileAsTheStreamItHolds) {
  const Bytes plain = sample_stream().bytes;
  ASSERT_NE(plain[0], 0x1f);
  TempFile f(plain);
  for (const std::size_t block : {1u, 37u, 4096u, 1u << 20}) {
    GzipReader gz(f.path());
    EXPECT_EQ(read_all(gz, block), reference_frames(plain)) << "block " << block;
    EXPECT_EQ(gz.members(), 0u);
    EXPECT_EQ(gz.compressed_bytes(), plain.size());
  }
}

// A plain file cut inside a frame stops with the error and offset of the gzip file of its bytes.
TEST(GzipReader, APlainFileCutInsideAFrameStopsAsItsGzipFileDoes) {
  Bytes cut = sample_stream().bytes;
  cut.resize(cut.size() - 5);
  const auto stop = [](const Bytes& file) -> std::string {
    TempFile f(file);
    GzipReader gz(f.path());
    try {
      read_all(gz, 64);
    } catch (const TruncatedStream& e) {
      return e.what();
    }
    return "no error";
  };
  EXPECT_EQ(stop(cut), stop(gzip(cut)));
  EXPECT_NE(stop(cut).find("stream ends inside the frame"), std::string::npos);
}

}  // namespace
