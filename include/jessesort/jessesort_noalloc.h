#pragma once
// Compatibility header retained after E872. Prefer <jessesort/sort.h>.
#include <jessesort/sort.h>

namespace jessesort {
template <class T, class Less = std::less<T>>
void sort_unstable_noalloc(std::vector<T>& values, Less less = Less{}) {
    sort_inplace_noalloc(values, less);
}

template <class T, class Less = std::less<T>>
bool sort_unstable_noalloc_with_scratch(std::vector<T>& values,
                                        std::vector<std::uint32_t>& scratch,
                                        Less less = Less{}) {
    return sort_inplace_noalloc_with_scratch(values, scratch, less);
}
} // namespace jessesort

namespace jessesort::noalloc {
template <class T, class Less = std::less<T>>
void sort_adaptive(std::vector<T>& values, Less less = Less{}) {
    sort_bounded(values, less);
}

template <class T, class Less = std::less<T>>
bool sort_adaptive_with_scratch(std::vector<T>& values,
                                std::vector<std::uint32_t>& scratch,
                                Less less = Less{}) {
    return sort_bounded_with_scratch(values, scratch, less);
}
} // namespace jessesort::noalloc
