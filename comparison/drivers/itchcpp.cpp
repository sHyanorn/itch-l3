// bbalouki/itchcpp through the interface its README documents for the full-market book:
// itch::Parser::parse over the bytes, each message passed to itch::book::BookManager::process.

#include <cstddef>
#include <memory>
#include <span>

#include "harness.hpp"
#include "itch/book/book_manager.hpp"
#include "itch/parser.hpp"

namespace {

std::unique_ptr<itch::book::BookManager> manager;
std::unique_ptr<itch::Parser> parser;

std::string setup(const compare::Input&) {
  manager = std::make_unique<itch::book::BookManager>();
  parser = std::make_unique<itch::Parser>();
  return {};
}

std::uint64_t process(const compare::Input& in) {
  const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(in.data), in.size);
  std::uint64_t messages = 0;
  parser->parse(bytes, [&](const itch::Message& m) {
    manager->process(m);
    ++messages;
  });
  return messages;
}

}  // namespace

int main(int argc, char** argv) { return compare::run(argc, argv, {"itchcpp", setup, process}); }
