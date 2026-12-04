#include "itchl3/sha256.hpp"

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <stdexcept>
#include <vector>

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): POSIX declares it so
extern char** environ;

namespace itchl3 {

namespace {

// Absolute paths, so that nothing earlier on PATH can stand in for the tools.
constexpr const char* kHead = "/usr/bin/head";
constexpr const char* kSha256sum = "/usr/bin/sha256sum";

[[noreturn]] void fail(const std::string& what) {
  throw std::runtime_error("sha256: " + what + ": " + std::strerror(errno));
}

// Closes its descriptors and reaps its children on every exit path; a child not yet waited for
// is killed first, so an error never leaves a process blocked on a pipe.
struct Resources {
  Resources() = default;
  Resources(const Resources&) = delete;
  Resources& operator=(const Resources&) = delete;
  Resources(Resources&&) = delete;
  Resources& operator=(Resources&&) = delete;
  std::vector<int> fds;
  std::vector<pid_t> children;
  ~Resources() {
    for (const int fd : fds) close(fd);
    for (const pid_t pid : children) {
      kill(pid, SIGKILL);
      while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
      }
    }
  }
  void keep(int fd) { fds.push_back(fd); }
  void close_now(int fd) {
    close(fd);
    std::erase(fds, fd);
  }
  // Waits for a child and returns its exit status, or 128 + signal.
  int wait(pid_t pid) {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
      if (errno != EINTR) fail("waitpid");
    }
    std::erase(children, pid);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
  }
};

// Starts the program at args[0] with the given descriptors as standard input and output.
pid_t spawn(Resources& res, std::vector<std::string> args, int in_fd, int out_fd) {
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, in_fd, STDIN_FILENO);
  posix_spawn_file_actions_adddup2(&actions, out_fd, STDOUT_FILENO);
  std::vector<char*> argv;
  argv.reserve(args.size() + 1);
  for (auto& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int rc = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), environ);
  posix_spawn_file_actions_destroy(&actions);
  if (rc != 0) {
    errno = rc;
    fail("cannot start " + args[0]);
  }
  res.children.push_back(pid);
  return pid;
}

bool is_digest_line(const std::string& out) {
  if (out.size() != 64 + 4 || out.compare(64, 4, "  -\n") != 0) return false;
  for (std::size_t i = 0; i < 64; ++i) {
    const char c = out[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

}  // namespace

std::string sha256_file(const std::string& path, std::uint64_t limit) {
  Resources res;
  const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (file < 0) fail("cannot open " + path);
  res.keep(file);
  int result[2];
  if (pipe2(result, O_CLOEXEC) != 0) fail("pipe");
  res.keep(result[0]);
  res.keep(result[1]);

  // sha256sum reads either the file or, for a prefix, the output of head -c LIMIT.
  pid_t head = -1;
  int sum_in = file;
  if (limit != UINT64_MAX) {
    int link[2];
    if (pipe2(link, O_CLOEXEC) != 0) fail("pipe");
    res.keep(link[0]);
    res.keep(link[1]);
    head = spawn(res, {kHead, "-c", std::to_string(limit)}, file, link[1]);
    res.close_now(link[1]);
    sum_in = link[0];
  }
  const pid_t sum = spawn(res, {kSha256sum, "-"}, sum_in, result[1]);
  res.close_now(result[1]);  // the parent never writes, so it receives no SIGPIPE

  std::string out;
  char buf[256];
  for (ssize_t n = 0; (n = read(result[0], buf, sizeof buf)) != 0;) {
    if (n < 0) {
      if (errno == EINTR) continue;
      fail("read");
    }
    out.append(buf, static_cast<std::size_t>(n));
  }

  const int head_status = head >= 0 ? res.wait(head) : 0;
  const int sum_status = res.wait(sum);
  if (head_status != 0 || sum_status != 0) {
    throw std::runtime_error("sha256: " + path + ": head exited with " +
                             std::to_string(head_status) + ", sha256sum with " +
                             std::to_string(sum_status) + ", expected 0 for both");
  }
  if (!is_digest_line(out)) {
    throw std::runtime_error(
        "sha256: " + path +
        ": sha256sum printed something other than '<64 hex digits>  -': " + out);
  }
  return out.substr(0, 64);
}

}  // namespace itchl3
