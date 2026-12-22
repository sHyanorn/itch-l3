#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <bit>
#else
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#endif
#ifdef __linux__
#include <sched.h>
#endif

#include <array>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>

#include "itchl3/gzip_reader.hpp"

namespace itchl3 {

namespace {

bool is_regular(const std::string& path) {
  std::error_code ignored;
  return std::filesystem::is_regular_file(
      std::filesystem::path(std::u8string(path.begin(), path.end())), ignored);
}

// Whether the process may use one CPU only, where the thread would cost time and save none. On
// Linux and Windows hardware_concurrency may count CPUs that the process is not allowed to use;
// macOS has no such limit to ask for.
bool one_cpu() {
#ifdef __linux__
  cpu_set_t cpus;
  return sched_getaffinity(0, sizeof cpus, &cpus) == 0 && CPU_COUNT(&cpus) == 1;
#elif defined(_WIN32)
  DWORD_PTR cpus = 0;
  DWORD_PTR all = 0;
  return ::GetProcessAffinityMask(::GetCurrentProcess(), &cpus, &all) != 0 &&
         std::has_single_bit(cpus);
#else
  return std::thread::hardware_concurrency() == 1;
#endif
}

}  // namespace

struct ThreadedGzipReader::State {
  // What one GzipReader::read gave; its bytes are in the ring.
  struct Block {
    std::size_t size = 0;  // 0 for the end of the input and for an error
    std::uint64_t members = 0;
    std::uint64_t compressed_bytes = 0;
    std::exception_ptr error;
  };

  explicit State(const std::string& file) : path(file), gz(file) {}

  void start(std::size_t cap) {
    started = true;
    if (!gz.gzip() || !is_regular(path) || one_cpu()) return;
    block = cap;
#ifndef _WIN32
    process = getpid();
    descriptor = fileno(gz.file_);
#endif
    filled = taken;
    last.members = gz.members();
    last.compressed_bytes = gz.compressed_bytes();
#ifndef _WIN32
    // The thread starts with this mask, every signal blocked: the program's signals are for its own
    // threads, and one taken in the thread could cut a read short.
    sigset_t all;
    sigset_t callers;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &callers);
#endif
    try {
      bytes = std::make_unique_for_overwrite<std::uint8_t[]>(kBlocks * block);
      thread = std::thread(&State::unpack, this);
    } catch (const std::exception&) {
      bytes.reset();  // no memory or no thread to be had, so the caller reads
    }
#ifndef _WIN32
    pthread_sigmask(SIG_SETMASK, &callers, nullptr);
#endif
  }

  // The thread: one GzipReader::read for each free block, until one gives no bytes.
  void unpack() {
    for (bool more = true; more;) {
      {
        std::unique_lock lock(mutex);
        changed.wait(lock, [this] { return stop || filled - taken < kBlocks; });
        if (stop) return;
      }
      Block& b = blocks[filled % kBlocks];
      try {
        b.size = gz.read(at(filled), block);
      } catch (...) {
        b.size = 0;
        b.error = std::current_exception();
      }
      b.members = gz.members();
      b.compressed_bytes = gz.compressed_bytes();
      more = b.size > 0;
      count(filled);
    }
  }

  std::uint8_t* at(std::uint64_t n) { return bytes.get() + n % kBlocks * block; }

  // Passes a block to the other thread.
  void count(std::uint64_t& blocks_done) {
    {
      const std::lock_guard lock(mutex);
      ++blocks_done;
    }
    changed.notify_one();
  }

  // Whether this process was forked while the thread ran: the thread stayed in the parent, and the
  // mutex and the GzipReader are as it held them at that moment.
  bool forked() const {
#ifdef _WIN32
    return false;
#else
    return thread.joinable() && process != getpid();
#endif
  }

  // Leaves the state in a forked process, where nothing of it can be destroyed safely. The process
  // shares its place in the file with the parent, and stdio moves that place back over the bytes it
  // read ahead when the process exits, so the descriptor is turned to another file first.
  static void leave(std::unique_ptr<State> state) {
#ifndef _WIN32
    const int other = open("/dev/null", O_RDONLY | O_CLOEXEC);
    dup2(other, state->descriptor);
    close(other);
#endif
    [[maybe_unused]] const State* const left = state.release();
  }

  std::string path;
  GzipReader gz;         // the thread's while it runs, else the caller's
  bool started = false;  // or found not to be worth it
  std::thread thread;
#ifndef _WIN32
  pid_t process = 0;    // the one the thread runs in
  int descriptor = -1;  // of the file
#endif
  std::size_t block = 0;
  std::unique_ptr<std::uint8_t[]> bytes;
  std::array<Block, kBlocks> blocks;
  Block last;  // the last block the caller took, with the counts of its own last read before that
  std::mutex mutex;
  std::condition_variable changed;
  // Written under the mutex. Blocks filled - taken are the caller's to read, the others the
  // thread's to fill, so the mutex passes the bytes and the Block as well.
  std::uint64_t filled = 0;  // by the thread
  std::uint64_t taken = 0;   // by the caller, with the full blocks it read before the thread
  bool stop = false;
};

ThreadedGzipReader::ThreadedGzipReader(const std::string& path)
    : state_(std::make_unique<State>(path)) {}

ThreadedGzipReader::~ThreadedGzipReader() {
  if (state_->forked()) {
    State::leave(std::move(state_));
    return;
  }
  if (!state_->thread.joinable()) return;
  {
    const std::lock_guard lock(state_->mutex);
    state_->stop = true;
  }
  state_->changed.notify_one();
  state_->thread.join();
}

std::size_t ThreadedGzipReader::read(std::uint8_t* out, std::size_t cap) {
  if (state_->forked()) {
    auto again = std::make_unique<State>(state_->path);
    for (; again->taken < state_->taken; ++again->taken) again->gz.read(out, cap);
    State::leave(std::exchange(state_, std::move(again)));
  }
  State& s = *state_;
  if (!s.thread.joinable()) {
    const std::size_t n = s.gz.read(out, cap);
    // It unpacks the next block while the caller works on this one.
    if (n == cap && ++s.taken >= kFirst && !s.started) s.start(cap);
    return n;
  }
  if (cap != s.block) throw std::invalid_argument("every read takes the same cap");
  {
    std::unique_lock lock(s.mutex);
    s.changed.wait(lock, [&s] { return s.filled > s.taken; });
  }
  s.last = s.blocks[s.taken % kBlocks];
  if (s.last.size == 0) {
    // The thread's last block. The GzipReader is the caller's again, as its own reads would have
    // left it.
    s.thread.join();
    if (s.last.error) std::rethrow_exception(s.last.error);
    return 0;
  }
  std::memcpy(out, s.at(s.taken), s.last.size);
  s.count(s.taken);
  return s.last.size;
}

bool ThreadedGzipReader::gzip() const noexcept { return state_->gz.gzip(); }

std::uint64_t ThreadedGzipReader::members() const noexcept {
  return state_->thread.joinable() ? state_->last.members : state_->gz.members();
}

std::uint64_t ThreadedGzipReader::compressed_bytes() const noexcept {
  return state_->thread.joinable() ? state_->last.compressed_bytes : state_->gz.compressed_bytes();
}

}  // namespace itchl3
