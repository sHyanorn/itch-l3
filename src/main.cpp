#include <string>
#include <vector>

#include "itchl3/app.hpp"

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);
  return itchl3::run_app(args, itchl3::default_context());
}
