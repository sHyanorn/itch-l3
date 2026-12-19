#pragma once

// Memory fixed at start (D012): the arena that holds the price levels, and the error raised when a
// fixed capacity is exceeded (D007: exceeding a capacity stops the run).

#ifdef _WIN32
#include <malloc.h>  // _aligned_malloc
#else
#include <sys/mman.h>
#endif

#include <array>
#include <bit>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace itchl3 {

class CapacityError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Zeroed memory mapped once, its start aligned to 2 MiB, with transparent huge pages asked for
// where the system defines MADV_HUGEPAGE (Linux): where the kernel grants them, one TLB entry
// covers 2 MiB. On Windows it is allocated with _aligned_malloc and holds no zeros until objects()
// writes them. Nothing is touched here; objects() starts an array at the start of the memory and
// touches every page it covers.
class HugeMemory {
 public:
  static constexpr std::size_t kAlign = std::size_t{2} << 20;

  // what names the memory in the error raised if it cannot be mapped.
  HugeMemory(const char* what, std::size_t bytes) : size_((bytes + kAlign - 1) / kAlign * kAlign) {
#ifdef _WIN32
    data_ = static_cast<std::byte*>(::_aligned_malloc(size_, kAlign));
    if (data_ == nullptr) {
      throw CapacityError("cannot allocate " + std::to_string(size_) + " bytes for the " + what);
    }
#else
    void* p =
        ::mmap(nullptr, size_ + kAlign, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
      throw CapacityError("cannot map " + std::to_string(size_ + kAlign) + " bytes for the " +
                          what + ": " + std::strerror(errno));
    }
    auto* raw = static_cast<std::byte*>(p);
    const std::size_t lead = (kAlign - reinterpret_cast<std::uintptr_t>(raw) % kAlign) % kAlign;
    if (lead > 0) ::munmap(raw, lead);
    ::munmap(raw + lead + size_, kAlign - lead);
    data_ = raw + lead;
#ifdef MADV_HUGEPAGE
    ::madvise(data_, size_, MADV_HUGEPAGE);  // advice: refused, the memory works on 4 KiB pages
#endif
#endif
  }
  HugeMemory(HugeMemory&& o) noexcept
      : data_(std::exchange(o.data_, nullptr)), size_(std::exchange(o.size_, 0)) {}
  HugeMemory(const HugeMemory&) = delete;
  HugeMemory& operator=(const HugeMemory&) = delete;
  HugeMemory& operator=(HugeMemory&&) = delete;
  ~HugeMemory() {
#ifdef _WIN32
    ::_aligned_free(data_);
#else
    if (data_ != nullptr) ::munmap(data_, size_);
#endif
  }

  std::byte* data() const noexcept { return data_; }
  std::size_t size() const noexcept { return size_; }  // a multiple of 2 MiB

  // Writes one byte of every 4 KiB page of the first bytes (all of the memory at most), so no later
  // access to them takes a first-touch fault. The bytes hold no objects; whoever uses them starts
  // their lifetimes.
  void touch(std::size_t bytes) noexcept {
    volatile std::byte* v = data_;
    for (std::size_t i = 0; i < bytes && i < size_; i += 4096) v[i] = std::byte{0};
  }

  // n value-initialised objects of the trivial type T at the start of the memory. Their lifetimes
  // start here, since mapped memory holds no objects, and writing their zeros touches every page
  // they cover, so no later access to them takes a first-touch fault.
  template <class T>
  T* objects(std::size_t n) {
    static_assert(std::is_trivial_v<T>);
    auto* first = reinterpret_cast<T*>(data_);
    std::uninitialized_value_construct_n(first, n);
    return std::launder(first);
  }

 private:
  std::byte* data_ = nullptr;
  std::size_t size_;
};

// A block of memory taken once, handed out in power-of-two sizes of at least 16 bytes. Freed blocks
// go to a free list per size and are reused; nothing returns to the system until destruction.
class Arena {
 public:
  // In 2 MiB pages. The first touch_bytes are touched here; the rest take their first-touch faults
  // when first used, 2 MiB at a time where huge pages are granted.
  explicit Arena(std::size_t bytes, std::size_t touch_bytes = 0)
      : memory_("level arena", bytes), capacity_(bytes) {
    memory_.touch(touch_bytes);
  }
  // The level structures keep a pointer to their arena, so an arena is neither copied nor moved.
  Arena(const Arena&) = delete;
  Arena& operator=(const Arena&) = delete;
  Arena(Arena&&) = delete;
  Arena& operator=(Arena&&) = delete;
  ~Arena() = default;

  void* allocate(std::size_t bytes) {
    const unsigned k = size_class(bytes);
    if (void* p = free_[k]) {
      free_[k] = *std::launder(static_cast<void**>(p));
      return p;
    }
    const std::size_t size = std::size_t{1} << k;
    if (size > capacity_ - top_) {
      throw CapacityError("level arena of " + std::to_string(capacity_) + " bytes is full");
    }
    void* p = memory_.data() + top_;
    top_ += size;
    return p;
  }

  // A block of n objects of the trivial type T. Their lifetimes start here, so a block may hold
  // another type before or after; their values are indeterminate, and nothing runs.
  template <class T>
  T* allocate_objects(std::size_t n) {
    static_assert(std::is_trivially_default_constructible_v<T> &&
                  std::is_trivially_destructible_v<T>);
    auto* first = static_cast<T*>(allocate(n * sizeof(T)));
    std::uninitialized_default_construct_n(first, n);
    return std::launder(first);
  }

  void deallocate(void* p, std::size_t bytes) noexcept {
    const unsigned k = size_class(bytes);
    ::new (p) void*(free_[k]);  // the free list's link lives in the freed block
    free_[k] = p;
  }

  // Forgets every block; the caller must hold no pointer into the arena.
  void reset() noexcept {
    top_ = 0;
    free_.fill(nullptr);
  }

  std::size_t used() const noexcept { return top_; }

 private:
  static unsigned size_class(std::size_t bytes) noexcept {
    return static_cast<unsigned>(std::bit_width(bytes < 16 ? std::size_t{15} : bytes - 1));
  }

  HugeMemory memory_;
  std::size_t capacity_;
  std::size_t top_ = 0;  // every handed-out size is a multiple of 16, so blocks stay 16-aligned
  std::array<void*, 64> free_{};
};

// A standard allocator over an Arena, for std::map's nodes.
template <class T>
class ArenaAllocator {
 public:
  using value_type = T;
  explicit ArenaAllocator(Arena& arena) noexcept : arena_(&arena) {}
  template <class U>
  ArenaAllocator(const ArenaAllocator<U>& other) noexcept : arena_(other.arena()) {}
  T* allocate(std::size_t n) { return static_cast<T*>(arena_->allocate(n * sizeof(T))); }
  void deallocate(T* p, std::size_t n) noexcept { arena_->deallocate(p, n * sizeof(T)); }
  Arena* arena() const noexcept { return arena_; }
  template <class U>
  bool operator==(const ArenaAllocator<U>& other) const noexcept {
    return arena_ == other.arena();
  }

 private:
  Arena* arena_;
};

}  // namespace itchl3
