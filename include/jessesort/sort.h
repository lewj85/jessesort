#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <limits>
#include <type_traits>
#include <vector>
#include <jessesort/options.h>
#include <jessesort/detail/sort_engine.h>
#include <jessesort/detail/noalloc_bounded.h>
#include <jessesort/detail/noalloc_inplace.h>
#include <jessesort/detail/noalloc_inplace_scratch.h>
#include <jessesort/detail/noalloc_bounded_scratch.h>

namespace jessesort {

// Default allocating JesseSort.
template <class T, class Less = std::less<T>>
void sort(std::vector<T>& values, Less less = Less{}) {
    if constexpr (!std::is_copy_constructible_v<T> || !std::is_copy_assignable_v<T>) {
        if (values.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
            std::sort(values.begin(), values.end(), less);
            return;
        }
        std::vector<std::uint32_t> order(values.size());
        for (std::size_t i = 0; i < values.size(); ++i) order[i] = static_cast<std::uint32_t>(i);
        const auto indirectLess = [&](std::uint32_t lhs, std::uint32_t rhs) { return less(values[lhs], values[rhs]); };
        simulated_direct_live_phase::sort(order, indirectLess);
        simulated_direct_live_phase::realizePermutationE738(values, order);
    } else {
        simulated_direct_live_phase::sort(values, less);
    }
}

// In-place allocation-free API: no heap and no input-size-proportional workspace.
template <class T, class Less = std::less<T>>
void sort_inplace_noalloc(std::vector<T>& values, Less less = Less{}) {
    allocation_free_live_phase_inplace::sort(values, less);
}

template <class T, class Less = std::less<T>>
void sort(std::vector<T>& values, inplace_noalloc_t, Less less = Less{}) {
    sort_inplace_noalloc(values, less);
}

// Performance-oriented bounded-workspace allocation-free companion.
namespace noalloc {
template <class T, class Less = std::less<T>>
void sort_bounded(std::vector<T>& values, Less less = Less{}) {
    allocation_free_live_phase_bounded::sort_bounded(values, less);
}
} // namespace noalloc

template <class T, class Less = std::less<T>>
void sort(std::vector<T>& values, bounded_noalloc_t, Less less = Less{}) {
    noalloc::sort_bounded(values, less);
}

// Caller-owned scratch variants. Return true only when compact-index realization is used.
template <class T, class Less = std::less<T>>
bool sort_inplace_noalloc_with_scratch(std::vector<T>& values,
                                        std::vector<std::uint32_t>& scratch,
                                        Less less = Less{}) {
    return inplace_index_scratch::sort(values, scratch, less);
}

namespace noalloc {
template <class T, class Less = std::less<T>>
bool sort_bounded_with_scratch(std::vector<T>& values,
                                std::vector<std::uint32_t>& scratch,
                                Less less = Less{}) {
    return jessesort::bounded_index_scratch::sort(values, scratch, less);
}
} // namespace noalloc

} // namespace jessesort
