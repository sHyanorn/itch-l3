#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>
#include <new>
#include <vector>

#include "alloc_counter.hpp"

namespace {

using itchl3::test::allocation_count;

// Escapes a pointer so the compiler cannot elide the allocation that produced it.
void* volatile g_escaped = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)
void escape(void* p) { g_escaped = p; }

struct alignas(64) Wide {
  char bytes[64];
};

TEST(AllocationCounter, CountsEveryFormOfNew) {
  const auto before = allocation_count();
  auto* a = new int(1);
  escape(a);
  auto* b = new int[4];
  escape(b);
  auto* c = new Wide;
  escape(c);
  auto* d = new Wide[2];
  escape(d);
  auto* e = new (std::nothrow) int(2);
  escape(e);
  auto* f = new (std::nothrow) int[3];
  escape(f);
  auto* g = new (std::nothrow) Wide;
  escape(g);
  auto* h = new (std::nothrow) Wide[2];
  escape(h);
  EXPECT_EQ(allocation_count() - before, 8u);
  delete a;
  delete[] b;
  delete c;
  delete[] d;
  delete e;
  delete[] f;
  delete g;
  delete[] h;
}

#ifndef _WIN32  // MSVC's linker cannot wrap them (tests/alloc_counter.cpp)
TEST(AllocationCounter, CountsTheCAllocationFunctions) {
  const auto before = allocation_count();
  void* m = std::malloc(16);
  escape(m);
  void* c = std::calloc(4, 4);
  escape(c);
  void* r = std::realloc(m, 4096);
  ASSERT_NE(r, nullptr);
  m = r;
  escape(m);
  void* a = std::aligned_alloc(64, 128);
  escape(a);
  void* p = nullptr;
  ASSERT_EQ(posix_memalign(&p, 64, 128), 0);
  escape(p);
  EXPECT_EQ(allocation_count() - before, 5u);
  std::free(m);
  std::free(c);
  std::free(a);
  std::free(p);
}
#endif

TEST(AllocationCounter, CountsContainerGrowth) {
  const auto before = allocation_count();
  std::vector<int> v;
  v.reserve(100);
  escape(v.data());
  EXPECT_EQ(allocation_count() - before, 1u);
}

TEST(AllocationCounter, CountsNothingWithoutAllocation) {
  std::vector<int> v(64);
  const auto before = allocation_count();
  for (int i = 0; i < 64; ++i) v[static_cast<std::size_t>(i)] = i;
  escape(v.data());
  EXPECT_EQ(allocation_count(), before);
}

}  // namespace
