#include "itchl3/study.hpp"

namespace itchl3 {

template class Study<MapLevels>;
template class Study<SortedLevels>;
template class Study<ArrayLevels>;
template class Study<MapLevels, PagedOrderIndex>;
template class Study<SortedLevels, PagedOrderIndex>;
template class Study<ArrayLevels, PagedOrderIndex>;

}  // namespace itchl3
