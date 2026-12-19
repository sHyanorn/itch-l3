#include "alloc_counter.hpp"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>

#ifdef _WIN32
#include <malloc.h>

// MSVC's linker has no --wrap: on Windows, operator new is counted and the C functions are not.
namespace {
void* real_malloc(std::size_t size) { return std::malloc(size); }
void* real_aligned_alloc(std::size_t align, std::size_t size) {
  return _aligned_malloc(size, align);
}
void aligned_free(void* p) { _aligned_free(p); }
}  // namespace
#else
// The test executable is linked with --wrap for the C allocation functions (CMakeLists.txt), so
// calls to them from this program and its static libraries, zlib among them, arrive here.
// NOLINTBEGIN(bugprone-reserved-identifier): the names --wrap gives the wrapped functions
extern "C" {
void* __real_malloc(std::size_t);
void* __real_calloc(std::size_t, std::size_t);
void* __real_realloc(void*, std::size_t);
void* __real_aligned_alloc(std::size_t, std::size_t);
int __real_posix_memalign(void**, std::size_t, std::size_t);
}

namespace {
void* real_malloc(std::size_t size) { return __real_malloc(size); }
void* real_aligned_alloc(std::size_t align, std::size_t size) {
  return __real_aligned_alloc(align, size);
}
void aligned_free(void* p) { std::free(p); }
}  // namespace
#endif

namespace {

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): what the wrappers count
std::atomic<std::uint64_t> g_allocations{0};

void count() noexcept { g_allocations.fetch_add(1, std::memory_order_relaxed); }

void* counted_alloc(std::size_t size) {
  count();
  if (void* p = real_malloc(size == 0 ? 1 : size)) return p;
  throw std::bad_alloc{};
}

void* counted_aligned_alloc(std::size_t size, std::align_val_t align) {
  count();
  const auto a = static_cast<std::size_t>(align);
  if (size > SIZE_MAX - a) throw std::bad_alloc{};
  const std::size_t rounded = (size + a - 1) / a * a;
  if (void* p = real_aligned_alloc(a, rounded == 0 ? a : rounded)) return p;
  throw std::bad_alloc{};
}

}  // namespace

#ifndef _WIN32
extern "C" {
void* __wrap_malloc(std::size_t size) {
  count();
  return __real_malloc(size);
}
void* __wrap_calloc(std::size_t n, std::size_t size) {
  count();
  return __real_calloc(n, size);
}
void* __wrap_realloc(void* p, std::size_t size) {
  count();
  return __real_realloc(p, size);
}
void* __wrap_aligned_alloc(std::size_t align, std::size_t size) {
  count();
  return __real_aligned_alloc(align, size);
}
int __wrap_posix_memalign(void** p, std::size_t align, std::size_t size) {
  count();
  return __real_posix_memalign(p, align, size);
}
}
// NOLINTEND(bugprone-reserved-identifier)
#endif

namespace itchl3::test {

std::uint64_t allocation_count() noexcept { return g_allocations.load(std::memory_order_relaxed); }

}  // namespace itchl3::test

void* operator new(std::size_t size) { return counted_alloc(size); }
void* operator new[](std::size_t size) { return counted_alloc(size); }
void* operator new(std::size_t size, std::align_val_t a) { return counted_aligned_alloc(size, a); }
void* operator new[](std::size_t size, std::align_val_t a) {
  return counted_aligned_alloc(size, a);
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
  try {
    return counted_alloc(size);
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  try {
    return counted_alloc(size);
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}
void* operator new(std::size_t size, std::align_val_t a, const std::nothrow_t&) noexcept {
  try {
    return counted_aligned_alloc(size, a);
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}
void* operator new[](std::size_t size, std::align_val_t a, const std::nothrow_t&) noexcept {
  try {
    return counted_aligned_alloc(size, a);
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { aligned_free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { aligned_free(p); }
