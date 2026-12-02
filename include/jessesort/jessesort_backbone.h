#pragma once
// Compatibility/reference header retained after E872. Public users should call jessesort::sort.
#include <functional>
#include <vector>
#include <jessesort/detail/sort_engine.h>
namespace jessesort::backbone {
template <class T, class Less = std::less<T>>
void sort(std::vector<T>& values, Less less = Less{}) {
    jessesort::simulated_direct_live_phase::sort(values, less);
}
} // namespace jessesort::backbone
