// HugeMemory's mapping (arena.hpp), compiled into the book's library so that no installed header
// includes windows.h or sys/mman.h (D046).
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>

#include <cerrno>
#include <cstring>
#endif

#include <algorithm>
#include <cstdint>
#include <string>

#include "itchl3/arena.hpp"

namespace itchl3 {

HugeMemory::HugeMemory(const char* what, std::size_t bytes, bool prefault,
                       [[maybe_unused]] std::size_t small_pages)
    : size_((bytes + kAlign - 1) / kAlign * kAlign), prefault_(prefault) {
#ifdef _WIN32
  data_ = static_cast<std::byte*>(
      ::VirtualAlloc(nullptr, size_, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
  if (data_ == nullptr) {
    const unsigned long error = ::GetLastError();
    throw CapacityError("cannot allocate " + std::to_string(size_) + " bytes for the " + what +
                        ": error " + std::to_string(error));
  }
#else
  void* p =
      ::mmap(nullptr, size_ + kAlign, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) {
    throw CapacityError("cannot map " + std::to_string(size_ + kAlign) + " bytes for the " + what +
                        ": " + std::strerror(errno));
  }
  auto* raw = static_cast<std::byte*>(p);
  const std::size_t lead = (kAlign - reinterpret_cast<std::uintptr_t>(raw) % kAlign) % kAlign;
  if (lead > 0) ::munmap(raw, lead);
  ::munmap(raw + lead + size_, kAlign - lead);
  data_ = raw + lead;
#ifdef MADV_HUGEPAGE
  // Advice: refused, the memory works on the system's pages.
  small_pages = prefault_ ? 0 : (std::min)(small_pages, size_);
  ::madvise(data_, small_pages, MADV_NOHUGEPAGE);
  ::madvise(data_ + small_pages, size_ - small_pages, MADV_HUGEPAGE);
#endif
#endif
}

HugeMemory::~HugeMemory() {
#ifdef _WIN32
  if (data_ != nullptr) ::VirtualFree(data_, 0, MEM_RELEASE);
#else
  if (data_ != nullptr) ::munmap(data_, size_);
#endif
}

}  // namespace itchl3
