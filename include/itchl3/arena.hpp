#pragma once

// Memory fixed at start (D012): the arena that holds the price levels, and the error raised when a
// fixed capacity is exceeded (D007: exceeding a capacity stops the run).

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace itchl3 {

class CapacityError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// A block of memory taken once, handed out in power-of-two sizes of at least 16 bytes. Freed blocks
// go to a free list per size and are reused; nothing returns to the system until destruction.
class Arena {
 public:
  explicit Arena(std::size_t bytes)
      : memory_(std::make_unique_for_overwrite<std::byte[]>(bytes)), capacity_(bytes) {}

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
    void* p = memory_.get() + top_;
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

  std::unique_ptr<std::byte[]> memory_;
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
