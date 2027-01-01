#include "itchl3/orders.hpp"

#include <algorithm>
#include <bit>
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

void GrowingPagedOrderIndex::make_room(std::uint64_t ref) {
  if (ref >= kFar) {
    static_cast<void>(far_.ensure_room(far_.find_slot(ref), ref));
    return;
  }
  // Mapping memory is all that can fail, and it comes before any change of an entry.
  if (const std::uint64_t range = ref >> kPageShift; range >= ranges_) {
    const std::uint64_t ranges = std::bit_ceil(range + 1);
    HugeMemory larger = table(ranges);
    auto* to = larger.objects<std::uint32_t>(ranges);
    std::copy_n(table_, ranges_, to);
    table_memory_ = std::move(larger);
    table_ = to;
    ranges_ = ranges;
  }
  if (free_ == 0 && fresh_ == kPages * chunks_.size()) chunks_.push_back(chunk());
}

}  // namespace itchl3
