#include "itchl3/orders.hpp"

#include <cstdint>
#include <string>
#include <utility>

namespace itchl3 {

OrderIndex::Probe OrderIndex::grow(std::uint64_t ref) {
  const std::uint32_t slots = mask_ + 1;
  if (slots == max_slots_) {
    throw CapacityError("order index of " + std::to_string(slots) + " slots is full");
  }
  const Slot* from = slots_;
  // Mapping the larger table is all that can fail, and it comes before any change.
  const HugeMemory old = std::exchange(memory_, table(2 * slots));
  use(2 * slots);
  for (std::uint32_t i = 0; i < slots; ++i) {
    if (from[i].value_plus1 != 0) slots_[find_slot(from[i].key).pos] = from[i];
  }
  return find_slot(ref);
}

}  // namespace itchl3
