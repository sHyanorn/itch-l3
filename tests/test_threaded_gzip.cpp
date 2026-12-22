#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iterator>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "itchl3/gzip_reader.hpp"
#include "synth.hpp"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// After windows.h, whose types it needs.
#include <tlhelp32.h>
#else
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fstream>
#endif
#ifdef __linux__
#include <pthread.h>
#include <sched.h>

#include <filesystem>
#include <future>
#endif

namespace {

using namespace itchl3;
using namespace itchl3::test;

Bytes random_bytes(std::size_t n) {
  std::mt19937 random(52);
  Bytes out(n);
  for (std::uint8_t& b : out) b = static_cast<std::uint8_t>(random());
  return out;
}

// Reads blocks of out's size until the reader has started its thread, if it starts one.
void read_past_the_start(ThreadedGzipReader& gz, Bytes& out) {
  for (std::size_t k = 0; k <= ThreadedGzipReader::kFirst; ++k) {
    ASSERT_EQ(gz.read(out.data(), out.size()), out.size());
  }
}

// Each read of a file until two after the first that gave no bytes: the bytes or the error's text,
// then members() and compressed_bytes() after it.
using Trace = std::vector<std::tuple<Bytes, std::string, std::uint64_t, std::uint64_t>>;

template <class Reader>
Trace trace(const std::string& path, std::size_t cap) {
  Reader gz(path);
  Trace out;
  for (int after = 0; after < 3;) {
    Bytes block(cap);
    std::string error;
    try {
      block.resize(gz.read(block.data(), cap));
    } catch (const GzipError& e) {
      block.clear();
      error = e.what();
    }
    if (block.empty()) ++after;
    out.emplace_back(std::move(block), std::move(error), gz.members(), gz.compressed_bytes());
  }
  return out;
}

void expect_same(const Bytes& file, std::size_t cap, const std::string& what) {
  const TempFile f(file);
  EXPECT_EQ(trace<ThreadedGzipReader>(f.path(), cap), trace<GzipReader>(f.path(), cap))
      << what << ", cap " << cap;
}

// The whole file, the file cut at each byte and with a bit of each byte flipped, of one member and
// of three, and the inputs that are not gzip.
TEST(ThreadedGzipReader, GivesEveryBlockErrorAndCountOfGzipReader) {
  Stream s;
  for (std::uint64_t i = 0; i < 40; ++i) s.add(1, i + 1, 'B', 100, 1'000'000);
  for (const std::size_t members : {1u, 3u}) {
    const Bytes good = gzip(s.bytes, members);
    for (const std::size_t cap : {64u, 8192u}) {
      expect_same(good, cap, std::to_string(members) + " members");
      for (std::size_t i = 0; i < good.size(); ++i) {
        const auto at = static_cast<std::ptrdiff_t>(i);
        expect_same(Bytes(good.begin(), good.begin() + at), cap, "cut at " + std::to_string(i));
        Bytes bad = good;
        bad[i] ^= static_cast<std::uint8_t>(1u << (i % 8));
        expect_same(bad, cap, "bit flipped in byte " + std::to_string(i));
      }
    }
  }
  Bytes trailing = gzip(s.bytes);
  trailing.push_back(0x00);
  expect_same(trailing, 64, "a byte after the last member");
  expect_same(s.bytes, 64, "plain");
  expect_same(Bytes{}, 64, "empty");
}

// Data that does not compress takes many reads of the file, so the counts differ from block to
// block, and a reader that ran ahead without keeping them would show its own.
TEST(ThreadedGzipReader, GivesTheFileBytesReadAsOfEachBlock) {
  const Bytes data = random_bytes((std::size_t{5} << 20) + 12'345);
  Bytes file = gzip(data, 2);
  expect_same(file, std::size_t{1} << 20, "whole");
  expect_same(file, 300'000, "whole");
  file[file.size() / 3 * 2] ^= 0x10;
  expect_same(file, 300'000, "flipped");
  file.resize(file.size() / 2);
  expect_same(file, 300'000, "cut");
}

TEST(ThreadedGzipReader, RefusesAnotherCapWhileTheThreadRuns) {
  const TempFile f(gzip(random_bytes(std::size_t{1} << 20)));
  ThreadedGzipReader gz(f.path());
  Bytes out(4096);
  read_past_the_start(gz, out);
  EXPECT_THROW(gz.read(out.data(), 4095), std::invalid_argument);
}

// Dropped before the thread starts, while it unpacks, while it waits for a free block, and after
// the end. A thread left behind would read freed memory, and a lost wake-up would hang.
TEST(ThreadedGzipReader, StopsItsThreadWhenDropped) {
  const TempFile f(gzip(random_bytes(std::size_t{1} << 20)));
  Bytes out(4096);
  for (int i = 0; i < 200; ++i) {
    ThreadedGzipReader gz(f.path());
    for (int k = 0; k < i % 8; ++k) gz.read(out.data(), out.size());
  }
  {
    ThreadedGzipReader gz(f.path());
    read_past_the_start(gz, out);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  ThreadedGzipReader gz(f.path());
  while (gz.read(out.data(), out.size()) > 0) {
  }
}

#ifndef _WIN32
// A process is forked while the reader's two threads pass blocks of a byte, so that one of them
// often holds the mutex, and drops its copy of the reader.
TEST(ThreadedGzipReader, IsDroppedInAForkedProcess) {
  const TempFile f(gzip(random_bytes(std::size_t{4} << 20)));
  auto gz = std::make_unique<ThreadedGzipReader>(f.path());
  Bytes out(1);
  read_past_the_start(*gz, out);
  std::atomic<bool> stop = false;
  std::thread caller([&] {
    std::uint8_t byte = 0;
    while (!stop && gz->read(&byte, 1) > 0) {
    }
  });
  int ended = 0;
  constexpr int kForks = 50;
  for (int i = 0; i < kForks; ++i) {
    const pid_t child = fork();
    if (child == 0) {
      alarm(5);  // ends a child that waits for ever
      gz.reset();
      _exit(0);
    }
    int status = -1;
    waitpid(child, &status, 0);
    if (status == 0) ++ended;
    if (status != 0) break;
  }
  stop = true;
  caller.join();
  EXPECT_EQ(ended, kForks);
}

// A signal to the process that the program's thread has blocked stays pending for it. The reader's
// thread started before the block, so it did not inherit it.
TEST(ThreadedGzipReader, LeavesSignalsToTheProgram) {
  struct sigaction handler{};
  struct sigaction before{};
  handler.sa_handler = [](int) {};
  ASSERT_EQ(sigaction(SIGUSR1, &handler, &before), 0);
  const TempFile f(gzip(random_bytes(std::size_t{1} << 20)));
  ThreadedGzipReader gz(f.path());
  Bytes out(4096);
  read_past_the_start(gz, out);
  sigset_t usr1;
  sigset_t old;
  sigemptyset(&usr1);
  sigaddset(&usr1, SIGUSR1);
  ASSERT_EQ(pthread_sigmask(SIG_BLOCK, &usr1, &old), 0);
  EXPECT_EQ(sigismember(&old, SIGUSR1), 0) << "the caller's mask is as it was";
  ASSERT_EQ(kill(getpid(), SIGUSR1), 0);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  sigset_t pending;
  ASSERT_EQ(sigpending(&pending), 0);
  EXPECT_EQ(sigismember(&pending, SIGUSR1), 1);
  pthread_sigmask(SIG_SETMASK, &old, nullptr);  // the handler takes it now
  sigaction(SIGUSR1, &before, nullptr);
}

pthread_t program;                 // NOLINT(*-avoid-non-const-global-variables)
volatile std::sig_atomic_t stray;  // NOLINT(*-avoid-non-const-global-variables)

// Signals come in pairs while readers start their threads, and the handler takes some time, so that
// the second finds the program's thread busy with the first and goes to any other that takes it. A
// reader's thread that did so for a moment would be caught by chance, so many are started; one that
// never does cannot fail here.
TEST(ThreadedGzipReader, TakesNoSignalAsItsThreadStarts) {
  program = pthread_self();
  stray = 0;
  struct sigaction handler{};
  struct sigaction before{};
  handler.sa_handler = [](int) {
    if (pthread_self() != program) stray = 1;
    for (int i = 0; i < 5'000; ++i) static_cast<void>(stray);  // volatile, so it takes its time
  };
  ASSERT_EQ(sigaction(SIGUSR1, &handler, &before), 0);
  sigset_t all;
  sigset_t old;
  sigfillset(&all);
  std::atomic<bool> stop = false;
  pthread_sigmask(SIG_SETMASK, &all, &old);  // for the sender, which inherits it
  std::thread sender([&stop] {
    while (!stop) {
      kill(getpid(), SIGUSR1);
      kill(getpid(), SIGUSR1);
      std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
  });
  pthread_sigmask(SIG_SETMASK, &old, nullptr);
  const TempFile f(gzip(random_bytes(std::size_t{1} << 17)));
  Bytes out(4096);
  for (int i = 0; i < 1'000 && stray == 0; ++i) {
    ThreadedGzipReader gz(f.path());
    read_past_the_start(gz, out);
  }
  stop = true;
  sender.join();
  EXPECT_EQ(stray, 0);
  sigaction(SIGUSR1, &before, nullptr);
}
#endif

#if defined(__linux__) || defined(_WIN32)
#ifdef __linux__
std::ptrdiff_t threads_listed() {
  return std::distance(std::filesystem::directory_iterator("/proc/self/task"),
                       std::filesystem::directory_iterator{});
}

// Holds the process to the first CPU it may use, until it goes.
class OneCpu {
 public:
  OneCpu() {
    sched_getaffinity(0, sizeof all_, &all_);
    std::size_t first = 0;
    while (!CPU_ISSET(first, &all_)) ++first;
    cpu_set_t one;
    CPU_ZERO(&one);
    CPU_SET(first, &one);
    sched_setaffinity(0, sizeof one, &one);
  }
  ~OneCpu() { sched_setaffinity(0, sizeof all_, &all_); }
  OneCpu(const OneCpu&) = delete;
  OneCpu& operator=(const OneCpu&) = delete;
  OneCpu(OneCpu&&) = delete;
  OneCpu& operator=(OneCpu&&) = delete;
  bool was_one() const { return CPU_COUNT(&all_) == 1; }

 private:
  cpu_set_t all_{};
};
#else
std::ptrdiff_t threads_listed() {
  const HANDLE all = ::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  std::ptrdiff_t n = 0;
  THREADENTRY32 entry{};
  entry.dwSize = sizeof entry;
  for (BOOL more = ::Thread32First(all, &entry); more != 0; more = ::Thread32Next(all, &entry)) {
    if (entry.th32OwnerProcessID == ::GetCurrentProcessId()) ++n;
  }
  ::CloseHandle(all);
  return n;
}

class OneCpu {
 public:
  OneCpu() {
    DWORD_PTR machine = 0;
    ::GetProcessAffinityMask(::GetCurrentProcess(), &all_, &machine);
    ::SetProcessAffinityMask(::GetCurrentProcess(), all_ & (~all_ + 1));
  }
  ~OneCpu() { ::SetProcessAffinityMask(::GetCurrentProcess(), all_); }
  OneCpu(const OneCpu&) = delete;
  OneCpu& operator=(const OneCpu&) = delete;
  OneCpu(OneCpu&&) = delete;
  OneCpu& operator=(OneCpu&&) = delete;
  bool was_one() const { return (all_ & (all_ - 1)) == 0; }

 private:
  DWORD_PTR all_ = 0;
};
#endif

// The number of the process's threads, once it has stood for 50 ms: one that was joined may be
// listed a moment longer.
std::ptrdiff_t threads() {
  for (std::ptrdiff_t last = -1;;) {
    const std::ptrdiff_t now = threads_listed();
    if (now == last) return now;
    last = now;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}

// The threads that a reader of the file has added once it would have started one.
std::ptrdiff_t added_threads(const std::string& path) {
  const std::ptrdiff_t before = threads();
  ThreadedGzipReader gz(path);
  Bytes out(4096);
  for (std::size_t k = 1; k < ThreadedGzipReader::kFirst; ++k) gz.read(out.data(), out.size());
  EXPECT_EQ(threads(), before) << "none for the first blocks";
  EXPECT_EQ(gz.read(out.data(), out.size()), out.size());
  return threads() - before;
}

TEST(ThreadedGzipReader, StartsAThreadOnlyWhereItSavesTime) {
  const Bytes data = random_bytes(std::size_t{1} << 20);
  const TempFile file(gzip(data));
  const TempFile plain(data);
  const std::ptrdiff_t added = added_threads(file.path());
  EXPECT_EQ(added_threads(plain.path()), 0);
  const OneCpu one;
  EXPECT_EQ(added, one.was_one() ? 0 : 1);
  EXPECT_EQ(added_threads(file.path()), 0) << "on one CPU";
}
#endif

#ifdef __linux__
// The writer gives what the first read takes and then nothing more. A thread that read ahead would
// wait for it, and the destructor for the thread.
TEST(ThreadedGzipReader, ReadsAPipeInTheCallersThread) {
  const TempFile name(Bytes{});  // for its path
  const std::string fifo = name.path() + ".fifo";
  ASSERT_EQ(mkfifo(fifo.c_str(), 0600), 0);
  const Bytes file = gzip(random_bytes((std::size_t{1} << 20) + 10'000));
  std::promise<void> read;
  std::thread writer([&] {
    std::ofstream f(fifo, std::ios::binary);
    f.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    f.flush();
    read.get_future().wait();
  });
  EXPECT_EQ(added_threads(fifo), 0);
  read.set_value();
  writer.join();
  std::filesystem::remove(fifo);
}

// The next thread asks for a stack that no address space holds.
TEST(ThreadedGzipReader, ReadsInTheCallersThreadWhereNoneCanBeStarted) {
  const Bytes data = random_bytes(std::size_t{1} << 20);
  const TempFile file(gzip(data));
  pthread_attr_t usual;
  pthread_attr_t huge;
  ASSERT_EQ(pthread_getattr_default_np(&usual), 0);
  ASSERT_EQ(pthread_getattr_default_np(&huge), 0);
  ASSERT_EQ(pthread_attr_setstacksize(&huge, std::size_t{1} << 48), 0);
  ASSERT_EQ(pthread_setattr_default_np(&huge), 0);
  EXPECT_THROW(std::thread([] {}).join(), std::system_error);
  sigset_t mask;
  EXPECT_EQ(trace<ThreadedGzipReader>(file.path(), 4096), trace<GzipReader>(file.path(), 4096));
  pthread_sigmask(SIG_SETMASK, nullptr, &mask);
  EXPECT_EQ(sigismember(&mask, SIGUSR1), 0) << "the caller's mask is as it was";
  ASSERT_EQ(pthread_setattr_default_np(&usual), 0);
  pthread_attr_destroy(&usual);
  pthread_attr_destroy(&huge);
}
#endif

}  // namespace
