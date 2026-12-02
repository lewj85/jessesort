#pragma once

#include <functional>
#include <vector>
#include <jessesort/detail/stable_engine.h>

namespace jessesort {

template <class T, class Less = std::less<T>>
void stable_sort(std::vector<T>& values, Less less = Less{}) {
    jessesort::stable_tagged::sort(values, less);
}

} // namespace jessesort
