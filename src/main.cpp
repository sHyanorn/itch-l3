#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include <string>
#include <vector>

#include "itchl3/app.hpp"

int main(int argc, char** argv) {
#ifdef _WIN32
  // The report on standard output is the bytes of the one written to a file, "\n" and all.
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  const std::vector<std::string> args(argv + 1, argv + argc);
  return itchl3::run_app(args, itchl3::default_context());
}
