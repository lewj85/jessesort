#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include <jessesort/detail/noalloc_inplace_scratch.h>

namespace jessesort::bounded_index_scratch {

template<class T, class Less = std::less<T>>
bool sort(std::vector<T>& values,
          std::vector<std::uint32_t>& scratch,
          Less less = Less{}) {
    // E767A: adaptive E729 is retired here as well as from the ordinary adaptive
    // API. Give caller scratch first admission, then fall back to the E767 bounded-workspace path.
    if (scratch.size() >= values.size() &&
        jessesort::inplace_index_scratch::shouldUseScratch(values, less))
        return jessesort::inplace_index_scratch::sortUnconditional(values, scratch, less);
    jessesort::allocation_free_live_phase_bounded::sortImpl<T, Less, true>(values, less);
    return false;
}

} // namespace jessesort::bounded_index_scratch
