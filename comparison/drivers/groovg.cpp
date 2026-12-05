// groovg/itch-book through the interface its README documents for C++: itch::parse over the
// bytes, into the default itch::BookManager<>.

#include <cstddef>
#include <memory>
#include <span>

#include "harness.hpp"
#include "itch/book_manager.hpp"
#include "itch/parser.hpp"

namespace {

std::unique_ptr<itch::BookManager<>> books;

std::string setup(const compare::Input&) {
  books = std::make_unique<itch::BookManager<>>();
  return {};
}

// Frames of an unknown type or a wrong length are skipped and counted apart by itch::parse; only
// the messages it applied are reported.
std::uint64_t process(const compare::Input& in) {
  const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(in.data), in.size);
  return itch::parse(bytes, *books).messages;
}

}  // namespace

int main(int argc, char** argv) { return compare::run(argc, argv, {"groovg", setup, process}); }
