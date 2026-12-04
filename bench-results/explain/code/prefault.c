// Preloaded into `itchbook bench` (LD_PRELOAD) for experiments E1 and E2 of PLAN.md: writes one byte
// to every 4 KiB page of each allocation of at least 1 MiB as it is made, so the pool, the order
// index and the level arena are mapped before the timed part. The handler allocates nothing after
// start (docs/SPEC.md, D012), so inside the timed part the only change is that these pages fault no more.
// At exit it writes to stderr how many allocations and bytes it touched.
#define _GNU_SOURCE
#include <stddef.h>
#include <stdio.h>
#include <unistd.h>

extern void* __libc_malloc(size_t size);
extern void* __libc_calloc(size_t count, size_t size);

enum { kPage = 4096, kMinBytes = 1 << 20 };

static size_t touched_allocations;
static size_t touched_bytes;

static void touch(void* p, size_t n) {
  if (p == NULL || n < kMinBytes) return;
  volatile char* c = p;
  for (size_t i = 0; i < n; i += kPage) c[i] = 0;
  c[n - 1] = 0;
  ++touched_allocations;
  touched_bytes += n;
}

void* malloc(size_t size) {
  void* p = __libc_malloc(size);
  touch(p, size);
  return p;
}

void* calloc(size_t count, size_t size) {
  void* p = __libc_calloc(count, size);
  touch(p, count * size);  // the memory is zero, and stays zero
  return p;
}

__attribute__((destructor)) static void report(void) {
  char line[128];
  const int n = snprintf(line, sizeof line, "prefault: %zu allocations, %zu bytes touched\n",
                         touched_allocations, touched_bytes);
  if (n > 0) (void)!write(2, line, (size_t)n);
}
