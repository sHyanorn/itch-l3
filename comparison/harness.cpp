#include "harness.hpp"

#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <exception>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "itchl3/gzip_reader.hpp"

namespace compare {
namespace {

struct Args {
  std::string file, out;
  std::uint64_t stream_bytes = 0, peak = 0, arena_touch_mib = 0;
};

Args parse_args(int argc, char** argv) {
  Args a;
  if (argc < 2) throw std::invalid_argument("no input file");
  a.file = argv[1];
  for (int i = 2; i + 1 < argc; i += 2) {
    const std::string key = argv[i];
    const std::string value = argv[i + 1];
    if (key == "--stream-bytes") {
      a.stream_bytes = std::stoull(value);
    } else if (key == "--out") {
      a.out = value;
    } else if (key == "--peak") {
      a.peak = std::stoull(value);
    } else if (key == "--arena-touch") {
      a.arena_touch_mib = std::stoull(value);
    } else {
      throw std::invalid_argument("unknown option " + key);
    }
  }
  if (argc % 2 != 0) throw std::invalid_argument("an option has no value");
  if (a.stream_bytes == 0 || a.out.empty()) throw std::invalid_argument("--stream-bytes and --out");
  return a;
}

std::uint64_t monotonic_ns() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<std::uint64_t>(t.tv_sec) * 1'000'000'000u +
         static_cast<std::uint64_t>(t.tv_nsec);
}

std::string utc_now() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
  gmtime_r(&t, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}

std::uint64_t resident_bytes() {
  std::ifstream f("/proc/self/statm");
  std::uint64_t size = 0, resident = 0;
  if (!(f >> size >> resident)) throw std::runtime_error("cannot read /proc/self/statm");
  return resident * static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE));
}

// Busy ticks by CPU from /proc/stat: user, nice, system, irq and softirq, as itchl3 bench reads
// them (PROTOCOL.md section 6.7).
std::vector<std::uint64_t> busy_ticks() {
  std::ifstream f("/proc/stat");
  std::vector<std::uint64_t> busy;
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("cpu", 0) != 0 || line.size() < 4 || line[3] < '0' || line[3] > '9') continue;
    std::istringstream in(line.substr(3));
    std::size_t cpu = 0;
    std::uint64_t t[7] = {};
    in >> cpu;
    for (std::uint64_t& v : t) in >> v;
    if (!in) throw std::runtime_error("cannot parse /proc/stat: " + line);
    if (busy.size() <= cpu) busy.resize(cpu + 1);
    busy[cpu] = t[0] + t[1] + t[2] + t[5] + t[6];
  }
  if (busy.empty()) throw std::runtime_error("no CPU lines in /proc/stat");
  return busy;
}

std::vector<unsigned> pinned_cpus() {
  cpu_set_t set;
  CPU_ZERO(&set);
  if (sched_getaffinity(0, sizeof set, &set) != 0) throw std::runtime_error("sched_getaffinity");
  std::vector<unsigned> cpus;
  for (unsigned i = 0; i < CPU_SETSIZE; ++i) {
    if (CPU_ISSET(i, &set)) cpus.push_back(i);
  }
  return cpus;
}

struct Faults {
  std::uint64_t minor, major;
};

Faults faults() {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return {static_cast<std::uint64_t>(u.ru_minflt), static_cast<std::uint64_t>(u.ru_majflt)};
}

std::uint64_t peak_resident_bytes() {
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
  return static_cast<std::uint64_t>(u.ru_maxrss) * 1024;  // Linux reports KiB
}

// Inflates the whole file into one buffer of exactly stream_bytes, the size the correctness run
// reported; a stream of any other length stops the run.
std::unique_ptr<unsigned char[]> load(const std::string& path, std::uint64_t stream_bytes) {
  itchl3::GzipReader gz(path);
  std::unique_ptr<unsigned char[]> buf(new unsigned char[stream_bytes]);
  constexpr std::uint64_t kStep = std::uint64_t{1} << 26;  // GzipReader::read takes 32-bit counts
  std::uint64_t at = 0;
  while (at < stream_bytes) {
    const std::size_t n = gz.read(buf.get() + at, std::min(kStep, stream_bytes - at));
    if (n == 0) break;
    at += n;
  }
  unsigned char extra = 0;
  if (at != stream_bytes || gz.read(&extra, 1) != 0) {
    throw std::runtime_error(path + " does not decompress to --stream-bytes " +
                             std::to_string(stream_bytes) + " bytes");
  }
  return buf;
}

std::uint64_t be(const unsigned char* p, int n) {
  std::uint64_t v = 0;
  for (int i = 0; i < n; ++i) v = (v << 8) | p[i];
  return v;
}

void update_max(std::uint64_t& m, std::uint64_t v) {
  if (v > m) m = v;
}

// Field offsets from TotalView-ITCH 5.0 (SPEC.md section 4): stock locate at 1 in every message;
// A and F: reference at 11, price at 32; U: new reference at 19, price at 31.
FileStats scan(const unsigned char* data, std::size_t size) {
  FileStats s;
  std::size_t pos = 0;
  while (size - pos >= 2) {
    const std::size_t len = be(data + pos, 2);
    if (len == 0) break;  // end frame
    if (len > size - pos - 2)
      throw std::runtime_error("frame cut at offset " + std::to_string(pos));
    const unsigned char* m = data + pos + 2;
    ++s.messages;
    ++s.by_type[m[0]];
    if (len >= 3) update_max(s.max_locate, be(m + 1, 2));
    if ((m[0] == 'A' && len >= 36) || (m[0] == 'F' && len >= 40)) {
      update_max(s.max_new_ref, be(m + 11, 8));
      update_max(s.max_new_price, be(m + 32, 4));
      if (m[0] == 'A') update_max(s.max_add_ref, be(m + 11, 8));
    } else if (m[0] == 'U' && len >= 35) {
      update_max(s.max_new_ref, be(m + 19, 8));
      update_max(s.max_new_price, be(m + 31, 4));
    }
    pos += 2 + len;
  }
  return s;
}

std::string quoted(const std::string& s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) < 0x20) {
      out += ' ';
      continue;
    }
    out += c;
  }
  return out + '"';
}

void write_file(const std::string& path, const std::string& text) {
  std::ofstream f(path);
  f << text;
  if (!f) throw std::runtime_error("cannot write " + path);
}

}  // namespace

int run(int argc, char** argv, const Driver& driver) {
  try {
    const Args a = parse_args(argc, argv);
    const std::string start_utc = utc_now();
    const std::vector<unsigned> pinned = pinned_cpus();

    const std::uint64_t load0 = monotonic_ns();
    const std::unique_ptr<unsigned char[]> bytes = load(a.file, a.stream_bytes);
    Input in;
    in.data = bytes.get();
    in.size = a.stream_bytes;
    in.stats = scan(in.data, in.size);
    in.peak = a.peak;
    in.arena_touch_mib = a.arena_touch_mib;
    const std::uint64_t load_ns = monotonic_ns() - load0;
    const std::uint64_t rss_loaded = resident_bytes();

    std::ostringstream j;
    j << "{\"entry\": " << quoted(driver.name) << ", \"file\": " << quoted(a.file)
      << ", \"stream_bytes\": " << a.stream_bytes << ", \"start_utc\": " << quoted(start_utc)
      << ", \"frames\": " << in.stats.messages << ", \"load_ns\": " << load_ns;

    const std::uint64_t setup0 = monotonic_ns();
    const std::string capacity = driver.setup(in);
    const std::uint64_t setup_ns = monotonic_ns() - setup0;
    if (!capacity.empty()) {
      j << ", \"capacity\": " << quoted(capacity) << "}\n";
      write_file(a.out, j.str());
      std::fprintf(stderr, "%s: not run: %s\n", driver.name, capacity.c_str());
      return kCapacityExit;
    }
    const std::uint64_t rss_built = resident_bytes();

    const std::vector<std::uint64_t> busy0 = busy_ticks();
    const Faults f0 = faults();
    const std::uint64_t t0 = monotonic_ns();
    const std::uint64_t messages = driver.process(in);
    const std::uint64_t t1 = monotonic_ns();
    const Faults f1 = faults();
    const std::vector<std::uint64_t> busy1 = busy_ticks();

    std::uint64_t other_busy = 0;
    for (std::size_t cpu = 0; cpu < busy1.size() && cpu < busy0.size(); ++cpu) {
      bool mine = false;
      for (const unsigned p : pinned) mine = mine || p == cpu;
      if (!mine) other_busy += busy1[cpu] - busy0[cpu];
    }
    const std::uint64_t ns = t1 - t0;
    __extension__ using u128 = unsigned __int128;
    const std::uint64_t rate =
        ns == 0 ? 0 : static_cast<std::uint64_t>(u128{messages} * 1'000'000'000u / ns);

    j << ", \"setup_ns\": " << setup_ns << ", \"messages\": " << messages << ", \"ns\": " << ns
      << ", \"messages_per_second\": " << rate << ", \"memory\": {\"input_bytes\": " << in.size
      << ", \"resident_after_load\": " << rss_loaded << ", \"resident_after_setup\": " << rss_built
      << ", \"peak_resident\": " << peak_resident_bytes()
      << "}, \"faults\": {\"minor\": " << f1.minor - f0.minor
      << ", \"major\": " << f1.major - f0.major << "}, \"vcpus\": {\"pinned\": [";
    for (std::size_t i = 0; i < pinned.size(); ++i) j << (i ? ", " : "") << pinned[i];
    j << "], \"other_busy_ticks\": " << other_busy
      << ", \"ticks_per_second\": " << sysconf(_SC_CLK_TCK) << ", \"run_ns\": " << ns
      << "}, \"end_utc\": " << quoted(utc_now()) << "}\n";
    write_file(a.out, j.str());
    return 0;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s: %s\n", driver.name, e.what());
    return 1;
  }
}

}  // namespace compare
